// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "lib/doctest/doctest.h"
#include "utils/env_utf8.h"
#include "utils/test_utils.h"

namespace linpipe {

TEST_CASE("getenv_int") {
  const char* name = "LINPIPE_GETENV_INT_TEST";
  CHECK(getenv_int(name, 7) == 7);
  for (auto [value, expected] : {std::pair{"0", 0}, {"42", 42}, {"-1", -1}}) {
    EnvGuard env(name, value);
    CHECK(getenv_int(name, 7) == expected);
  }

  LoggingLevelGuard logging(LoggingLevel::LEVEL_ERROR);
  for (const auto* value : {"", "x", "1x", " 1", "99999999999999999999"}) {
    EnvGuard env(name, value);
    CHECK(getenv_int(name, 7) == 7);
  }
}

} // namespace linpipe
