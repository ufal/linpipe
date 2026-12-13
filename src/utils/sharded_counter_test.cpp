// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <future>
#include <thread>

#include "lib/doctest/doctest.h"
#include "utils/sharded_counter.h"

namespace linpipe {

namespace {

struct TestTag;
using Counter = ShardedCounter<TestTag>;

// Updates the counter in its destructor, which runs after the thread exit of the counter.
struct LateUpdate {
  LateUpdate() = default;
  LateUpdate(const LateUpdate&) = delete;
  LateUpdate(LateUpdate&&) = delete;
  LateUpdate& operator=(const LateUpdate&) = delete;
  LateUpdate& operator=(LateUpdate&&) = delete;
  ~LateUpdate() { Counter::add(-1); }
};

} // namespace

TEST_CASE("ShardedCounter") {
  Counter::add(5);
  Counter::add(-2);
  CHECK(Counter::value() == 3);

  // Values of exited threads.
  constexpr ptrdiff_t THREADS = 8;
  std::vector<std::thread> threads;
  threads.reserve(THREADS);
  for (ptrdiff_t thread = 0; thread < THREADS; thread++)
    threads.emplace_back([] {
      for (int i = 0; i < 1000; i++) Counter::add(1);
      for (int i = 0; i < 400; i++) Counter::add(-2);
    });
  for (auto& thread : threads) thread.join();
  CHECK(Counter::value() == 3 + THREADS * 200);
  Counter::add(-THREADS * 200);

  // Values of running threads.
  std::promise<void> added, checked;
  std::thread running([&added, future = checked.get_future()] {
    Counter::add(10);
    added.set_value();
    future.wait();
  });
  added.get_future().wait();
  CHECK(Counter::value() == 13);
  checked.set_value();
  running.join();
  CHECK(Counter::value() == 13);
  Counter::add(-10);

  // Updates after the thread exit of the counter.
  std::thread([] {
    thread_local LateUpdate late_update;
    Counter::add(1);
  }).join();
  CHECK(Counter::value() == 3);
  Counter::add(-3);
  CHECK(Counter::value() == 0);
}

} // namespace linpipe
