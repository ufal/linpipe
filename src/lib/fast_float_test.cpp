// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "common.h"
#include "lib/doctest/doctest.h"
#include "lib/fast_float/fast_float.h"

namespace linpipe {

namespace {

bool parse(std::string_view text, double& value) {
  auto [ptr, ec] = fast_float::from_chars(text.data(), text.data() + text.size(), value);
  return ec == std::errc{} && ptr == text.data() + text.size();
}

} // namespace

TEST_CASE("fast_float") {
  double value = 0;

  CHECK((parse("1.5", value) && value == 1.5));
  CHECK((parse("-.5", value) && value == -0.5));
  CHECK((parse("1e3", value) && value == 1000.0));
  CHECK(!parse("", value));
  CHECK(!parse("abc", value));
  CHECK(!parse("1.5x", value));
}

} // namespace linpipe
