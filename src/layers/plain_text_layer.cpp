// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/plain_text_layer.h"
#include "utils/json_utils.h"
#include "views/plain_text_view.h"

namespace linpipe {

namespace {

class PlainTextLayerView : public PlainTextView {
 public:
  std::string_view text() const override { return static_cast<const PlainTextLayer&>(layer()).text(); }

 protected:
  PlainTextLayerView(const PlainTextLayer& layer, std::vector<Selector> selectors) : PlainTextView(layer, std::move(selectors)) {}
};

} // namespace

void PlainTextLayer::set_text(std::string_view text) {
  check_modifiable();
  text_ = text;
}

void PlainTextLayer::from_json(Json& json, const Document* document) {
  Layer::from_json(json, document);
  text_ = json_extract<std::string>(json, "text");
}

Json PlainTextLayer::to_json() const {
  Json json = Layer::to_json();
  json["text"] = text_;
  return json;
}

std::string PlainTextLayer::to_html() const {
  return {};
}

std::span<const ViewProvider> PlainTextLayer::provided_views() {
  static const std::vector<ViewProvider> providers{
    {{{"type", std::string(PlainTextView::TYPE)}},
     [](const Layer& layer, std::span<const Selector> /*selectors*/) -> Ref<const View> {
       return make_ref<PlainTextLayerView>(static_cast<const PlainTextLayer&>(layer),
                                           std::vector<Selector>{{"type", std::string(PlainTextView::TYPE)}});
     }},
  };
  return providers;
}

} // namespace linpipe
