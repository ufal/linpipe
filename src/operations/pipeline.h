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
#include "operations/operation_factory.h"

namespace linpipe {

// A constructed pipeline, which can be run many times, also concurrently.
//
// The constructor creates all operations using the given factory, which is not needed afterwards,
// and checks the structure of the pipeline: every -for is ended by -end, its body is not empty and
// contains only shardable operations (so neither -load, -save, nor another -for), and there is no
// -end outside of a block.
class Pipeline {
 public:
  Pipeline(std::span<const OperationArguments> arguments, const OperationFactory& factory);

  // Tokenize and parse the pipeline description first, for the Python bindings and the REST server.
  Pipeline(std::string_view description, const OperationFactory& factory);

  void run(Corpus& corpus, RunContext& context) const;

 private:
  std::unique_ptr<Operation> root_;
};

} // namespace linpipe
