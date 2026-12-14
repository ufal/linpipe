// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/token_segments_layer.h"
#include "utils/json_utils.h"
#include "views/token_segments_view.h"

namespace linpipe {

namespace {

class TokenSegmentsLayerView : public TokenSegmentsView {
 public:
  const TokensView& tokens_view() const override { return token_segments_layer().tokens_view(); }
  std::string_view kind() const override { return token_segments_layer().kind(); }

  size_t num_segments() const override { return token_segments_layer().num_segments(); }
  Range segment(ptrdiff_t index) const override { return token_segments_layer().segment(index); }
  size_t token_to_segment(ptrdiff_t token) const override { return token_segments_layer().token_to_segment(token); }

 protected:
  TokenSegmentsLayerView(const TokenSegmentsLayer& layer, std::vector<Selector> selectors)
      : TokenSegmentsView(layer, std::move(selectors)) {}

 private:
  const TokenSegmentsLayer& token_segments_layer() const { return static_cast<const TokenSegmentsLayer&>(layer()); }
};

void check_segment_end(const TokenSegmentsLayer& layer, size_t end) {
  if (end > layer.tokens_view().num_tokens())
    throw LinPipeError("The segment end {} of layer '{}:name={}' exceeds the {} tokens", end, layer.type(), layer.name(),
                       layer.tokens_view().num_tokens());
}

} // namespace

const TokensView& TokenSegmentsLayer::tokens_view() const {
  if (!tokens_view_) throw LinPipeError("The layer '{}:name={}' has no tokens view", type(), name());
  return *tokens_view_;
}

std::vector<const Layer*> TokenSegmentsLayer::references() const {
  if (tokens_view_) return tokens_view_->references();
  return {};
}

Range TokenSegmentsLayer::segment(ptrdiff_t index) const {
  auto size = static_cast<ptrdiff_t>(segment_ends_.size());
  if (index < -size || index >= size)
    throw LinPipeError("The segment index {} is out of range for {} segments of layer '{}:name={}'", index, size, type(), name());
  size_t i = index < 0 ? index + size : index;
  return {i ? segment_ends_[i - 1] : 0, segment_ends_[i]};
}

size_t TokenSegmentsLayer::token_to_segment(ptrdiff_t token) const {
  auto num_tokens = static_cast<ptrdiff_t>(tokens_view().num_tokens());
  if (token < -num_tokens || token >= num_tokens)
    throw LinPipeError("The token index {} is out of range for {} tokens of layer '{}:name={}'", token, num_tokens, type(), name());
  size_t index = token < 0 ? token + num_tokens : token;
  auto segment = std::ranges::upper_bound(segment_ends_, index);
  if (segment == segment_ends_.end())
    throw LinPipeError("The token {} of layer '{}:name={}' belongs to no segment", index, type(), name());
  return segment - segment_ends_.begin();
}

void TokenSegmentsLayer::add_segment(size_t end) {
  check_modifiable();
  check_segment_end(*this, end);
  size_t start = segment_ends_.empty() ? 0 : segment_ends_.back();
  if (end <= start)
    throw LinPipeError("The segment end {} of layer '{}:name={}' does not follow the segment start {}", end, type(), name(), start);
  segment_ends_.push_back(end);
}

void TokenSegmentsLayer::clear() {
  check_modifiable();
  segment_ends_.clear();
}

void TokenSegmentsLayer::from_json(Json& json, const Document* document) {
  Layer::from_json(json, document);
  tokens_view_ = reference_from_json<TokensView>(json, "tokens_view", document);
  if (!tokens_view_) throw LinPipeError("The layer '{}:name={}' has no 'tokens_view' reference", type(), name());

  if (json.contains("kind")) kind_ = json_extract<std::string>(json, "kind");
  if (json.contains("segment_ends"))
    for (size_t end : json_get<std::vector<size_t>>(json, "segment_ends")) add_segment(end);
}

Json TokenSegmentsLayer::to_json() const {
  Json json = Layer::to_json();
  reference_to_json(json, "tokens_view", &tokens_view());
  if (!kind_.empty()) json["kind"] = kind_;
  if (!segment_ends_.empty()) {
    // The ends are increasing, so checking the last one suffices.
    check_segment_end(*this, segment_ends_.back());
    json["segment_ends"] = segment_ends_;
  }
  return json;
}

std::string TokenSegmentsLayer::to_html() const {
  return {};
}

bool TokenSegmentsLayer::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return tokens_view_ && tokens_view_->matches(parse_selectors(selector.value));
  if (selector.key == "kind") return selector.matches(kind_);
  return Layer::matches_selector(selector);
}

std::span<const ViewProvider> TokenSegmentsLayer::provided_views() {
  static const std::vector<ViewProvider> providers{
    {{{"type", std::string(TokenSegmentsView::TYPE)}, {"ref", "*"}, {"kind", "*"}},
     [](const Layer& layer, std::span<const Selector> selectors) -> Ref<const View> {
       const auto& token_segments = static_cast<const TokenSegmentsLayer&>(layer);
       // A layer without the required tokens view (only an empty one from Layer::create) provides no view; otherwise,
       // the view is provided only if it matches all the selectors, including the "ref" ones (see TokenSegmentsView::matches_selector).
       if (!token_segments.tokens_view_) return nullptr;
       std::vector<Selector> canonical{{"type", std::string(TokenSegmentsView::TYPE)}};
       if (!token_segments.kind().empty()) canonical.push_back({"kind", token_segments.kind()});
       auto view = make_ref<TokenSegmentsLayerView>(token_segments, std::move(canonical));
       if (!view->matches(selectors)) return nullptr;
       return view;
     }},
  };
  return providers;
}

} // namespace linpipe
