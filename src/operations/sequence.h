// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include "common.h"
#include "operations/operation.h"

namespace linpipe {

// Operations applied one after another; the root of a pipeline and the body of -for.
// It is not available on the command line, so it has no description.
class Sequence : public Operation {
 public:
  explicit Sequence(std::vector<std::unique_ptr<Operation>> operations);

  // Stops early (without an error) when the run is cancelled.
  void apply(Corpus& corpus, RunContext& context) const override;

 private:
  std::vector<std::unique_ptr<Operation>> operations_;
};

} // namespace linpipe
