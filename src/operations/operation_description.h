// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <variant>

#include "common.h"

namespace linpipe {

struct Argument {
  enum class Type {
    BOOL,
    INT,
    FLOAT,
    STRING,
    PATH,
    INT_LIST,
    FLOAT_LIST,
    STRING_LIST,
    PATH_LIST,
  };

  // The alternatives are indexed by Type.
  using Value = std::variant<bool, int64_t, double, std::string, std::filesystem::path,
                             std::vector<int64_t>, std::vector<double>, std::vector<std::string>, std::vector<std::filesystem::path>>;

  template<Type T>
  using ValueType = std::variant_alternative_t<static_cast<size_t>(T), Value>;

  static constexpr bool is_list(Type type) { return type >= Type::INT_LIST; }
};

static_assert(std::variant_size_v<Argument::Value> == static_cast<size_t>(Argument::Type::PATH_LIST) + 1);
static_assert(std::is_same_v<Argument::ValueType<Argument::Type::BOOL>, bool>);
static_assert(std::is_same_v<Argument::ValueType<Argument::Type::INT>, int64_t>);
static_assert(std::is_same_v<Argument::ValueType<Argument::Type::FLOAT>, double>);
static_assert(std::is_same_v<Argument::ValueType<Argument::Type::STRING>, std::string>);
static_assert(std::is_same_v<Argument::ValueType<Argument::Type::PATH>, std::filesystem::path>);
static_assert(std::is_same_v<Argument::ValueType<Argument::Type::INT_LIST>, std::vector<int64_t>>);
static_assert(std::is_same_v<Argument::ValueType<Argument::Type::FLOAT_LIST>, std::vector<double>>);
static_assert(std::is_same_v<Argument::ValueType<Argument::Type::STRING_LIST>, std::vector<std::string>>);
static_assert(std::is_same_v<Argument::ValueType<Argument::Type::PATH_LIST>, std::vector<std::filesystem::path>>);

struct OptionDescription {
  std::string name;
  Argument::Type type;
  // Written as on the command line after `--name`, i.e., tokenized for list types.
  std::optional<std::string> default_value = std::nullopt;
  std::string help;
};

struct PositionalDescription {
  Argument::Type type; // always a list type
  std::string help;
};

struct OperationDescription {
  std::string name;
  std::string help;
  std::vector<OptionDescription> options;
  std::optional<PositionalDescription> positional = std::nullopt;
};

} // namespace linpipe
