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
#include "core/view.h"
#include "views/token_spans_view.h"

namespace linpipe {

class LabeledTokenSpansView : public TypedView<LabeledTokenSpansView> {
 public:
  static constexpr std::string_view TYPE = "labeled_token_spans";

  // The token spans the labels belong to.
  virtual const TokenSpansView& token_spans_view() const = 0;
  // The tagset of the labels, empty when unknown.
  virtual std::string_view tagset() const = 0;

  // The labels are indexed by the spans; negative indices count from the end; an index out of range throws.
  virtual size_t num_spans() const = 0;
  // The labels can be empty, which is the default for spans without a label.
  virtual std::string_view label(ptrdiff_t index) const = 0;

  std::vector<std::unique_ptr<Layer>> to_layer() const override;

 protected:
  LabeledTokenSpansView(const Layer& layer, std::vector<Selector> selectors) : TypedView(layer, std::move(selectors)) {}

  // Additionally to the canonical selectors, any number of "ref" selectors can be given, the value of each
  // containing selectors the token spans view must match. The "tagset" selector is matched against the view
  // property, so it matches also the empty tagset omitted from the canonical selectors.
  bool matches_selector(const Selector& selector) const override;
};

} // namespace linpipe
