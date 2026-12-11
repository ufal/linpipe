// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/token_spans_layer.h"
#include "views/token_spans_view.h"

namespace linpipe {

bool TokenSpansView::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return tokens_view().matches(parse_selectors(selector.value));
  return View::matches_selector(selector);
}

std::vector<std::unique_ptr<Layer>> TokenSpansView::to_layer() const {
  std::vector<std::unique_ptr<Layer>> layers;
  auto spans = std::make_unique<TokenSpansLayer>(std::string_view{}, recreate(tokens_view(), layers));
  // The spans are copied in order, so identical spans keep their relative order.
  for (ptrdiff_t i = 0; i < static_cast<ptrdiff_t>(num_spans()); i++) spans->add_span(span(i));
  add_with_layer_metadata(std::move(spans), layers);
  return layers;
}

} // namespace linpipe
