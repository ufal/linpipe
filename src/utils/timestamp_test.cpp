// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "lib/doctest/doctest.h"
#include "utils/timestamp.h"

namespace linpipe {

TEST_CASE("current_timestamp") {
  std::string first = current_timestamp(), second = current_timestamp();

  REQUIRE(first.size() == "2026-01-01T12:00:00Z"sv.size());
  for (size_t i = 0; i < first.size(); i++)
    CHECK(("0000-00-00T00:00:00Z"sv[i] == '0' ? std::isdigit(first[i]) != 0 : "0000-00-00T00:00:00Z"sv[i] == first[i]));
  CHECK(first >= "2026-01-01T00:00:00Z");
  CHECK(first <= second);
}

} // namespace linpipe
