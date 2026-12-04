// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "views/tokens_view.h"

namespace linpipe {

bool TokensView::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return plain_text_view() != nullptr && plain_text_view()->matches(parse_selectors(selector.value));
  return View::matches_selector(selector);
}

} // namespace linpipe
