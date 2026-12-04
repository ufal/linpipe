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
#include "core/span_encoding.h"
#include "views/tokens_view.h"

namespace linpipe {

class LabeledTokensLayer : public TypedLayer<LabeledTokensLayer> {
 public:
  static constexpr std::string_view TYPE = "labeled_tokens";

  explicit LabeledTokensLayer(std::string_view name = {}, std::unique_ptr<TokensView> tokens_view = nullptr,
                              std::string_view tagset = {}, SpanEncoding span_encoding = SpanEncoding::NONE)
      : TypedLayer(name.empty() ? TYPE : name), tokens_view_(std::move(tokens_view)), tagset_(tagset), span_encoding_(span_encoding) {}

  // The tokens the labels belong to; it is required and throws if missing, which happens only in an empty layer
  // created by Layer::create. It can be set only in the constructor.
  const TokensView& tokens_view() const;
  std::vector<const Layer*> references() const override;

  // The tagset (empty when unknown) and the span encoding can be set only in the constructor.
  const std::string& tagset() const { return tagset_; }
  SpanEncoding span_encoding() const { return span_encoding_; }

  // The labels are indexed by the tokens; negative indices count from the end; an index out of range throws.
  size_t num_tokens() const;
  // The labels can be empty, which is the default for tokens without a label.
  std::string_view label(ptrdiff_t index) const;

  // Append a label of the next token, which must exist.
  void add_label(std::string_view label);
  void clear();

  Json to_json() const override;
  std::string to_html() const override;

 protected:
  void from_json(Json& json, const Document* document) override;
  // Additionally to the generic selectors, the "ref", "tagset", and "span_encoding" selectors are matched
  // as in LabeledTokensView::matches_selector.
  bool matches_selector(const Selector& selector) const override;

  static std::span<const ViewProvider> provided_views();
  friend TypedLayer;

 private:
  size_t label_index(ptrdiff_t index) const;
  void append_label(std::string_view label);

  std::unique_ptr<TokensView> tokens_view_;
  std::string tagset_;
  SpanEncoding span_encoding_;
  // The labels are concatenated in labels_, and label_ends_ contains the end of every added label in labels_.
  // The label_ends_ can be shorter than num_tokens(), with the remaining labels empty. All added labels,
  // including the trailing empty ones, are serialized, so add_label continues at the same token after loading.
  std::string labels_;
  std::vector<size_t> label_ends_;
};

} // namespace linpipe
