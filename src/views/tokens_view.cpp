// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/tokens_layer.h"
#include "views/tokens_view.h"

namespace linpipe {

bool TokensView::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return plain_text_view() != nullptr && plain_text_view()->matches(parse_selectors(selector.value));
  return View::matches_selector(selector);
}

std::vector<std::unique_ptr<Layer>> TokensView::to_layer() const {
  std::vector<std::unique_ptr<Layer>> layers;
  const auto* plain_text = plain_text_view();
  auto tokens = std::make_unique<TokensLayer>(std::string_view{}, plain_text ? recreate(*plain_text, layers) : nullptr);
  for (ptrdiff_t i = 0; i < static_cast<ptrdiff_t>(num_tokens()); i++) tokens->add_token(token(i), token_range(i));
  add_with_layer_metadata(std::move(tokens), layers);
  return layers;
}

} // namespace linpipe
