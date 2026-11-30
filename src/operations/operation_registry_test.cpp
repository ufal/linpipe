// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <algorithm>

#include "lib/doctest/doctest.h"
#include "lib/hash_set.h"
#include "operations/operation_arguments.h"
#include "operations/operation_registry.h"

namespace linpipe {

namespace {

bool is_valid_name(std::string_view name) {
  return !name.empty() && std::ranges::all_of(name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

bool is_valid_positional(const std::optional<PositionalDescription>& positional) {
  return !positional || (Argument::is_list(positional->type) && !positional->help.empty());
}

} // namespace

TEST_CASE("OperationRegistry") {
  HashSet<std::string> operation_names;
  for (const auto& operation : OperationRegistry::operations()) {
    CAPTURE(operation.name);
    CHECK(is_valid_name(operation.name));
    CHECK(operation_names.insert(operation.name).second);
    CHECK(!operation.help.empty());

    HashSet<std::string> option_names;
    for (const auto& option : operation.options) {
      CAPTURE(option.name);
      CHECK(is_valid_name(option.name));
      CHECK(!option.name.starts_with("no_"));
      CHECK(option_names.insert(option.name).second);
      CHECK(!option.help.empty());
    }

    CHECK(is_valid_positional(operation.positional));

    // parsing the operation without arguments parses all its default values
    size_t position = 0;
    CHECK_NOTHROW(OperationArguments::parse(operation, {}, position));
  }
}

} // namespace linpipe
