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
#include "core/corpus.h"
#include "operations/run_context.h"

namespace linpipe {

// An operation of a pipeline, constructed from its OperationArguments by an OperationFactory.
//
// The constructor validates the arguments and performs all one-time work (e.g., parsing a format
// description or resolving model names), so that invalid pipelines fail before processing any data.
// After construction, the operation is immutable.
//
// The apply method must be callable concurrently, both by -for workers on different shards of
// a corpus and by concurrent runs of the same pipeline (e.g., in the REST server). Models are
// acquired from the ModelManager inside apply and released before it returns.
//
// Apart from -load, which creates documents, operations modify documents only by adding layers;
// in particular, they never replace or reorder the documents of the corpus.
class Operation {
 public:
  virtual ~Operation() = default;

  // Apply the operation to the corpus, which is only a shard of the whole corpus inside -for.
  virtual void apply(Corpus& corpus, RunContext& context) const = 0;
};

} // namespace linpipe
