// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <condition_variable>
#include <deque>
#include <list>
#include <map>
#include <mutex>
#include <tuple>

#include "common.h"
#include "models/model.h"
#include "models/model_hub.h"
#include "utils/demangled_class_name.h"

namespace linpipe {

// A thread-safe manager of loaded models, which are shared by all users of the same model; therefore,
// the models must support being used concurrently from multiple threads.
//
// The models are obtained by acquire_model or acquire_models, which return handles keeping them in use until
// the handles are destroyed or reset. The released models are kept loaded and unloaded in the least-recently-released
// order when the maximum number of loaded models (both in use and released, including the ones being
// loaded) would be exceeded. When there are not enough released models to unload, acquire_models waits
// (in the FIFO order) until other threads release some.
//
// All handles must be released before the manager is destroyed.
class ModelManager {
 public:
  // A move-only handle releasing the model on destruction or on reset.
  template<std::derived_from<Model> T = Model>
  class Handle;

  // The cache_size is the maximum number of loaded models, 0 (or any negative value) meaning unlimited;
  // the acquire_timeout is the maximum number of seconds to wait for models to be released, -1 (or any
  // negative value) meaning unlimited.
  ModelManager(ptrdiff_t cache_size, int acquire_timeout, std::string_view models_json_url = {});
  ~ModelManager();

  ModelManager(const ModelManager&) = delete;
  ModelManager& operator=(const ModelManager&) = delete;

  // The global instance configured by the LINPIPE_MODEL_CACHE_SIZE (default 10) and LINPIPE_MODEL_ACQUIRE_TIMEOUT
  // (default 60) environment variables; it is never destroyed.
  static ModelManager& global();

  // Obtain the models given by model directories, names, or selectors (see ModelHub::get_canonical_name),
  // checking that they are of the given types, e.g., `auto [tagger, parser] = acquire_models<TaggerModel, ParserModel>(...)`.
  //
  // The models are obtained together, so the caller never holds some of them while waiting for the others;
  // throws if they cannot be loaded together, if not enough models are released before the timeout expires,
  // if a model cannot be loaded, or if a model is not of the given type.
  template<std::derived_from<Model>... Ts, typename... Names>
    requires (sizeof...(Ts) == sizeof...(Names) && (std::convertible_to<const Names&, std::string_view> && ...))
  std::tuple<Handle<Ts>...> acquire_models(const Names&... names);

  // A convenience method for obtaining a single model via acquire_models.
  template<std::derived_from<Model> T = Model>
  Handle<T> acquire_model(std::string_view name);

 private:
  struct Loading {
    bool done = false;
    std::exception_ptr error;
  };
  struct Entry {
    std::unique_ptr<Model> model;
    size_t uses = 0;
    std::shared_ptr<Loading> loading;  // non-null while the model is being loaded
    std::list<std::string>::iterator released;  // the position in released_ when uses == 0
  };
  using Models = std::map<std::string, Entry, std::less<>>;

  std::vector<Handle<>> get_models(std::span<const std::string_view> names);
  void release_model(Models::iterator entry) noexcept;
  void release_model_locked(Models::iterator entry, size_t uses);

  // Convert an untyped handle to the given type, throwing (and keeping the handle intact) if the model is not a T.
  template<std::derived_from<Model> T>
  static Handle<T> convert_handle(Handle<>& handle);
  // Convert the untyped handles to the given types; a separate function (not a lambda) for older MSVC.
  template<std::derived_from<Model>... Ts, size_t... Is>
  static std::tuple<Handle<Ts>...> convert_handles(std::vector<Handle<>>& handles, std::index_sequence<Is...> /*is*/);

  // Resolve the name using the cache, or using the model hub with the lock temporarily released.
  const std::string& canonical_name(std::string_view name, std::unique_lock<std::mutex>& lock);

  ptrdiff_t cache_size_;
  int acquire_timeout_;
  ModelHub model_hub_;

  std::mutex mutex_;
  std::condition_variable changed_;
  std::map<std::string, std::string, std::less<>> canonical_names_;  // never removed from
  Models models_;  // loaded or being loaded, by canonical names
  std::list<std::string> released_;  // the released models, from the least recently released
  std::deque<uint64_t> waiting_;  // tickets of the callers waiting for free slots, in the FIFO order
  uint64_t next_ticket_ = 1;  // 0 means no ticket
};

template<std::derived_from<Model> T>
class ModelManager::Handle {
 public:
  Handle() = default;
  Handle(Handle&& other) noexcept
      : manager_(std::exchange(other.manager_, nullptr)), entry_(other.entry_), model_(std::exchange(other.model_, nullptr)) {}
  Handle& operator=(Handle&& other) noexcept {
    if (this != &other) {
      reset();
      manager_ = std::exchange(other.manager_, nullptr);
      entry_ = other.entry_;
      model_ = std::exchange(other.model_, nullptr);
    }
    return *this;
  }
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
  ~Handle() { reset(); }

  T* get() const { return model_; }
  T* operator->() const { return model_; }
  T& operator*() const { return *model_; }
  explicit operator bool() const { return model_ != nullptr; }

  // Release the model now; the handle is then empty.
  void reset() noexcept {
    model_ = nullptr;
    if (manager_) std::exchange(manager_, nullptr)->release_model(entry_);
  }

 private:
  Handle(ModelManager* manager, Models::iterator entry, T* model) noexcept : manager_(manager), entry_(entry), model_(model) {}

  friend class ModelManager;

  ModelManager* manager_ = nullptr;
  Models::iterator entry_;  // the entry of the model in the manager, valid while in use
  T* model_ = nullptr;
};

template<std::derived_from<Model>... Ts, typename... Names>
  requires (sizeof...(Ts) == sizeof...(Names) && (std::convertible_to<const Names&, std::string_view> && ...))
std::tuple<ModelManager::Handle<Ts>...> ModelManager::acquire_models(const Names&... names) {
  std::array<std::string_view, sizeof...(Names)> views{std::string_view(names)...};
  auto handles = get_models(views);
  return convert_handles<Ts...>(handles, std::index_sequence_for<Ts...>{});
}

template<std::derived_from<Model> T>
ModelManager::Handle<T> ModelManager::acquire_model(std::string_view name) {
  return std::get<0>(acquire_models<T>(name));
}

template<std::derived_from<Model>... Ts, size_t... Is>
std::tuple<ModelManager::Handle<Ts>...> ModelManager::convert_handles(std::vector<Handle<>>& handles, std::index_sequence<Is...> /*is*/) {
  return std::tuple<Handle<Ts>...>(convert_handle<Ts>(handles[Is])...);
}

template<std::derived_from<Model> T>
ModelManager::Handle<T> ModelManager::convert_handle(Handle<>& handle) {
  auto* model = dynamic_cast<T*>(handle.model_);
  if (!model && handle.model_)
    throw LinPipeError("Model {} is not a '{}'", handle.entry_->first, demangled_class_name(typeid(T)));
  handle.model_ = nullptr;
  return Handle<T>(std::exchange(handle.manager_, nullptr), handle.entry_, model);
}

} // namespace linpipe
