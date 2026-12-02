// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <algorithm>
#include <chrono>
#include <functional>

#include "models/model_manager.h"
#include "utils/env_utf8.h"

namespace linpipe {

ModelManager::ModelManager(ptrdiff_t cache_size, int acquire_timeout, std::string_view models_json_url)
    : cache_size_(cache_size), acquire_timeout_(acquire_timeout), model_hub_(models_json_url) {}

ModelManager::~ModelManager() {
  auto in_use = std::ranges::count_if(models_, [](const auto& model) { return model.second.uses > 0; });
  if (in_use)
    LOG(ERROR, "The model manager is destroyed while {} models are still in use", in_use);
}

ModelManager& ModelManager::global() {
  // Intentionally never destroyed, so that it can be used during the destruction of other static objects.
  static auto* global = new ModelManager(  // NOLINT(cppcoreguidelines-owning-memory)
      getenv_int("LINPIPE_MODEL_CACHE_SIZE", 10), getenv_int("LINPIPE_MODEL_ACQUIRE_TIMEOUT", 60));
  return *global;
}

std::vector<ModelManager::Handle<>> ModelManager::get_models(std::span<const std::string_view> names) {
  std::vector<Handle<>> handles;
  handles.reserve(names.size());
  std::vector<std::unique_ptr<Model>> unloaded;  // destroyed without holding the lock, before the new models are loaded
  std::unique_lock lock(mutex_);

  // The canonical names of the given names, and the distinct ones with their number of occurrences.
  std::vector<const std::string*> canonical_names;
  std::vector<std::pair<const std::string*, size_t>> requested;
  for (auto name : names) {
    const std::string& canonical = canonical_name(name, lock);
    canonical_names.push_back(&canonical);
    auto it = std::ranges::find_if(requested, [&canonical](const auto& model) { return *model.first == canonical; });
    if (it != requested.end())
      it->second++;
    else
      requested.emplace_back(&canonical, 1);
  }
  if (cache_size_ > 0 && std::ssize(requested) > cache_size_)
    throw LinPipeError("Cannot load {} models together with the model cache size {}", requested.size(), cache_size_);

  auto is_requested = [&requested](const std::string& canonical) {
    return std::ranges::any_of(requested, [&canonical](const auto& model) { return *model.first == canonical; });
  };
  auto missing = [this, &requested] {
    return std::ranges::count_if(requested, [this](const auto& model) { return !models_.contains(*model.first); });
  };
  auto available = [this, &is_requested] {
    if (cache_size_ <= 0) return PTRDIFF_MAX;
    return cache_size_ - std::ssize(models_) + std::ranges::count_if(released_, std::not_fn(is_requested));
  };

  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(std::max(acquire_timeout_, 0));
  uint64_t ticket = 0;
  ptrdiff_t needed = 0;
  while (true) {
    // Count the missing models, and find a requested model being loaded by others.
    std::shared_ptr<Loading> loading;
    needed = 0;
    for (const auto& model : requested) {
      auto it = models_.find(*model.first);
      if (it == models_.end()) {
        needed++;
      } else if (it->second.loading) {
        loading = it->second.loading;
        break;
      }
    }

    // Wait for the loading by others, sharing its outcome; the loading is progress, so no timeout.
    if (loading) {
      changed_.wait(lock, [&loading] { return loading->done; });
      if (loading->error) std::rethrow_exception(loading->error);
      continue;
    }
    if (needed == 0) break;

    // Proceed when no earlier caller is waiting and there are enough free slots or released models to unload.
    if ((waiting_.empty() || (ticket && ticket < waiting_.front())) && available() >= needed) break;

    // Otherwise wait in the FIFO order (keeping the original position when waiting repeatedly) for them, or for some
    // missing models to get loaded by others.
    if (!ticket) ticket = next_ticket_++;
    waiting_.insert(std::ranges::upper_bound(waiting_, ticket), ticket);
    auto ready = [&] { return (waiting_.front() == ticket && available() >= needed) || missing() < needed; };
    bool success = acquire_timeout_ < 0 ? (changed_.wait(lock, ready), true) : changed_.wait_until(lock, deadline, ready);
    waiting_.erase(std::ranges::find(waiting_, ticket));
    changed_.notify_all();
    if (!success)
      throw LinPipeError("Timed out after {}s waiting for some of the {} loaded models to be released to load models {}",
                         acquire_timeout_, cache_size_, names);
    // After waiting, the requested models must be checked again, because some of them might be loading now.
  }

  // Unload the least recently released models which are not requested, to make room for the missing ones.
  for (auto it = released_.begin(); cache_size_ > 0 && std::ssize(models_) + needed > cache_size_;) {
    if (is_requested(*it)) {
      ++it;
      continue;
    }
    auto model = models_.find(*it);
    LOG(TRACE, "Unloading the least recently released model {}", model->first);
    unloaded.push_back(std::move(model->second.model));
    it = released_.erase(it);
    models_.erase(model);
  }

  // Use the loaded models, and start loading the missing ones.
  std::vector<std::pair<const std::string*, std::shared_ptr<Loading>>> loads;
  for (const auto& [canonical, uses] : requested) {
    auto [it, inserted] = models_.try_emplace(*canonical);
    Entry& entry = it->second;
    if (inserted)
      loads.emplace_back(canonical, entry.loading = std::make_shared<Loading>());
    else if (entry.uses == 0)
      released_.erase(entry.released);
    entry.uses += uses;
  }

  // Load the missing models without holding the lock; nothing to do when all of them are loaded.
  if (!loads.empty()) {
    lock.unlock();
    unloaded.clear();
    std::vector<std::unique_ptr<Model>> loaded(loads.size());
    for (size_t i = 0; i < loads.size(); i++) {
      try {
        loaded[i] = model_hub_.get_model(*loads[i].first);
      } catch (...) {
        loads[i].second->error = std::current_exception();
      }
    }
    lock.lock();

    std::exception_ptr error;
    for (size_t i = 0; i < loads.size(); i++) {
      auto& [canonical, loading] = loads[i];
      loading->done = true;
      auto it = models_.find(*canonical);
      if (loading->error) {
        if (!error) error = loading->error;
        models_.erase(it);
      } else {
        it->second.loading.reset();
        it->second.model = std::move(loaded[i]);
      }
    }
    changed_.notify_all();

    if (error) {
      for (const auto& [canonical, uses] : requested)
        if (auto it = models_.find(*canonical); it != models_.end())
          release_model_locked(it, uses);
      std::rethrow_exception(error);
    }
  }

  // Creating the handles cannot throw, because the vector is reserved before locking.
  for (const auto* canonical : canonical_names) {
    auto it = models_.find(*canonical);
    handles.push_back(Handle<>(this, it, it->second.model.get()));
  }
  return handles;
}

void ModelManager::release_model(Models::iterator entry) noexcept {
  std::scoped_lock lock(mutex_);
  release_model_locked(entry, 1);
}

void ModelManager::release_model_locked(Models::iterator entry, size_t uses) {
  entry->second.uses -= uses;
  if (entry->second.uses == 0) {
    entry->second.released = released_.insert(released_.end(), entry->first);
    changed_.notify_all();
  }
}

const std::string& ModelManager::canonical_name(std::string_view name, std::unique_lock<std::mutex>& lock) {
  if (auto it = canonical_names_.find(name); it != canonical_names_.end()) return it->second;

  lock.unlock();
  auto canonical = model_hub_.get_canonical_name(name);
  lock.lock();
  // When resolved concurrently by another thread, the first resolution is kept.
  return canonical_names_.try_emplace(std::string(name), std::move(canonical)).first->second;
}

} // namespace linpipe
