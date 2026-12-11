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
#include "views/tokens_view.h"

namespace linpipe {

class TokenSpansView : public TypedView<TokenSpansView> {
 public:
  static constexpr std::string_view TYPE = "token_spans";

  // The tokens the spans belong to.
  virtual const TokensView& tokens_view() const = 0;

  // The spans are half-open ranges of token indices, sorted by start ascending and then by end descending,
  // so every span precedes the spans nested in it (from the outermost to the innermost). Spans may nest
  // and overlap; identical spans are allowed and kept in insertion order.
  // Negative indices count from the end; an index out of range throws.
  virtual size_t num_spans() const = 0;
  virtual Range span(ptrdiff_t index) const = 0;

  std::vector<std::unique_ptr<Layer>> to_layer() const override;

 protected:
  TokenSpansView(const Layer& layer, std::vector<Selector> selectors) : TypedView(layer, std::move(selectors)) {}

  // Additionally to the canonical selectors, any number of "ref" selectors can be given, the value of each
  // containing selectors the tokens view must match.
  bool matches_selector(const Selector& selector) const override;
};

} // namespace linpipe
