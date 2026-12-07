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
#include "core/layer.h"
#include "core/range.h"
#include "views/tokens_view.h"

namespace linpipe {

class TokenSpansLayer : public TypedLayer<TokenSpansLayer> {
 public:
  static constexpr std::string_view TYPE = "token_spans";

  explicit TokenSpansLayer(std::string_view name = {}, std::unique_ptr<TokensView> tokens_view = nullptr)
      : TypedLayer(name.empty() ? TYPE : name), tokens_view_(std::move(tokens_view)) {}

  // The tokens the spans belong to; it is required and throws if missing, which happens only in an empty layer
  // created by Layer::create. It can be set only in the constructor.
  const TokensView& tokens_view() const;
  std::vector<const Layer*> references() const override;

  // The spans are half-open ranges of token indices, sorted by start ascending and then by end descending,
  // so every span precedes the spans nested in it (from the outermost to the innermost). Spans may nest
  // and overlap; identical spans are allowed and kept in insertion order.
  // Negative indices count from the end; an index out of range throws.
  size_t num_spans() const { return spans_.size(); }
  Range span(ptrdiff_t index) const;

  // Append a span, which must be valid for the tokens and must not precede the last span in the sort order;
  // a span identical to the last one is allowed and is placed after it.
  void add_span(const Range& span);
  void clear();

  Json to_json() const override;
  std::string to_html() const override;

 protected:
  void from_json(Json& json, const Document* document) override;
  // Additionally to the generic selectors, any number of "ref" selectors can be given, as in TokenSpansView::matches_selector.
  bool matches_selector(const Selector& selector) const override;

  static std::span<const ViewProvider> provided_views();
  friend TypedLayer;

 private:
  std::unique_ptr<TokensView> tokens_view_;
  std::vector<Range> spans_;
};

} // namespace linpipe
