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

bool TokensView::matches(std::span<const Selector> selectors) const {
  std::vector<Selector> others;
  for (const auto& selector : selectors)
    if (selector.key != "ref")
      others.push_back(selector);
    else if (plain_text_view() == nullptr || !plain_text_view()->matches(parse_selectors(selector.value)))
      return false;
  return TypedView::matches(others);
}

} // namespace linpipe
