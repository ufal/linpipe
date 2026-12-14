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

class TokenSegmentsLayer : public TypedLayer<TokenSegmentsLayer> {
 public:
  static constexpr std::string_view TYPE = "token_segments";

  // The tokens the segments consist of; it is required and throws if missing, which happens only in an empty layer
  // created by Layer::create. It can be set only in the constructor.
  const TokensView& tokens_view() const;
  std::vector<const Layer*> references() const override;

  // The kind of the segments (e.g., "sentences" or "paragraphs"), empty when unknown; it can be set only in
  // the constructor.
  const std::string& kind() const { return kind_; }

  // The segments are non-empty half-open ranges of token indices, which follow each other without gaps starting
  // at the first token, so they are stored just by their ends; the tokens after the end of the last segment
  // belong to no segment. Negative indices count from the end; an index out of range throws.
  size_t num_segments() const { return segment_ends_.size(); }
  Range segment(ptrdiff_t index) const;
  // The index of the segment containing the given token; negative indices count from the end of the tokens,
  // and throws if the token is out of range or belongs to no segment.
  size_t token_to_segment(ptrdiff_t token) const;

  // Append a segment ending before the given token, which must be after the end of the last segment
  // and must not exceed the number of tokens.
  void add_segment(size_t end);
  void clear();

  Json to_json() const override;
  std::string to_html() const override;

 protected:
  explicit TokenSegmentsLayer(std::string_view name = {}, Ref<const TokensView> tokens_view = nullptr, std::string_view kind = {})
      : TypedLayer(name.empty() ? TYPE : name), tokens_view_(std::move(tokens_view)), kind_(kind) {}

  void from_json(Json& json, const Document* document) override;
  // Additionally to the generic selectors, the "ref" and "kind" selectors are matched as in TokenSegmentsView::matches_selector.
  bool matches_selector(const Selector& selector) const override;

  static std::span<const ViewProvider> provided_views();
  friend TypedLayer;

 private:
  Ref<const TokensView> tokens_view_;
  std::string kind_;
  std::vector<size_t> segment_ends_;
};

} // namespace linpipe
