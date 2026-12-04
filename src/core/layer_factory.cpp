// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "core/layer.h"

// All layer types created by Layer::create
#include "layers/labeled_token_spans_layer.h"
#include "layers/labeled_tokens_layer.h"
#include "layers/plain_text_layer.h"
#include "layers/token_spans_layer.h"
#include "layers/tokens_layer.h"

namespace linpipe {

std::unique_ptr<Layer> Layer::create(std::string_view type, std::string_view name) {
  if (type == LabeledTokenSpansLayer::TYPE) return std::make_unique<LabeledTokenSpansLayer>(name);
  if (type == LabeledTokensLayer::TYPE) return std::make_unique<LabeledTokensLayer>(name);
  if (type == PlainTextLayer::TYPE) return std::make_unique<PlainTextLayer>(name);
  if (type == TokenSpansLayer::TYPE) return std::make_unique<TokenSpansLayer>(name);
  if (type == TokensLayer::TYPE) return std::make_unique<TokensLayer>(name);

  throw LinPipeError("Cannot create a layer of an unknown type '{}'", type);
}

} // namespace linpipe
