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
#include "views/tokens_view.h"

namespace linpipe {

namespace {

class OtherLayer : public TypedLayer<OtherLayer> {
 public:
  static constexpr std::string_view TYPE = "other";

  std::string to_html() const override { return {}; }

 protected:
  explicit OtherLayer(std::string_view name = {}) : TypedLayer(name) {}
};

} // namespace

TEST_CASE("Document::add_layer") {
  auto doc = make_ref<Document>();

  const PlainTextLayer& text = doc->add_layer(make_ref<PlainTextLayer>());
  CHECK(text.name() == "plain_text");
  CHECK(doc->add_layer(make_ref<PlainTextLayer>()).name() == "plain_text_2");
  CHECK(doc->add_layer(Layer::create("plain_text")).name() == "plain_text_3");
  CHECK(doc->add_layer(make_ref<OtherLayer>()).name() == "other");
  CHECK(doc->add_layer(make_ref<OtherLayer>("plain_text")).name() == "plain_text_4");
  CHECK(doc->layers().size() == 5);
  CHECK(doc->layers().front().get() == &text);

  // Only layers already in the document can be referenced.
  CHECK(&doc->add_layer(make_ref<TokensLayer>("", text.create_view<PlainTextView>({}))).plain_text_view()->layer() == &text);
  auto standalone = make_ref<PlainTextLayer>();
  CHECK_THROWS_WITH_AS(doc->add_layer(make_ref<TokensLayer>("", standalone->create_view<PlainTextView>({}))),
                       doctest::Contains("not in the document"), LinPipeError);
  CHECK(doc->layers().size() == 6);

  // A layer can be in at most one document.
  CHECK(!standalone->document());
  doc->add_layer(standalone);
  CHECK(standalone->document() == doc.get());
  CHECK_THROWS_WITH_AS(doc->add_layer(standalone), doctest::Contains("already in this document"), LinPipeError);
  CHECK_THROWS_WITH_AS(make_ref<Document>()->add_layer(standalone), doctest::Contains("already in another document"), LinPipeError);
  CHECK(doc->layers().size() == 7);
}

TEST_CASE("Document::get_layer") {
  auto doc = make_ref<Document>();
  CHECK_THROWS_WITH_AS(doc->get_layer(), doctest::Contains("No layer"), LinPipeError);
  CHECK(!doc->get_layer({}, false));

  const auto& text = doc->add_layer(make_ref<PlainTextLayer>("text"));
  const auto& other = doc->add_layer(make_ref<OtherLayer>());
  const auto& const_doc = *doc;

  // The latest matching layer is returned; the default selector is the type.
  CHECK(doc->get_layer() == &other);
  CHECK(const_doc.get_layer() == &other);
  CHECK(doc->get_layer(parse_selectors("plain_text")) == &text);
  CHECK(doc->get_layer(parse_selectors("name=text")) == &text);
  CHECK_THROWS_WITH_AS(doc->get_layer(parse_selectors("text")), doctest::Contains("No layer"), LinPipeError);
  CHECK(!doc->get_layer(parse_selectors("text"), false));

  // The type is only checked, not used to filter the layers.
  CHECK(doc->get_layer<PlainTextLayer>(parse_selectors("plain_text")) == &text);
  CHECK(const_doc.get_layer<OtherLayer>() == &other);
  CHECK_THROWS_WITH_AS(doc->get_layer<PlainTextLayer>(), doctest::Contains("is not a 'plain_text' layer"), LinPipeError);
  CHECK(!doc->get_layer<PlainTextLayer>({}, false));
}

TEST_CASE("Document::del_layer") {
  auto doc = make_ref<Document>();
  const auto& text = doc->add_layer(make_ref<PlainTextLayer>());
  doc->add_layer(make_ref<PlainTextLayer>());

  CHECK_THROWS_WITH_AS(doc->del_layer(parse_selectors("other")), doctest::Contains("No layer"), LinPipeError);
  CHECK_THROWS_WITH_AS(doc->del_layer(parse_selectors("plain_text")), doctest::Contains("Multiple layers"), LinPipeError);

  doc->add_layer(make_ref<TokensLayer>("", text.create_view<PlainTextView>({})));
  CHECK_THROWS_WITH_AS(doc->del_layer(parse_selectors("name=plain_text")), doctest::Contains("referenced by the layer 'tokens:name=tokens'"),
                       LinPipeError);
  doc->del_layer(parse_selectors("tokens"));

  auto deleted = doc->del_layer(parse_selectors("name=plain_text"));
  CHECK(deleted.get() == &text);
  CHECK(!deleted->document());
  CHECK(doc->layers().size() == 1);
  CHECK(doc->layers().front()->name() == "plain_text_2");
}

TEST_CASE("Layers in a document cannot be modified") {
  auto doc = make_ref<Document>();
  auto text = make_ref<PlainTextLayer>("text");
  text->set_text("Hello world");
  auto tokens = make_ref<TokensLayer>("words", text->create_view<PlainTextView>({}));
  doc->add_layer(text);
  doc->add_layer(tokens);

  CHECK_THROWS_WITH_AS(text->set_text("Changed"), doctest::Contains("Cannot modify the layer 'plain_text:name=text'"), LinPipeError);
  CHECK_THROWS_AS(text->set_name("other"), LinPipeError);
  CHECK_THROWS_AS(text->set_model("model"), LinPipeError);
  CHECK_THROWS_AS(tokens->add_token("Hello"), LinPipeError);
  CHECK_THROWS_AS(tokens->clear(), LinPipeError);
  CHECK(text->text() == "Hello world");

  // A deleted layer can be modified again.
  doc->del_layer(std::vector<Selector>{{"name", "words"}});
  tokens->add_token("Hello");
  CHECK(tokens->num_tokens() == 1);
}

TEST_CASE("Document lifetime") {
  auto doc = make_ref<Document>();
  auto text = make_ref<PlainTextLayer>();
  doc->add_layer(text);
  doc->add_layer(make_ref<PlainTextLayer>());
  CHECK(Layer::live_objects() == 2);

  // The document keeps its layers alive, and when it is destroyed, the layers held elsewhere are detached from it.
  doc.reset();
  CHECK(Layer::live_objects() == 1);
  CHECK(!text->document());

  auto other = make_ref<Document>();
  other->add_layer(text);
  CHECK(text->document() == other.get());
}

TEST_CASE("Views keep their layers alive") {
  auto doc = make_ref<Document>();
  const auto& text = doc->add_layer(make_ref<PlainTextLayer>());
  const auto& tokens = doc->add_layer(make_ref<TokensLayer>("", text.create_view<PlainTextView>({})));
  auto view = tokens.create_view<TokensView>({});
  CHECK(view->plain_text_view() == tokens.plain_text_view());
  CHECK(View::live_objects() == 2);

  // The view keeps the tokens layer alive, which keeps the plain text layer alive through its view.
  doc.reset();
  CHECK(Layer::live_objects() == 2);
  CHECK(view->plain_text_view()->layer().type() == "plain_text");

  view.reset();
  CHECK(Layer::live_objects() == 0);
  CHECK(View::live_objects() == 0);
}

TEST_CASE("Document::create_view") {
  auto doc = make_ref<Document>();
  CHECK_THROWS_WITH_AS(doc->create_view({}), doctest::Contains("No layer"), LinPipeError);
  CHECK(!doc->create_view({}, false));

  for (const auto* text : {"first", "second"}) {
    auto layer = make_ref<PlainTextLayer>();
    layer->set_text(text);
    doc->add_layer(std::move(layer));
  }
  doc->add_layer(make_ref<OtherLayer>());

  // The latest layer providing a matching view is used; layer selectors start with "layer_".
  CHECK(doc->create_view<PlainTextView>({})->text() == "second");
  CHECK(doc->create_view<PlainTextView>(parse_selectors("plain_text"))->text() == "second");
  CHECK(doc->create_view<PlainTextView>(parse_selectors("plain_text:layer_name=plain_text"))->text() == "first");
  CHECK(doc->create_view(parse_selectors("layer_type=plain_text"))->type() == "plain_text");

  CHECK_THROWS_WITH_AS(doc->create_view(parse_selectors("layer_type=other")), doctest::Contains("No layer"), LinPipeError);
  CHECK_THROWS_WITH_AS(doc->create_view(parse_selectors("plain_text:layer_name=unknown")), doctest::Contains("No layer"), LinPipeError);
  CHECK(!doc->create_view(parse_selectors("unknown"), false));
}

TEST_CASE("Document metadata") {
  auto doc = make_ref<Document>();
  CHECK(doc->metadata() == Json::object());
  CHECK(!doc->has_metadata_key("source"));
  CHECK_THROWS_WITH_AS(doc->get_metadata_key("source"), doctest::Contains("source"), LinPipeError);

  doc->set_metadata_key("source", "file.txt");
  CHECK(doc->has_metadata_key("source"));
  CHECK(doc->get_metadata_key("source") == "file.txt");

  // The returned references allow modifying the values in place.
  doc->set_metadata_key("authors", Json::array()).push_back("Alice");
  doc->get_metadata_key("authors").push_back("Bob");
  CHECK(std::as_const(*doc).get_metadata_key("authors") == Json{"Alice", "Bob"});
  doc->set_metadata_key("source", 42);
  CHECK(doc->metadata() == Json{{"source", 42}, {"authors", {"Alice", "Bob"}}});

  CHECK(doc->del_metadata_key("source"));
  CHECK(!doc->del_metadata_key("source"));
  CHECK(!doc->has_metadata_key("source"));

  // The metadata can be replaced as a whole, but must stay an object.
  doc->metadata() = Json{{"title", "Document"}};
  CHECK(doc->get_metadata_key("title") == "Document");
  doc->metadata() = Json::array();
  CHECK_THROWS_WITH_AS(doc->set_metadata_key("title", "Document"), doctest::Contains("object"), LinPipeError);
}

} // namespace linpipe
