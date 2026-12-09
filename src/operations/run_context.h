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

#include "common.h"

namespace linpipe {

// The state of a single Pipeline::run, shared by all operations of the run, including the -for workers.
class RunContext {
 public:
  RunContext(std::istream& input = std::cin, std::ostream& output = std::cout) : input_(input), output_(output) {}

  // The streams used by -load and -save when no files are given.
  std::istream& input() { return input_; }
  std::ostream& output() { return output_; }

  // A cooperative cancellation request, e.g., after a failure of another -for worker or after
  // a disconnect of a REST client; long-running operations should check it between documents.
  void cancel() { cancelled_.store(true, std::memory_order_relaxed); }
  bool cancelled() const { return cancelled_.load(std::memory_order_relaxed); }

 private:
  std::istream& input_;
  std::ostream& output_;
  std::atomic<bool> cancelled_ = false;
};

} // namespace linpipe
