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
#include "lib/hash_map.h"
#include "operations/operation_description.h"

namespace linpipe {

class OperationArguments {
 public:
  const std::string& operation() const { return operation_; }

  bool has(std::string_view name) const { return options_.contains(name); }

  template<Argument::Type T>
  const Argument::ValueType<T>& get(std::string_view name) const {
    auto it = options_.find(name);
    if (it == options_.end())
      throw LinPipeError("Option '--{}' is not present in operation '-{}'", name, operation_);
    return std::get<static_cast<size_t>(T)>(it->second);
  }

  template<Argument::Type T>
  const Argument::ValueType<T>& positional() const {
    if (!positional_)
      throw LinPipeError("Positional arguments are not present in operation '-{}'", operation_);
    return std::get<static_cast<size_t>(T)>(*positional_);
  }

  // Parses the arguments of the given operation from tokens[position], stopping at the next operation token
  // (outside of the positional-only mode) or at the end; the position is updated accordingly.
  static OperationArguments parse(const OperationDescription& operation, std::span<const std::string_view> tokens, size_t& position);

  static bool is_operation(std::string_view token);

 private:
  std::string operation_;
  HashMap<std::string, Argument::Value> options_;
  std::optional<Argument::Value> positional_;
};

} // namespace linpipe
