// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "operations/operation_registry.h"

namespace linpipe {

std::span<const OperationDescription> OperationRegistry::operations() {
  // The operation descriptions are also parsed by docs/scripts to generate the documentation,
  // so they must use only designated initializers, string literals, and Argument::Type values.
  static const std::vector<OperationDescription> operations{
    {
      .name = "load",
      .help = "Load documents from the given files, or from the standard input if no files are given.",
      .options = {
        {
          .name = "format",
          .type = Argument::Type::STRING,
          .default_value = "lif",
          .help = "Format of the input documents.",
        },
      },
      .positional = PositionalDescription{
        .type = Argument::Type::PATH_LIST,
        .help = "Input files to load.",
      },
    },
    {
      .name = "save",
      .help = "Save documents to the given files, or to the standard output if no files are given.",
      .options = {
        {
          .name = "format",
          .type = Argument::Type::STRING,
          .default_value = "lif",
          .help = "Format of the output documents.",
        },
      },
      .positional = PositionalDescription{
        .type = Argument::Type::PATH_LIST,
        .help = "Output files to save.",
      },
    },
  };
  return operations;
}

} // namespace linpipe
