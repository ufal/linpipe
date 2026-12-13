// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <atomic>
#include <mutex>

#include "common.h"

namespace linpipe {

// A global counter identified by the Tag type, which can be updated from many threads concurrently without
// contention: every thread updates only its own shard. Reading the value sums all the shards, so it is slower;
// it is exact when no updates run concurrently, and only approximate otherwise.
template<typename Tag>
class ShardedCounter {
 public:
  static void add(ptrdiff_t delta) noexcept {
    if (Shard* shard = shard_) [[likely]] {
      shard->value.store(shard->value.load(std::memory_order_relaxed) + delta, std::memory_order_relaxed);
    } else {
      add_slow(delta);
    }
  }

  static ptrdiff_t value() {
    Registry& registry = Registry::get();
    std::lock_guard lock(registry.mutex);
    ptrdiff_t value = registry.retired.load(std::memory_order_relaxed);
    for (const auto& shard : registry.shards) value += shard->value.load(std::memory_order_relaxed);
    return value;
  }

 private:
  struct Shard {
    std::atomic<ptrdiff_t> value = 0;
  };

  // Never destroyed, so that it is available also to threads exiting during the program termination.
  struct Registry {
    std::mutex mutex;
    std::vector<std::unique_ptr<Shard>> shards;
    std::atomic<ptrdiff_t> retired = 0;

    static Registry& get() {
      static auto& registry = *new Registry();  // NOLINT(cppcoreguidelines-owning-memory)
      return registry;
    }
  };

  // Moves the value of the shard of the current thread to the retired value when the thread exits.
  struct ThreadExit {
    ThreadExit() = default;
    ThreadExit(const ThreadExit&) = delete;
    ThreadExit(ThreadExit&&) = delete;
    ThreadExit& operator=(const ThreadExit&) = delete;
    ThreadExit& operator=(ThreadExit&&) = delete;
    ~ThreadExit() {
      Registry& registry = Registry::get();
      std::lock_guard lock(registry.mutex);
      registry.retired.fetch_add(shard_->value.load(std::memory_order_relaxed), std::memory_order_relaxed);
      std::erase_if(registry.shards, [](const auto& shard) { return shard.get() == shard_; });
      shard_ = nullptr;
      exited_ = true;
    }
  };

  static void add_slow(ptrdiff_t delta) noexcept {
    // After the thread exit (e.g., in destructors of other thread_local objects), or if the shard cannot be
    // allocated, the retired value is updated directly.
    if (!exited_) {
      try {
        auto shard = std::make_unique<Shard>();
        Registry& registry = Registry::get();
        std::lock_guard lock(registry.mutex);
        shard_ = registry.shards.emplace_back(std::move(shard)).get();
      } catch (...) {  // NOLINT(bugprone-empty-catch)
      }
    }
    if (shard_) {
      thread_local ThreadExit thread_exit;
      add(delta);
    } else {
      Registry::get().retired.fetch_add(delta, std::memory_order_relaxed);
    }
  }

  // Trivially destructible, so they are valid during the whole thread lifetime, including the thread exit;
  // the shard is owned by the registry.
  static inline thread_local Shard* shard_ = nullptr;
  static inline thread_local bool exited_ = false;
};

} // namespace linpipe
