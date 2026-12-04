// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "views/labeled_token_spans_view.h"

namespace linpipe {

bool LabeledTokenSpansView::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return token_spans_view().matches(parse_selectors(selector.value));
  if (selector.key == "tagset") return selector.matches(tagset());
  return View::matches_selector(selector);
}

} // namespace linpipe
