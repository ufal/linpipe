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
#include "lib/hash_map.h"
#include "operations/operation.h"
#include "operations/operation_arguments.h"
#include "operations/operation_description.h"

namespace linpipe {

// The role of an operation in the structure of a pipeline.
enum class OperationKind {
  SHARDABLE, // works on any shard of the corpus, so it can appear inside -for
  WHOLE_CORPUS, // needs the whole corpus, like -load and -save, so it cannot appear inside -for
  BLOCK_BEGIN, // starts a block of shardable operations ended by BLOCK_END, i.e., -for
  BLOCK_END, // ends the block, i.e., -end; it is not constructed as an operation
};

// The set of operations available to an entry point, with their descriptions and constructors.
//
// The descriptions come from OperationRegistry; the entry points choose the factory, e.g., the command
// line uses all operations, while the REST server excludes the ones accessing local files or other servers.
// The factory is immutable and safe to use from multiple threads.
class OperationFactory {
 public:
  // Construct the operation; the body is the operations of the block for BLOCK_BEGIN, and nullptr otherwise.
  using Create = std::unique_ptr<Operation> (*)(const OperationArguments& arguments, std::unique_ptr<Operation> body);

  // The factory of all operations in OperationRegistry.
  static const OperationFactory& all();

  // A copy of this factory without the given operations, e.g., without -load, -save, and -server.
  OperationFactory without(std::initializer_list<std::string_view> names) const;

  // The descriptions of the available operations, for PipelineArguments::parse and OperationHelp.
  std::span<const OperationDescription> descriptions() const { return descriptions_; }

  // Throws for operations not available in this factory.
  OperationKind kind(std::string_view name) const;
  std::unique_ptr<Operation> create(const OperationArguments& arguments, std::unique_ptr<Operation> body = nullptr) const;

 private:
  struct Entry {
    OperationKind kind;
    Create create; // nullptr for BLOCK_END
  };

  std::vector<OperationDescription> descriptions_;
  HashMap<std::string, Entry> entries_;
};

} // namespace linpipe
