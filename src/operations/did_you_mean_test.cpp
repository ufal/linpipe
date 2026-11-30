// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "lib/doctest/doctest.h"
#include "operations/did_you_mean.h"

namespace linpipe {

TEST_CASE("did_you_mean") {
  std::vector<std::string> candidates{"format", "load", "save", "tokenize"};
  CHECK(did_you_mean("lod", candidates, "-") == "; did you mean '-load'?");
  CHECK(did_you_mean("tokenise", candidates) == "; did you mean 'tokenize'?");
  CHECK(did_you_mean("fromat", candidates) == "; did you mean 'format'?");
  CHECK(did_you_mean("xyz", candidates).empty());
  CHECK(did_you_mean("lod", {}).empty());
}

} // namespace linpipe
