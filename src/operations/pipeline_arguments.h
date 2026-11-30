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
#include "operations/operation_arguments.h"
#include "operations/operation_description.h"

namespace linpipe {

class PipelineArguments {
 public:
  static std::vector<OperationArguments> parse(std::span<const std::string_view> tokens, std::span<const OperationDescription> descriptions);
  static std::vector<std::string> tokenize(std::string_view description);

  static const OperationDescription& find_operation(std::span<const OperationDescription> descriptions, std::string_view name);
};

} // namespace linpipe
