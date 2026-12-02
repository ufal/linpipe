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

std::optional<std::string> getenv_utf8(const char* name);
std::optional<std::filesystem::path> getenv_utf8_path(const char* name);
int getenv_int(const char* name, int default_value);

bool setenv_utf8(const char* name, const char* value);
bool setenv_utf8_path(const char* name, const std::filesystem::path& value);
bool unsetenv_utf8(const char* name);

} // namespace linpipe
