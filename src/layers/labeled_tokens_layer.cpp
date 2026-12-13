// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/labeled_tokens_layer.h"
#include "utils/json_utils.h"
#include "views/labeled_tokens_view.h"

namespace linpipe {

namespace {

class LabeledTokensLayerView : public LabeledTokensView {
 public:
  const TokensView& tokens_view() const override { return labeled_tokens_layer().tokens_view(); }
  std::string_view tagset() const override { return labeled_tokens_layer().tagset(); }
  SpanEncoding span_encoding() const override { return labeled_tokens_layer().span_encoding(); }

  size_t num_tokens() const override { return labeled_tokens_layer().num_tokens(); }
  std::string_view label(ptrdiff_t index) const override { return labeled_tokens_layer().label(index); }

 protected:
  LabeledTokensLayerView(const LabeledTokensLayer& layer, std::vector<Selector> selectors)
      : LabeledTokensView(layer, std::move(selectors)) {}

 private:
  const LabeledTokensLayer& labeled_tokens_layer() const { return static_cast<const LabeledTokensLayer&>(layer()); }
};

} // namespace

const TokensView& LabeledTokensLayer::tokens_view() const {
  if (!tokens_view_) throw LinPipeError("The layer '{}:name={}' has no tokens view", type(), name());
  return *tokens_view_;
}

std::vector<const Layer*> LabeledTokensLayer::references() const {
  if (tokens_view_) return tokens_view_->references();
  return {};
}

size_t LabeledTokensLayer::num_tokens() const {
  return tokens_view().num_tokens();
}

std::string_view LabeledTokensLayer::label(ptrdiff_t index) const {
  size_t i = label_index(index);
  if (i >= label_ends_.size()) return {};
  size_t start = i ? label_ends_[i - 1] : 0;
  return std::string_view(labels_).substr(start, label_ends_[i] - start);
}

void LabeledTokensLayer::add_label(std::string_view label) {
  check_modifiable();
  if (label_ends_.size() >= num_tokens())
    throw LinPipeError("Cannot add a label of token {} to layer '{}:name={}' with {} tokens", label_ends_.size(), type(), name(),
                       num_tokens());
  append_label(label);
}

void LabeledTokensLayer::clear() {
  check_modifiable();
  labels_.clear();
  label_ends_.clear();
}

void LabeledTokensLayer::from_json(Json& json, const Document* document) {
  Layer::from_json(json, document);
  tokens_view_ = reference_from_json<TokensView>(json, "tokens_view", document);
  if (!tokens_view_) throw LinPipeError("The layer '{}:name={}' has no 'tokens_view' reference", type(), name());
  if (json.contains("tagset")) tagset_ = json_extract<std::string>(json, "tagset");
  if (json.contains("span_encoding")) span_encoding_ = SpanEncoding::from_name(json_get<const std::string&>(json, "span_encoding"));

  if (json.contains("labels"))
    for (const auto& label : json_get_array(json, "labels")) append_label(json_get<const std::string&>(label));
  if (label_ends_.size() > num_tokens())
    throw LinPipeError("The layer '{}:name={}' has {} labels, but only {} tokens", type(), name(), label_ends_.size(), num_tokens());
}

Json LabeledTokensLayer::to_json() const {
  Json json = Layer::to_json();
  reference_to_json(json, "tokens_view", &tokens_view());
  if (!tagset_.empty()) json["tagset"] = tagset_;
  if (span_encoding_ != SpanEncoding::NONE) json["span_encoding"] = span_encoding_.name();

  if (label_ends_.size() > num_tokens())
    throw LinPipeError("The layer '{}:name={}' has {} labels, but only {} tokens", type(), name(), label_ends_.size(), num_tokens());
  if (!label_ends_.empty()) {
    Json& labels = json["labels"] = Json::array();
    size_t start = 0;
    for (size_t end : label_ends_) {
      labels.push_back(std::string_view(labels_).substr(start, end - start));
      start = end;
    }
  }
  return json;
}

std::string LabeledTokensLayer::to_html() const {
  return {};
}

bool LabeledTokensLayer::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return tokens_view_ && tokens_view_->matches(parse_selectors(selector.value));
  if (selector.key == "tagset") return selector.matches(tagset_);
  if (selector.key == "span_encoding") return selector.matches(span_encoding_.name());
  return Layer::matches_selector(selector);
}

size_t LabeledTokensLayer::label_index(ptrdiff_t index) const {
  auto size = static_cast<ptrdiff_t>(num_tokens());
  if (index < -size || index >= size)
    throw LinPipeError("The label index {} is out of range for {} tokens of layer '{}:name={}'", index, size, type(), name());
  return index < 0 ? index + size : index;
}

void LabeledTokensLayer::append_label(std::string_view label) {
  labels_.append(label);
  label_ends_.push_back(labels_.size());
}

std::span<const ViewProvider> LabeledTokensLayer::provided_views() {
  static const std::vector<ViewProvider> providers{
    {{{"type", std::string(LabeledTokensView::TYPE)}, {"ref", "*"}, {"tagset", "*"}, {"span_encoding", "*"}},
     [](const Layer& layer, std::span<const Selector> selectors) -> Ref<const View> {
       const auto& labeled_tokens = static_cast<const LabeledTokensLayer&>(layer);
       // A layer without the required tokens view (only an empty one from Layer::create) provides no view; otherwise,
       // the view is provided only if it matches all the selectors, including the "ref" ones (see LabeledTokensView::matches_selector).
       if (!labeled_tokens.tokens_view_) return nullptr;
       std::vector<Selector> canonical{{"type", std::string(LabeledTokensView::TYPE)}};
       if (!labeled_tokens.tagset().empty()) canonical.push_back({"tagset", labeled_tokens.tagset()});
       if (labeled_tokens.span_encoding() != SpanEncoding::NONE)
         canonical.push_back({"span_encoding", std::string(labeled_tokens.span_encoding().name())});
       auto view = make_ref<LabeledTokensLayerView>(labeled_tokens, std::move(canonical));
       if (!view->matches(selectors)) return nullptr;
       return view;
     }},
  };
  return providers;
}

} // namespace linpipe
