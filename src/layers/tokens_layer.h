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
#include "views/plain_text_view.h"

namespace linpipe {

class TokensLayer : public TypedLayer<TokensLayer> {
 public:
  static constexpr std::string_view TYPE = "tokens";

  explicit TokensLayer(std::string_view name = {}, std::unique_ptr<PlainTextView> plain_text_view = nullptr)
      : TypedLayer(name.empty() ? TYPE : name), plain_text_view_(std::move(plain_text_view)) {}

  // The plain text the tokens come from, if any; it can be set only in the constructor.
  const PlainTextView* plain_text_view() const { return plain_text_view_.get(); }
  std::vector<const Layer*> references() const override;

  // Negative indices count from the end; an index out of range throws.
  // The token ranges are byte offsets in the UTF-8 plain text.
  size_t num_tokens() const;
  std::string_view token(ptrdiff_t index) const;
  std::optional<Range> token_range(ptrdiff_t index) const;

  // A token equal to the part of the plain text given by its range is not stored.
  void add_token(std::string_view token, std::optional<Range> range = {});
  void clear();

  Json to_json() const override;
  std::string to_html() const override;

 protected:
  void from_json(Json& json, const Document* document) override;
  // Additionally to the generic selectors, any number of "ref" selectors can be given, as in TokensView::matches_selector.
  bool matches_selector(const Selector& selector) const override;

  static std::span<const ViewProvider> provided_views();
  friend TypedLayer;

 private:
  static constexpr size_t OMITTED = ~(SIZE_MAX >> 1);

  size_t token_index(ptrdiff_t index) const;
  void check_range(const Range& range) const;
  std::string_view plain_text_part(const Range& range) const;
  void append_stored_token(std::string_view token);

  std::unique_ptr<PlainTextView> plain_text_view_;
  // The stored tokens are concatenated in tokens_, and token_ends_ contains the end of every token in tokens_;
  // the tokens given by their range in the plain text are not stored and have the OMITTED bit set in token_ends_.
  // The token_ranges_ contains the ranges of the tokens, with Range::NONE for tokens without a range.
  // Both token_ends_ and token_ranges_ can be shorter than num_tokens(); the missing tokens are omitted
  // and the missing ranges are Range::NONE.
  std::string tokens_;
  std::vector<size_t> token_ends_;
  std::vector<Range> token_ranges_;
};

} // namespace linpipe
