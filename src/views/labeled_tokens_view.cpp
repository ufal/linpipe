// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/labeled_tokens_layer.h"
#include "views/labeled_tokens_view.h"

namespace linpipe {

bool LabeledTokensView::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return tokens_view().matches(parse_selectors(selector.value));
  if (selector.key == "tagset") return selector.matches(tagset());
  if (selector.key == "span_encoding") return selector.matches(span_encoding().name());
  return View::matches_selector(selector);
}

std::vector<std::unique_ptr<Layer>> LabeledTokensView::to_layer() const {
  std::vector<std::unique_ptr<Layer>> layers;
  auto labeled = std::make_unique<LabeledTokensLayer>(std::string_view{}, recreate(tokens_view(), layers), tagset(), span_encoding());
  for (ptrdiff_t i = 0; i < static_cast<ptrdiff_t>(num_tokens()); i++) labeled->add_label(label(i));
  add_with_layer_metadata(std::move(labeled), layers);
  return layers;
}

} // namespace linpipe
