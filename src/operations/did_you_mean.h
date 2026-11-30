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

// Returns "; did you mean '<prefix><candidate>'?" for the closest candidate, or
// an empty string if no candidate is close enough.
std::string did_you_mean(std::string_view name, std::span<const std::string> candidates, std::string_view prefix = "");

} // namespace linpipe
