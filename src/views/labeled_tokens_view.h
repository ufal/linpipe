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
#include "core/span_encoding.h"
#include "core/view.h"
#include "views/tokens_view.h"

namespace linpipe {

class LabeledTokensView : public TypedView<LabeledTokensView> {
 public:
  static constexpr std::string_view TYPE = "labeled_tokens";

  // The tokens the labels belong to.
  virtual const TokensView& tokens_view() const = 0;
  // The tagset of the labels, empty when unknown.
  virtual std::string_view tagset() const = 0;
  virtual SpanEncoding span_encoding() const = 0;

  // The labels are indexed by the tokens; negative indices count from the end; an index out of range throws.
  virtual size_t num_tokens() const = 0;
  // The labels can be empty, which is the default for tokens without a label.
  virtual std::string_view label(ptrdiff_t index) const = 0;

  std::vector<std::unique_ptr<Layer>> to_layer() const override;

 protected:
  LabeledTokensView(const Layer& layer, std::vector<Selector> selectors) : TypedView(layer, std::move(selectors)) {}

  // Additionally to the canonical selectors, any number of "ref" selectors can be given, the value of each
  // containing selectors the tokens view must match. The "tagset" and "span_encoding" selectors are matched
  // against the view properties, so they match also the default values omitted from the canonical selectors.
  bool matches_selector(const Selector& selector) const override;
};

} // namespace linpipe
