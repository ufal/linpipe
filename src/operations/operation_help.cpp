// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "operations/operation_help.h"

namespace linpipe {

namespace {

constexpr size_t WIDTH = 80;
constexpr size_t HELP_INDENT = 6;

// Appends the words of the text filled to WIDTH columns, the first line starting
// with the given prefix and the following ones indented by the given number of spaces.
void fill(std::string& output, std::string_view text, std::string_view prefix, size_t indent) {
  std::string line{prefix};
  bool line_empty = true;
  for (size_t start = 0; start < text.size();) {
    if (text[start] == ' ' || text[start] == '\n') {
      start++;
      continue;
    }
    size_t end = std::min(text.find_first_of(" \n", start), text.size());
    std::string_view word = text.substr(start, end - start);
    if (!line_empty && line.size() + 1 + word.size() > WIDTH) {
      output.append(line).push_back('\n');
      line.assign(indent, ' ');
      line_empty = true;
    }
    if (!line_empty)
      line.push_back(' ');
    line.append(word);
    line_empty = false;
    start = end;
  }
  output.append(line).push_back('\n');
}

std::string reflow(std::string_view text, size_t indent) {
  std::string output, prefix(indent, ' ');
  size_t block_start = std::string_view::npos, block_end = 0;
  bool after_blank = false;

  auto flush = [&] {
    if (block_start == std::string_view::npos)
      return;
    std::string_view block = text.substr(block_start, block_end - block_start);
    if (block.starts_with("- "))
      fill(output, block.substr(2), prefix + "- ", indent + 2);
    else
      fill(output, block, prefix, indent);
    block_start = std::string_view::npos;
  };

  for (size_t start = 0; start < text.size();) {
    size_t end = std::min(text.find('\n', start), text.size());
    std::string_view line = text.substr(start, end - start);
    if (line.find_first_not_of(' ') == std::string_view::npos) {
      flush();
      after_blank = true;
    } else {
      if (block_start == std::string_view::npos || line.starts_with("- ")) {
        flush();
        if (after_blank && !output.empty())
          output.push_back('\n');
        after_blank = false;
        block_start = start;
      }
      block_end = end;
    }
    start = end + 1;
  }
  flush();
  return output;
}

std::string_view first_paragraph(std::string_view text) {
  return text.substr(0, text.find("\n\n"));
}

std::string metavar(Argument::Type type) {
  using enum Argument::Type;
  switch (type) {
    case BOOL:
      return "";
    case INT:
      return "INT";
    case FLOAT:
      return "FLOAT";
    case STRING:
      return "STRING";
    case PATH:
      return "PATH";
    case INT_LIST:
      return "INT...";
    case FLOAT_LIST:
      return "FLOAT...";
    case STRING_LIST:
      return "STRING...";
    case PATH_LIST:
      return "PATH...";
  }
  throw LinPipeError("Unknown argument type {}", static_cast<int>(type));
}

std::string option_label(const OptionDescription& option) {
  std::string label;
  if (option.type == Argument::Type::BOOL)
    label = fmt::format("--[no_]{}", option.name);
  else if (Argument::is_list(option.type))
    label = fmt::format("--{} {}", option.name, metavar(option.type));
  else
    label = fmt::format("--{}={}", option.name, metavar(option.type));
  if (option.default_value)
    label += option.default_value->empty() ? " (default: \"\")" : fmt::format(" (default: {})", *option.default_value);
  return label;
}

} // namespace

std::string OperationHelp::overview(std::span<const OperationDescription> operations) {
  std::string output =
      "Usage: linpipe -operation [options] [arguments] [-operation ...]\n"
      "       linpipe --help [operation]\n"
      "       linpipe --version\n"
      "\n";
  output += reflow(
      "A pipeline is a sequence of operations, each starting with `-name` and followed "
      "by its options and positional arguments:\n"
      "- `--name=value` and `--name value` set an option;\n"
      "- `--name a b c` sets a list option to several values;\n"
      "- `--flag` and `--no_flag` set a boolean option to true or false;\n"
      "- `--` makes all following arguments positional until the next `--`.",
      0);

  output += "\nOperations:\n";
  size_t column = 0;
  for (const auto& operation : operations)
    column = std::max(column, operation.name.size());
  column += 2 + 1 + 2; // indent, the dash, and a gap
  for (const auto& operation : operations) {
    std::string text = reflow(first_paragraph(operation.help), column);
    std::string label = fmt::format("  -{}", operation.name);
    text.replace(0, label.size(), label);
    output += text;
  }

  output += "\n";
  output += reflow(
      "Run `linpipe --help operation` to show the options of the given operation. "
      "For the full documentation, visit the LinPipe homepage <https://linpipe.org/>.",
      0);
  return output;
}

std::string OperationHelp::operation(const OperationDescription& operation) {
  std::string output = fmt::format("Usage: linpipe -{}", operation.name);
  if (!operation.options.empty())
    output += " [options]";
  if (operation.positional)
    output += fmt::format(" [{}]", metavar(operation.positional->type));
  output += "\n\n";
  output += reflow(operation.help, 0);

  if (!operation.options.empty()) {
    output += "\nOptions:\n";
    for (const auto& option : operation.options)
      output += fmt::format("  {}\n{}", option_label(option), reflow(option.help, HELP_INDENT));
  }

  if (operation.positional)
    output += fmt::format("\nPositional arguments:\n  {}\n{}", metavar(operation.positional->type), reflow(operation.positional->help, HELP_INDENT));

  return output;
}

} // namespace linpipe
