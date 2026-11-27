// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <stdexcept>

#include "lib/doctest/doctest.h"
#include "utils/demangled_class_name.h"

namespace linpipe {

TEST_CASE("demangled_class_name") {
  CHECK(demangled_class_name(typeid(LinPipeError)) == "linpipe::LinPipeError");
  CHECK(demangled_class_name(typeid(std::runtime_error)) == "std::runtime_error");
}

} // namespace linpipe
