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
#include "operations/operation_description.h"

namespace linpipe {

// Renders the help texts to 80 columns; paragraphs (separated by blank lines) and items
// starting with "- " are reflowed, any other markup is printed verbatim.
class OperationHelp {
 public:
  static std::string overview(std::span<const OperationDescription> operations);
  static std::string operation(const OperationDescription& operation);
};

} // namespace linpipe
