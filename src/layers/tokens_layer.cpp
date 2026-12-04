// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <algorithm>

#include "layers/tokens_layer.h"
#include "utils/json_utils.h"
#include "views/tokens_view.h"

namespace linpipe {

namespace {

// The value of a "ref" selector contains selectors which the referenced plain text view must match (see View::matches).
bool matches_ref(const TokensLayer& layer, const Selector& ref) {
  return layer.plain_text_view() != nullptr && layer.plain_text_view()->matches(parse_selectors(ref.value));
}

class TokensLayerView : public TokensView {
 public:
  TokensLayerView(const TokensLayer& layer, std::vector<Selector> selectors) : TokensView(layer, std::move(selectors)) {}

  // The "ref" selectors, which are not canonical, are matched against the referenced plain text view.
  bool matches(std::span<const Selector> selectors) const override {
    std::vector<Selector> others;
    for (const auto& selector : selectors)
      if (selector.key != "ref")
        others.push_back(selector);
      else if (!matches_ref(tokens_layer(), selector))
        return false;
    return TokensView::matches(others);
  }

  size_t num_tokens() const override { return tokens_layer().num_tokens(); }
  std::string_view token(ptrdiff_t index) const override { return tokens_layer().token(index); }
  std::optional<Range> token_range(ptrdiff_t index) const override { return tokens_layer().token_range(index); }

 private:
  const TokensLayer& tokens_layer() const { return static_cast<const TokensLayer&>(layer()); }
};

} // namespace

std::vector<const Layer*> TokensLayer::references() const {
  if (plain_text_view_) return plain_text_view_->references();
  return {};
}

size_t TokensLayer::num_tokens() const {
  return std::max(token_ends_.size(), token_ranges_.size());
}

std::string_view TokensLayer::token(ptrdiff_t index) const {
  size_t i = token_index(index);
  if (i < token_ends_.size() && (token_ends_[i] & OMITTED) == 0) {
    size_t start = i ? token_ends_[i - 1] & ~OMITTED : 0;
    return std::string_view(tokens_).substr(start, token_ends_[i] - start);
  }
  return plain_text_part(token_ranges_[i]);
}

std::optional<Range> TokensLayer::token_range(ptrdiff_t index) const {
  size_t i = token_index(index);
  if (i < token_ranges_.size() && token_ranges_[i] != Range::NONE) return token_ranges_[i];
  return std::nullopt;
}

void TokensLayer::add_token(std::string_view token, std::optional<Range> range) {
  if (range == Range::NONE) range.reset();
  if (range) check_range(*range);

  size_t index = num_tokens();
  if (!range || !plain_text_view_ || plain_text_part(*range) != token) {
    token_ends_.resize(index, tokens_.size() | OMITTED);
    append_stored_token(token);
  }
  if (range) {
    token_ranges_.resize(index, Range::NONE);
    token_ranges_.push_back(*range);
  }
}

void TokensLayer::clear() {
  tokens_.clear();
  token_ends_.clear();
  token_ranges_.clear();
}

void TokensLayer::from_json(Json& json, const Document* document) {
  Layer::from_json(json, document);
  plain_text_view_ = reference_from_json<PlainTextView>(json, "plain_text_view", document);

  if (json.contains("tokens"))
    for (const auto& token : json_extract<std::vector<std::optional<std::string>>>(json, "tokens")) {
      if (token)
        append_stored_token(*token);
      else
        token_ends_.push_back(tokens_.size() | OMITTED);
    }
  if (json.contains("ranges"))
    for (const auto& range : json_get<std::vector<std::optional<Range>>>(json, "ranges")) {
      if (range) check_range(*range);
      token_ranges_.push_back(range.value_or(Range::NONE));
    }
  while (!token_ends_.empty() && (token_ends_.back() & OMITTED) != 0) token_ends_.pop_back();
  while (!token_ranges_.empty() && token_ranges_.back() == Range::NONE) token_ranges_.pop_back();

  for (size_t i = 0; i < num_tokens(); i++) {
    bool stored = i < token_ends_.size() && (token_ends_[i] & OMITTED) == 0;
    bool has_range = i < token_ranges_.size() && token_ranges_[i] != Range::NONE;
    if (!stored && (!plain_text_view_ || !has_range))
      throw LinPipeError("The token {} of layer '{}:name={}' is neither stored nor given by a range in a plain text", i, type(), name);
  }
}

Json TokensLayer::to_json() const {
  Json json = Layer::to_json();
  reference_to_json(json, "plain_text_view", plain_text_view_.get());
  if (!token_ends_.empty()) {
    Json& tokens = json["tokens"] = Json::array();
    size_t start = 0;
    for (size_t end : token_ends_) {
      if ((end & OMITTED) != 0)
        tokens.push_back(nullptr);
      else
        tokens.push_back(std::string_view(tokens_).substr(start, end - start));
      start = end & ~OMITTED;
    }
  }
  if (!token_ranges_.empty()) {
    Json& ranges = json["ranges"] = Json::array();
    for (const auto& range : token_ranges_)
      ranges.push_back(range != Range::NONE ? Json::array({range.start, range.end}) : Json());
  }
  return json;
}

std::string TokensLayer::to_html() const {
  return {};
}

size_t TokensLayer::token_index(ptrdiff_t index) const {
  auto size = static_cast<ptrdiff_t>(num_tokens());
  if (index < -size || index >= size)
    throw LinPipeError("The token index {} is out of range for {} tokens of layer '{}:name={}'", index, size, type(), name);
  return index < 0 ? index + size : index;
}

void TokensLayer::check_range(const Range& range) const {
  if (range.start > range.end)
    throw LinPipeError("The token range [{}, {}) of layer '{}:name={}' is invalid", range.start, range.end, type(), name);
  if (plain_text_view_ && range.end > plain_text_view_->text().size())
    throw LinPipeError("The token range [{}, {}) of layer '{}:name={}' exceeds the plain text of size {}", range.start, range.end, type(),
                       name, plain_text_view_->text().size());
}

std::string_view TokensLayer::plain_text_part(const Range& range) const {
  return plain_text_view_->text().substr(range.start, range.length());
}

void TokensLayer::append_stored_token(std::string_view token) {
  tokens_.append(token);
  token_ends_.push_back(tokens_.size());
}

std::span<const ViewProvider> TokensLayer::provided_views() {
  static const std::vector<ViewProvider> providers{
    {{{"type", std::string(TokensView::TYPE)}, {"ref", "*"}},
     [](const Layer& layer, std::span<const Selector> selectors, const Document* /*document*/) -> std::unique_ptr<View> {
       const auto& tokens_layer = static_cast<const TokensLayer&>(layer);
       for (const auto& selector : selectors)
         if (selector.key == "ref" && !matches_ref(tokens_layer, selector)) return nullptr;
       return std::make_unique<TokensLayerView>(tokens_layer, std::vector<Selector>{{"type", std::string(TokensView::TYPE)}});
     }},
  };
  return providers;
}

} // namespace linpipe
