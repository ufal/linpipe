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

// A half-open range [start, end), usually of byte offsets in a UTF-8 text.
struct Range {
  // A special value representing a missing range, usable where std::optional<Range> would be too large.
  static const Range NONE;

  size_t start = 0;
  size_t end = 0;

  size_t length() const { return end - start; }
  bool operator==(const Range& other) const = default;
};

inline constexpr Range Range::NONE{SIZE_MAX, SIZE_MAX};

} // namespace linpipe
