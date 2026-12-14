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
#include "layers/token_segments_layer.h"
#include "layers/token_spans_layer.h"
#include "layers/tokens_layer.h"

namespace linpipe {

Ref<Layer> Layer::create(std::string_view type, std::string_view name) {
  if (type == LabeledTokenSpansLayer::TYPE) return make_ref<LabeledTokenSpansLayer>(name);
  if (type == LabeledTokensLayer::TYPE) return make_ref<LabeledTokensLayer>(name);
  if (type == PlainTextLayer::TYPE) return make_ref<PlainTextLayer>(name);
  if (type == TokenSegmentsLayer::TYPE) return make_ref<TokenSegmentsLayer>(name);
  if (type == TokenSpansLayer::TYPE) return make_ref<TokenSpansLayer>(name);
  if (type == TokensLayer::TYPE) return make_ref<TokensLayer>(name);

  throw LinPipeError("Cannot create a layer of an unknown type '{}'", type);
}

} // namespace linpipe
