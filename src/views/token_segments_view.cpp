// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/token_segments_layer.h"
#include "views/token_segments_view.h"

namespace linpipe {

bool TokenSegmentsView::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return tokens_view().matches(parse_selectors(selector.value));
  if (selector.key == "kind") return selector.matches(kind());
  return View::matches_selector(selector);
}

std::vector<Ref<Layer>> TokenSegmentsView::to_layers() const {
  auto segments = make_ref<TokenSegmentsLayer>(layer().name(), share_independent(tokens_view()), kind());
  for (ptrdiff_t i = 0; i < static_cast<ptrdiff_t>(num_segments()); i++) segments->add_segment(segment(i).end);
  return {with_layer_metadata(std::move(segments))};
}

} // namespace linpipe
