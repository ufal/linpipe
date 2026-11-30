// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "operations/did_you_mean.h"
#include "operations/pipeline_arguments.h"

namespace linpipe {

std::vector<OperationArguments> PipelineArguments::parse(std::span<const std::string_view> tokens, std::span<const OperationDescription> descriptions) {
  std::vector<OperationArguments> result;

  for (size_t position = 0; position < tokens.size();) {
    std::string_view token = tokens[position++];
    if (!OperationArguments::is_operation(token))
      throw LinPipeError("The pipeline must start with an operation, but found '{}'", token);
    if (token.find('=') != std::string_view::npos)
      throw LinPipeError("Operation name cannot contain '=' in '{}'; options are written as '--name=value'", token);

    const OperationDescription& description = find_operation(descriptions, token.substr(1));
    result.push_back(OperationArguments::parse(description, tokens, position));
  }

  return result;
}

const OperationDescription& PipelineArguments::find_operation(std::span<const OperationDescription> descriptions, std::string_view name) {
  for (const auto& description : descriptions)
    if (description.name == name)
      return description;

  std::vector<std::string> candidates;
  for (const auto& description : descriptions)
    candidates.push_back(description.name);
  throw LinPipeError("Unknown operation '-{}'{}", name, did_you_mean(name, candidates, "-"));
}

std::vector<std::string> PipelineArguments::tokenize(std::string_view description) {
  std::vector<std::string> tokens;
  std::string token;
  bool in_token = false;
  char quote = '\0';

  for (size_t i = 0; i < description.size(); i++) {
    char c = description[i];
    if (c == '\\' && i + 1 < description.size() && (description[i + 1] == '"' || description[i + 1] == '\'' || description[i + 1] == '\\')) {
      token.push_back(description[++i]);
      in_token = true;
    } else if ((c == '"' || c == '\'') && (!quote || c == quote)) {
      quote = quote ? '\0' : c;
      in_token = true;
    } else if (!quote && (c == ' ' || c == '\t' || c == '\n' || c == '\r')) {
      if (in_token) {
        tokens.push_back(std::move(token));
        token.clear();
        in_token = false;
      }
    } else {
      token.push_back(c);
      in_token = true;
    }
  }

  if (quote)
    throw LinPipeError("Closing quote missing in description '{}'", description);

  if (in_token)
    tokens.push_back(std::move(token));

  return tokens;
}

} // namespace linpipe
