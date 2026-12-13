// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/token_spans_layer.h"
#include "utils/json_utils.h"
#include "views/token_spans_view.h"

namespace linpipe {

namespace {

class TokenSpansLayerView : public TokenSpansView {
 public:
  const TokensView& tokens_view() const override { return token_spans_layer().tokens_view(); }

  size_t num_spans() const override { return token_spans_layer().num_spans(); }
  Range span(ptrdiff_t index) const override { return token_spans_layer().span(index); }

 protected:
  TokenSpansLayerView(const TokenSpansLayer& layer, std::vector<Selector> selectors) : TokenSpansView(layer, std::move(selectors)) {}

 private:
  const TokenSpansLayer& token_spans_layer() const { return static_cast<const TokenSpansLayer&>(layer()); }
};

void check_span_end(const TokenSpansLayer& layer, const Range& span) {
  if (span.end > layer.tokens_view().num_tokens())
    throw LinPipeError("The span [{}, {}) of layer '{}:name={}' exceeds the {} tokens", span.start, span.end, layer.type(), layer.name(),
                       layer.tokens_view().num_tokens());
}

} // namespace

const TokensView& TokenSpansLayer::tokens_view() const {
  if (!tokens_view_) throw LinPipeError("The layer '{}:name={}' has no tokens view", type(), name());
  return *tokens_view_;
}

std::vector<const Layer*> TokenSpansLayer::references() const {
  if (tokens_view_) return tokens_view_->references();
  return {};
}

Range TokenSpansLayer::span(ptrdiff_t index) const {
  auto size = static_cast<ptrdiff_t>(spans_.size());
  if (index < -size || index >= size)
    throw LinPipeError("The span index {} is out of range for {} spans of layer '{}:name={}'", index, size, type(), name());
  return spans_[index < 0 ? index + size : index];
}

void TokenSpansLayer::add_span(const Range& span) {
  check_modifiable();
  if (span.start > span.end)
    throw LinPipeError("The span [{}, {}) of layer '{}:name={}' is invalid", span.start, span.end, type(), name());
  check_span_end(*this, span);
  // Only the sort order is enforced; nested, overlapping, and identical spans are all allowed.
  if (!spans_.empty()) {
    const Range& last = spans_.back();
    if (span.start < last.start || (span.start == last.start && span.end > last.end))
      throw LinPipeError("The span [{}, {}) of layer '{}:name={}' is not sorted after the span [{}, {})", span.start, span.end, type(),
                         name(), last.start, last.end);
  }
  spans_.push_back(span);
}

void TokenSpansLayer::clear() {
  check_modifiable();
  spans_.clear();
}

void TokenSpansLayer::from_json(Json& json, const Document* document) {
  Layer::from_json(json, document);
  tokens_view_ = reference_from_json<TokensView>(json, "tokens_view", document);
  if (!tokens_view_) throw LinPipeError("The layer '{}:name={}' has no 'tokens_view' reference", type(), name());

  if (json.contains("spans"))
    for (const auto& span : json_get<std::vector<Range>>(json, "spans")) add_span(span);
}

Json TokenSpansLayer::to_json() const {
  Json json = Layer::to_json();
  reference_to_json(json, "tokens_view", &tokens_view());
  if (!spans_.empty()) {
    Json& spans = json["spans"] = Json::array();
    for (const auto& span : spans_) {
      check_span_end(*this, span);
      spans.push_back(Json::array({span.start, span.end}));
    }
  }
  return json;
}

std::string TokenSpansLayer::to_html() const {
  return {};
}

bool TokenSpansLayer::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return tokens_view_ && tokens_view_->matches(parse_selectors(selector.value));
  return Layer::matches_selector(selector);
}

std::span<const ViewProvider> TokenSpansLayer::provided_views() {
  static const std::vector<ViewProvider> providers{
    {{{"type", std::string(TokenSpansView::TYPE)}, {"ref", "*"}},
     [](const Layer& layer, std::span<const Selector> selectors) -> Ref<const View> {
       const auto& token_spans = static_cast<const TokenSpansLayer&>(layer);
       // A layer without the required tokens view (only an empty one from Layer::create) provides no view; otherwise,
       // the view is provided only if it matches all the selectors, including the "ref" ones (see TokenSpansView::matches_selector).
       if (!token_spans.tokens_view_) return nullptr;
       auto view = make_ref<TokenSpansLayerView>(token_spans, std::vector<Selector>{{"type", std::string(TokenSpansView::TYPE)}});
       if (!view->matches(selectors)) return nullptr;
       return view;
     }},
  };
  return providers;
}

} // namespace linpipe
