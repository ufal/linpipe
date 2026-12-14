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

class TokenSegmentsView : public TypedView<TokenSegmentsView> {
 public:
  static constexpr std::string_view TYPE = "token_segments";

  // The tokens the segments consist of.
  virtual const TokensView& tokens_view() const = 0;

  // The kind of the segments (e.g., "sentences" or "paragraphs"), empty when unknown.
  virtual std::string_view kind() const = 0;

  // The segments are non-empty half-open ranges of token indices, which follow each other without gaps starting
  // at the first token; the tokens after the end of the last segment belong to no segment.
  // Negative indices count from the end; an index out of range throws.
  virtual size_t num_segments() const = 0;
  virtual Range segment(ptrdiff_t index) const = 0;
  // The index of the segment containing the given token; negative indices count from the end of the tokens,
  // and throws if the token is out of range or belongs to no segment.
  virtual size_t token_to_segment(ptrdiff_t token) const = 0;

  std::vector<Ref<Layer>> to_layers() const override;

 protected:
  TokenSegmentsView(const Layer& layer, std::vector<Selector> selectors) : TypedView(layer, std::move(selectors)) {}

  // Additionally to the canonical selectors, any number of "ref" selectors can be given, the value of each
  // containing selectors the tokens view must match. The "kind" selector is matched against the view property,
  // so it matches also the empty kind omitted from the canonical selectors.
  bool matches_selector(const Selector& selector) const override;
};

} // namespace linpipe
