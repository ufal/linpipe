// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/labeled_token_spans_layer.h"
#include "utils/json_utils.h"
#include "views/labeled_token_spans_view.h"

namespace linpipe {

namespace {

class LabeledTokenSpansLayerView : public LabeledTokenSpansView {
 public:
  const TokenSpansView& token_spans_view() const override { return labeled_token_spans_layer().token_spans_view(); }
  std::string_view tagset() const override { return labeled_token_spans_layer().tagset(); }

  size_t num_spans() const override { return labeled_token_spans_layer().num_spans(); }
  std::string_view label(ptrdiff_t index) const override { return labeled_token_spans_layer().label(index); }

 protected:
  LabeledTokenSpansLayerView(const LabeledTokenSpansLayer& layer, std::vector<Selector> selectors)
      : LabeledTokenSpansView(layer, std::move(selectors)) {}

 private:
  const LabeledTokenSpansLayer& labeled_token_spans_layer() const { return static_cast<const LabeledTokenSpansLayer&>(layer()); }
};

} // namespace

const TokenSpansView& LabeledTokenSpansLayer::token_spans_view() const {
  if (!token_spans_view_) throw LinPipeError("The layer '{}:name={}' has no token spans view", type(), name());
  return *token_spans_view_;
}

std::vector<const Layer*> LabeledTokenSpansLayer::references() const {
  if (token_spans_view_) return token_spans_view_->references();
  return {};
}

size_t LabeledTokenSpansLayer::num_spans() const {
  return token_spans_view().num_spans();
}

std::string_view LabeledTokenSpansLayer::label(ptrdiff_t index) const {
  size_t i = label_index(index);
  if (i >= label_ends_.size()) return {};
  size_t start = i ? label_ends_[i - 1] : 0;
  return std::string_view(labels_).substr(start, label_ends_[i] - start);
}

void LabeledTokenSpansLayer::add_label(std::string_view label) {
  check_modifiable();
  if (label_ends_.size() >= num_spans())
    throw LinPipeError("Cannot add a label of span {} to layer '{}:name={}' with {} spans", label_ends_.size(), type(), name(), num_spans());
  append_label(label);
}

void LabeledTokenSpansLayer::clear() {
  check_modifiable();
  labels_.clear();
  label_ends_.clear();
}

void LabeledTokenSpansLayer::from_json(Json& json, const Document* document) {
  Layer::from_json(json, document);
  token_spans_view_ = reference_from_json<TokenSpansView>(json, "token_spans_view", document);
  if (!token_spans_view_) throw LinPipeError("The layer '{}:name={}' has no 'token_spans_view' reference", type(), name());
  if (json.contains("tagset")) tagset_ = json_extract<std::string>(json, "tagset");

  if (json.contains("labels"))
    for (const auto& label : json_get_array(json, "labels")) append_label(json_get<const std::string&>(label));
  if (label_ends_.size() > num_spans())
    throw LinPipeError("The layer '{}:name={}' has {} labels, but only {} spans", type(), name(), label_ends_.size(), num_spans());
}

Json LabeledTokenSpansLayer::to_json() const {
  Json json = Layer::to_json();
  reference_to_json(json, "token_spans_view", &token_spans_view());
  if (!tagset_.empty()) json["tagset"] = tagset_;

  if (label_ends_.size() > num_spans())
    throw LinPipeError("The layer '{}:name={}' has {} labels, but only {} spans", type(), name(), label_ends_.size(), num_spans());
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

std::string LabeledTokenSpansLayer::to_html() const {
  return {};
}

bool LabeledTokenSpansLayer::matches_selector(const Selector& selector) const {
  if (selector.key == "ref") return token_spans_view_ && token_spans_view_->matches(parse_selectors(selector.value));
  if (selector.key == "tagset") return selector.matches(tagset_);
  return Layer::matches_selector(selector);
}

size_t LabeledTokenSpansLayer::label_index(ptrdiff_t index) const {
  auto size = static_cast<ptrdiff_t>(num_spans());
  if (index < -size || index >= size)
    throw LinPipeError("The label index {} is out of range for {} spans of layer '{}:name={}'", index, size, type(), name());
  return index < 0 ? index + size : index;
}

void LabeledTokenSpansLayer::append_label(std::string_view label) {
  labels_.append(label);
  label_ends_.push_back(labels_.size());
}

std::span<const ViewProvider> LabeledTokenSpansLayer::provided_views() {
  static const std::vector<ViewProvider> providers{
    {{{"type", std::string(LabeledTokenSpansView::TYPE)}, {"ref", "*"}, {"tagset", "*"}},
     [](const Layer& layer, std::span<const Selector> selectors) -> Ref<const View> {
       const auto& labeled_token_spans = static_cast<const LabeledTokenSpansLayer&>(layer);
       // A layer without the required token spans view (only an empty one from Layer::create) provides no view; otherwise,
       // the view is provided only if it matches all the selectors, including the "ref" ones (see LabeledTokenSpansView::matches_selector).
       if (!labeled_token_spans.token_spans_view_) return nullptr;
       std::vector<Selector> canonical{{"type", std::string(LabeledTokenSpansView::TYPE)}};
       if (!labeled_token_spans.tagset().empty()) canonical.push_back({"tagset", labeled_token_spans.tagset()});
       auto view = make_ref<LabeledTokenSpansLayerView>(labeled_token_spans, std::move(canonical));
       if (!view->matches(selectors)) return nullptr;
       return view;
     }},
  };
  return providers;
}

} // namespace linpipe
