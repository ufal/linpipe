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
#include "operations/operation_arguments.h"

namespace linpipe {

// The -for ... -end block, applying its body in parallel to shards of the corpus.
//
// The corpus is split into contiguous shards of documents with similar total text lengths, which
// the --threads workers process in any order; the documents are then returned to the corpus in
// their original order. The first failure of a worker cancels the others and is rethrown.
class For : public Operation {
 public:
  For(const OperationArguments& arguments, std::unique_ptr<Operation> body);

  static std::unique_ptr<Operation> create(const OperationArguments& arguments, std::unique_ptr<Operation> body);

  void apply(Corpus& corpus, RunContext& context) const override;

 private:
  std::unique_ptr<Operation> body_;
  size_t threads_; // with 1, the body is applied to the whole corpus in the calling thread
};

} // namespace linpipe
