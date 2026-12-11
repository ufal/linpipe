// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "core/document.h"
#include "layers/plain_text_layer.h"
#include "layers/tokens_layer.h"
#include "lib/doctest/doctest.h"
#include "lib/json/json.h"
#include "views/plain_text_view.h"

namespace linpipe {

namespace {

class OtherLayer : public TypedLayer<OtherLayer> {
 public:
  static constexpr std::string_view TYPE = "other";

  explicit OtherLayer(std::string_view name = {}) : TypedLayer(name) {}

  std::string to_html() const override { return {}; }
};

} // namespace

TEST_CASE("Document::add_layer") {
  Document doc;

  const PlainTextLayer& text = doc.add_layer(std::make_unique<PlainTextLayer>());
  CHECK(text.name == "plain_text");
  CHECK(doc.add_layer(std::make_unique<PlainTextLayer>()).name == "plain_text_2");
  CHECK(doc.add_layer(Layer::create("plain_text")).name == "plain_text_3");
  CHECK(doc.add_layer(std::make_unique<OtherLayer>()).name == "other");
  CHECK(doc.add_layer(std::make_unique<OtherLayer>("plain_text")).name == "plain_text_4");
  CHECK(doc.layers().size() == 5);
  CHECK(doc.layers().front().get() == &text);

  // Only layers already in the document can be referenced.
  CHECK(&doc.add_layer(std::make_unique<TokensLayer>("", text.create_view<PlainTextView>({}))).plain_text_view()->layer() == &text);
  PlainTextLayer standalone;
  CHECK_THROWS_WITH_AS(doc.add_layer(std::make_unique<TokensLayer>("", standalone.create_view<PlainTextView>({}))),
                       doctest::Contains("not in the document"), LinPipeError);
  CHECK(doc.layers().size() == 6);
}

TEST_CASE("Document::add_layers") {
  Document doc;
  CHECK_THROWS_WITH_AS(doc.add_layers({}), doctest::Contains("Cannot add an empty list of layers"), LinPipeError);

  // The layers are not re-allocated, so a layer can reference the earlier ones.
  std::vector<std::unique_ptr<Layer>> layers;
  const auto* text = layers.emplace_back(std::make_unique<PlainTextLayer>()).get();
  const auto* tokens = layers.emplace_back(std::make_unique<TokensLayer>("", text->create_view<PlainTextView>({}))).get();
  CHECK(&doc.add_layers(std::move(layers)) == tokens);
  REQUIRE(doc.layers().size() == 2);
  CHECK(doc.layers()[0].get() == text);
  CHECK(doc.layers()[1].get() == tokens);
  CHECK(tokens->references() == std::vector<const Layer*>{text});

  // If a layer cannot be added, the earlier ones stay in the document.
  PlainTextLayer standalone;
  layers.clear();
  layers.push_back(std::make_unique<PlainTextLayer>());
  layers.push_back(std::make_unique<TokensLayer>("", standalone.create_view<PlainTextView>({})));
  CHECK_THROWS_WITH_AS(doc.add_layers(std::move(layers)), doctest::Contains("referencing a layer not in the document"), LinPipeError);
  CHECK(doc.layers().size() == 3);
}

TEST_CASE("Document::get_layer") {
  Document doc;
  CHECK_THROWS_WITH_AS(doc.get_layer(), doctest::Contains("No layer"), LinPipeError);
  CHECK(!doc.get_layer({}, false));

  const auto& text = doc.add_layer(std::make_unique<PlainTextLayer>("text"));
  const auto& other = doc.add_layer(std::make_unique<OtherLayer>());
  const auto& const_doc = doc;

  // The latest matching layer is returned; the default selector is the type.
  CHECK(doc.get_layer() == &other);
  CHECK(const_doc.get_layer() == &other);
  CHECK(doc.get_layer(parse_selectors("plain_text")) == &text);
  CHECK(doc.get_layer(parse_selectors("name=text")) == &text);
  CHECK_THROWS_WITH_AS(doc.get_layer(parse_selectors("text")), doctest::Contains("No layer"), LinPipeError);
  CHECK(!doc.get_layer(parse_selectors("text"), false));

  // The type is only checked, not used to filter the layers.
  CHECK(doc.get_layer<PlainTextLayer>(parse_selectors("plain_text")) == &text);
  CHECK(const_doc.get_layer<OtherLayer>() == &other);
  CHECK_THROWS_WITH_AS(doc.get_layer<PlainTextLayer>(), doctest::Contains("is not a 'plain_text' layer"), LinPipeError);
  CHECK(!doc.get_layer<PlainTextLayer>({}, false));
}

TEST_CASE("Document::del_layer") {
  Document doc;
  const auto& text = doc.add_layer(std::make_unique<PlainTextLayer>());
  doc.add_layer(std::make_unique<PlainTextLayer>());

  CHECK_THROWS_WITH_AS(doc.del_layer(parse_selectors("other")), doctest::Contains("No layer"), LinPipeError);
  CHECK_THROWS_WITH_AS(doc.del_layer(parse_selectors("plain_text")), doctest::Contains("Multiple layers"), LinPipeError);

  doc.add_layer(std::make_unique<TokensLayer>("", text.create_view<PlainTextView>({})));
  CHECK_THROWS_WITH_AS(doc.del_layer(parse_selectors("name=plain_text")), doctest::Contains("referenced by the layer 'tokens:name=tokens'"),
                       LinPipeError);
  doc.del_layer(parse_selectors("tokens"));

  auto deleted = doc.del_layer(parse_selectors("name=plain_text"));
  CHECK(deleted.get() == &text);
  CHECK(doc.layers().size() == 1);
  CHECK(doc.layers().front()->name == "plain_text_2");
}

TEST_CASE("Document::create_view") {
  Document doc;
  CHECK_THROWS_WITH_AS(doc.create_view({}), doctest::Contains("No layer"), LinPipeError);
  CHECK(!doc.create_view({}, false));

  for (const auto* text : {"first", "second"}) {
    auto layer = std::make_unique<PlainTextLayer>();
    layer->text = text;
    doc.add_layer(std::move(layer));
  }
  doc.add_layer(std::make_unique<OtherLayer>());

  // The latest layer providing a matching view is used; layer selectors start with "layer_".
  CHECK(doc.create_view<PlainTextView>({})->text() == "second");
  CHECK(doc.create_view<PlainTextView>(parse_selectors("plain_text"))->text() == "second");
  CHECK(doc.create_view<PlainTextView>(parse_selectors("plain_text:layer_name=plain_text"))->text() == "first");
  CHECK(doc.create_view(parse_selectors("layer_type=plain_text"))->type() == "plain_text");

  CHECK_THROWS_WITH_AS(doc.create_view(parse_selectors("layer_type=other")), doctest::Contains("No layer"), LinPipeError);
  CHECK_THROWS_WITH_AS(doc.create_view(parse_selectors("plain_text:layer_name=unknown")), doctest::Contains("No layer"), LinPipeError);
  CHECK(!doc.create_view(parse_selectors("unknown"), false));
}

TEST_CASE("Document metadata") {
  Document doc;
  CHECK(doc.metadata() == Json::object());
  CHECK(!doc.has_metadata_key("source"));
  CHECK_THROWS_WITH_AS(doc.get_metadata_key("source"), doctest::Contains("source"), LinPipeError);

  doc.set_metadata_key("source", "file.txt");
  CHECK(doc.has_metadata_key("source"));
  CHECK(doc.get_metadata_key("source") == "file.txt");

  // The returned references allow modifying the values in place.
  doc.set_metadata_key("authors", Json::array()).push_back("Alice");
  doc.get_metadata_key("authors").push_back("Bob");
  CHECK(std::as_const(doc).get_metadata_key("authors") == Json{"Alice", "Bob"});
  doc.set_metadata_key("source", 42);
  CHECK(doc.metadata() == Json{{"source", 42}, {"authors", {"Alice", "Bob"}}});

  CHECK(doc.del_metadata_key("source"));
  CHECK(!doc.del_metadata_key("source"));
  CHECK(!doc.has_metadata_key("source"));

  // The metadata can be replaced as a whole, but must stay an object.
  doc.metadata() = Json{{"title", "Document"}};
  CHECK(doc.get_metadata_key("title") == "Document");
  doc.metadata() = Json::array();
  CHECK_THROWS_WITH_AS(doc.set_metadata_key("title", "Document"), doctest::Contains("object"), LinPipeError);
}

} // namespace linpipe
