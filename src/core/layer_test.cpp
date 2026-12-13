// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "core/document.h"
#include "core/layer.h"
#include "layers/plain_text_layer.h"
#include "layers/tokens_layer.h"
#include "lib/doctest/doctest.h"
#include "lib/json/json.h"

namespace linpipe {

namespace {

class ReferencingLayer : public TypedLayer<ReferencingLayer> {
 public:
  static constexpr std::string_view TYPE = "referencing";

  static Ref<ReferencingLayer> load(Json json, const Document* document) {
    auto layer = make_ref<ReferencingLayer>();
    layer->from_json(json, document);
    return layer;
  }

  Json to_json() const override {
    Json json = Layer::to_json();
    reference_to_json(json, "plain_text", plain_text);
    return json;
  }
  std::string to_html() const override { return {}; }

  const PlainTextLayer* plain_text;

 protected:
  explicit ReferencingLayer(std::string_view name = {}, const PlainTextLayer* plain_text = nullptr)
      : TypedLayer(name), plain_text(plain_text) {}

  void from_json(Json& json, const Document* document) override {
    Layer::from_json(json, document);
    plain_text = reference_from_json<PlainTextLayer>(json, "plain_text", document);
  }
};

} // namespace

TEST_CASE("Layer references to layers") {
  auto doc = make_ref<Document>();
  const auto& text = doc->add_layer(make_ref<PlainTextLayer>("text"));
  doc->add_layer(make_ref<TokensLayer>("other"));

  Json json = make_ref<ReferencingLayer>("referencing", &text)->to_json();
  CHECK(json["references"] == Json::parse(R"({"plain_text": "text"})"));
  CHECK(ReferencingLayer::load(json, doc.get())->plain_text == &text);
  CHECK_FALSE(make_ref<ReferencingLayer>()->to_json().contains("references"));
  CHECK(!ReferencingLayer::load(make_ref<ReferencingLayer>()->to_json(), nullptr)->plain_text);

  CHECK_THROWS_WITH_AS(ReferencingLayer::load(json, nullptr), doctest::Contains("without a document"), LinPipeError);
  json["references"]["plain_text"] = "unknown";
  CHECK_THROWS_WITH_AS(ReferencingLayer::load(json, doc.get()), doctest::Contains("No layer named 'unknown'"), LinPipeError);
  json["references"]["plain_text"] = "other";
  CHECK_THROWS_WITH_AS(ReferencingLayer::load(json, doc.get()), doctest::Contains("is not a 'plain_text' layer"), LinPipeError);
}

} // namespace linpipe
