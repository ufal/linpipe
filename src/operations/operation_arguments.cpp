// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <charconv>
#include <cmath>

#include "lib/fast_float/fast_float.h"
#include "operations/did_you_mean.h"
#include "operations/operation_arguments.h"
#include "operations/pipeline_arguments.h"
#include "utils/path_utf8.h"

namespace linpipe {

namespace {

bool is_option(std::string_view token) {
  return token.size() > 2 && token[0] == '-' && token[1] == '-' && token[2] != '-';
}

// Returns the option and whether it was negated using the `no_` prefix.
std::pair<const OptionDescription&, bool> find_option(const OperationDescription& operation, std::string_view name) {
  for (const auto& option : operation.options) {
    if (option.name == name)
      return {option, false};
    if (option.type == Argument::Type::BOOL && name.starts_with("no_") && name.substr(3) == option.name)
      return {option, true};
  }

  std::vector<std::string> candidates;
  for (const auto& option : operation.options) {
    candidates.push_back(option.name);
    if (option.type == Argument::Type::BOOL)
      candidates.push_back("no_" + option.name);
  }
  throw LinPipeError("Unknown option '--{}' in operation '-{}'{}", name, operation.name, did_you_mean(name, candidates, "--"));
}

template<Argument::Type T>
Argument::Value make_value(Argument::ValueType<T> value) {
  return Argument::Value{std::in_place_index<static_cast<size_t>(T)>, std::move(value)};
}

bool parse_bool(std::string_view value, std::string_view what) {
  if (value == "true" || value == "1")
    return true;
  if (value == "false" || value == "0")
    return false;
  throw LinPipeError("Invalid bool value '{}' for {}; expected 'true', 'false', '1', or '0'", value, what);
}

int64_t parse_int(std::string_view value, std::string_view what) {
  int64_t result = 0;
  auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), result);
  if (ec == std::errc::result_out_of_range)
    throw LinPipeError("Integer value '{}' for {} is out of range", value, what);
  if (ec != std::errc{} || ptr != value.data() + value.size())
    throw LinPipeError("Invalid integer value '{}' for {}", value, what);
  return result;
}

double parse_float(std::string_view value, std::string_view what) {
  double result = 0;
  auto [ptr, ec] = fast_float::from_chars(value.data(), value.data() + value.size(), result);
  if (ec != std::errc{} || ptr != value.data() + value.size() || !std::isfinite(result))
    throw LinPipeError("Invalid float value '{}' for {}", value, what);
  return result;
}

template<Argument::Type T, typename Parser>
Argument::Value parse_list(std::span<const std::string_view> values, Parser parser) {
  Argument::ValueType<T> result;
  result.reserve(values.size());
  for (auto value : values)
    result.push_back(parser(value));
  return make_value<T>(std::move(result));
}

// For non-list types, exactly one value must be given.
Argument::Value parse_value(Argument::Type type, std::span<const std::string_view> values, std::string_view what) {
  using enum Argument::Type;
  assert(Argument::is_list(type) || values.size() == 1);

  switch (type) {
    case BOOL:
      return make_value<BOOL>(parse_bool(values[0], what));
    case INT:
      return make_value<INT>(parse_int(values[0], what));
    case FLOAT:
      return make_value<FLOAT>(parse_float(values[0], what));
    case STRING:
      return make_value<STRING>(std::string{values[0]});
    case PATH:
      return make_value<PATH>(path_from_utf8(values[0]));
    case INT_LIST:
      return parse_list<INT_LIST>(values, [what](std::string_view value) { return parse_int(value, what); });
    case FLOAT_LIST:
      return parse_list<FLOAT_LIST>(values, [what](std::string_view value) { return parse_float(value, what); });
    case STRING_LIST:
      return parse_list<STRING_LIST>(values, [](std::string_view value) { return std::string{value}; });
    case PATH_LIST:
      return parse_list<PATH_LIST>(values, [](std::string_view value) { return path_from_utf8(value); });
  }
  throw LinPipeError("Unknown argument type {} for {}", static_cast<int>(type), what);
}

} // namespace

bool OperationArguments::is_operation(std::string_view token) {
  return token.size() > 1 && token[0] == '-' && token[1] != '-' && token[1] != '.' && (token[1] < '0' || token[1] > '9');
}

OperationArguments OperationArguments::parse(const OperationDescription& operation, std::span<const std::string_view> tokens, size_t& position) {
  OperationArguments result;
  result.operation_ = operation.name;

  std::vector<std::string_view> positional;
  bool only_positional = false;

  for (; position < tokens.size(); position++) {
    std::string_view token = tokens[position];

    // "--" toggles a mode in which all tokens are positional arguments
    if (only_positional) {
      if (token == "--")
        only_positional = false;
      else
        positional.push_back(token);
      continue;
    }

    if (is_operation(token))
      break;

    if (token == "--") {
      only_positional = true;
      continue;
    }

    if (!is_option(token)) {
      positional.push_back(token);
      continue;
    }

    size_t eq = token.find('=');
    std::string_view name = token.substr(2, eq == std::string_view::npos ? std::string_view::npos : eq - 2);
    if (name.empty())
      throw LinPipeError("Option name expected before '=' in '{}' in operation '-{}'", token, operation.name);

    auto [option, negated] = find_option(operation, name);
    std::string what = fmt::format("option '--{}' of operation '-{}'", name, operation.name);

    std::span<const std::string_view> values;
    std::string_view inline_value;
    if (eq != std::string_view::npos) {
      inline_value = token.substr(eq + 1);
      values = {&inline_value, 1};
    }

    Argument::Value value;
    if (option.type == Argument::Type::BOOL) {
      if (negated && !values.empty())
        throw LinPipeError("Option '--{}' of operation '-{}' does not accept a value", name, operation.name);
      value = make_value<Argument::Type::BOOL>(values.empty() ? !negated : parse_bool(values[0], what));
    } else {
      if (values.empty() && Argument::is_list(option.type)) {
        size_t start = position + 1;
        while (position + 1 < tokens.size() && tokens[position + 1] != "--" && !is_operation(tokens[position + 1]) && !is_option(tokens[position + 1]))
          position++;
        values = tokens.subspan(start, position + 1 - start);
      } else if (values.empty()) {
        if (position + 1 >= tokens.size() || tokens[position + 1] == "--" || is_operation(tokens[position + 1]) || is_option(tokens[position + 1]))
          throw LinPipeError("Value expected for {}", what);
        values = tokens.subspan(++position, 1);
      }
      value = parse_value(option.type, values, what);
    }
    result.options_.insert_or_assign(option.name, std::move(value));
  }

  for (const auto& option : operation.options) {
    if (!option.default_value || result.options_.contains(option.name))
      continue;

    std::string what = fmt::format("the default value of option '--{}' of operation '-{}'", option.name, operation.name);
    const std::string& default_value = *option.default_value;
    if (Argument::is_list(option.type)) {
      std::vector<std::string> default_tokens = PipelineArguments::tokenize(default_value);
      std::vector<std::string_view> values(default_tokens.begin(), default_tokens.end());
      result.options_.emplace(option.name, parse_value(option.type, values, what));
    } else {
      std::string_view value = default_value;
      result.options_.emplace(option.name, parse_value(option.type, {&value, 1}, what));
    }
  }

  if (operation.positional) {
    std::string what = fmt::format("positional arguments of operation '-{}'", operation.name);
    result.positional_ = parse_value(operation.positional->type, positional, what);
  } else if (!positional.empty()) {
    throw LinPipeError("Operation '-{}' does not accept positional arguments, but found '{}'", operation.name, positional.front());
  }

  return result;
}

} // namespace linpipe
