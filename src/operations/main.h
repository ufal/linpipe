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

namespace linpipe {

// Runs LinPipe with the given command-line arguments (without the program name),
// writing the requested help or version to the standard output and errors to the
// standard error, and returning the exit code: 0 on success, 1 on a runtime failure,
// 2 on invalid arguments.
int main(std::span<const std::string_view> args);

} // namespace linpipe
