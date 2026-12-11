// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include "common.h"
#include "core/range.h"
#include "core/view.h"
#include "views/plain_text_view.h"

namespace linpipe {

class TokensView : public TypedView<TokensView> {
 public:
  static constexpr std::string_view TYPE = "tokens";

  // The plain text the tokens come from, if any.
  virtual const PlainTextView* plain_text_view() const = 0;

  // Negative indices count from the end; an index out of range throws.
  // The token ranges are byte offsets in the UTF-8 plain text.
  virtual size_t num_tokens() const = 0;
  virtual std::string_view token(ptrdiff_t index) const = 0;
  virtual std::optional<Range> token_range(ptrdiff_t index) const = 0;

  std::vector<std::unique_ptr<Layer>> to_layer() const override;

 protected:
  TokensView(const Layer& layer, std::vector<Selector> selectors) : TypedView(layer, std::move(selectors)) {}

  // Additionally to the canonical selectors, any number of "ref" selectors can be given, the value of each
  // containing selectors the plain text view must match.
  bool matches_selector(const Selector& selector) const override;
};

} // namespace linpipe
