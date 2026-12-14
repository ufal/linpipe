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

const PlainTextLayer* add_plain_text(Document& doc, std::string_view name, std::string_view text) {
  auto layer = make_ref<PlainTextLayer>(name);
  layer->set_text(text);
  return &doc.add_layer(std::move(layer));
}

// The tokens "hello" (given by the plain text), "World" (stored with a range), and "!" (stored without a range).
const TokensLayer* add_tokens(Document& doc, std::string_view name, const PlainTextLayer* plain_text) {
  auto layer = make_ref<TokensLayer>(name, plain_text->create_view<PlainTextView>({}));
  layer->add_token("hello", Range{0, 5});
  layer->add_token("World", Range{6, 11});
  layer->add_token("!");
  return &doc.add_layer(std::move(layer));
}

} // namespace

TEST_CASE("TokensLayer") {
  auto tokens = make_ref<TokensLayer>();
  CHECK(tokens->type() == "tokens");
  CHECK(tokens->name() == "tokens");
  CHECK(!tokens->plain_text_view());
  CHECK(tokens->references().empty());
  CHECK(tokens->num_tokens() == 0);

  auto layer = Layer::create("tokens", "words");
  CHECK(layer->name() == "words");
  CHECK(dynamic_cast<TokensLayer*>(layer.get()));

  auto text = make_ref<PlainTextLayer>();
  auto view = text->create_view<PlainTextView>({});
  const auto* view_ptr = view.get();
  auto referencing = make_ref<TokensLayer>("words", std::move(view));
  CHECK(referencing->plain_text_view() == view_ptr);
  CHECK(&referencing->plain_text_view()->layer() == text.get());
  CHECK(referencing->references() == std::vector<const Layer*>{text.get()});
}

TEST_CASE("TokensLayer tokens") {
  auto doc = make_ref<Document>();
  const auto* text = add_plain_text(*doc, "text", "hello world");
  const auto* tokens = add_tokens(*doc, "words", text);

  CHECK(tokens->num_tokens() == 3);
  CHECK(tokens->token(0) == "hello");
  CHECK(tokens->token(1) == "World");
  CHECK(tokens->token(-1) == "!");
  CHECK(tokens->token(-3) == "hello");
  CHECK(tokens->token_range(0) == Range{0, 5});
  CHECK(tokens->token_range(-2) == Range{6, 11});
  CHECK(!tokens->token_range(2));
  CHECK_THROWS_WITH_AS(tokens->token(3), doctest::Contains("out of range"), LinPipeError);
  CHECK_THROWS_WITH_AS(tokens->token_range(-4), doctest::Contains("out of range"), LinPipeError);

  // A token differing from the plain text is stored, even if empty.
  auto empty = make_ref<TokensLayer>("empty", text->create_view<PlainTextView>({}));
  empty->add_token("", Range{0, 5});
  empty->add_token("hello", Range::NONE);
  CHECK(empty->token(0).empty());
  CHECK(!empty->token_range(1));
  CHECK(empty->to_json()["tokens"] == Json::array({"", "hello"}));

  auto invalid = make_ref<TokensLayer>("invalid", text->create_view<PlainTextView>({}));
  CHECK_THROWS_WITH_AS(invalid->add_token("x", Range{3, 2}), doctest::Contains("is invalid"), LinPipeError);
  CHECK_THROWS_WITH_AS(invalid->add_token("x", Range{0, 12}), doctest::Contains("exceeds the plain text"), LinPipeError);
  CHECK(invalid->num_tokens() == 0);

  // Without a plain text, ranges are not checked against it and all tokens are stored.
  auto unreferenced = make_ref<TokensLayer>();
  unreferenced->add_token("hello", Range{0, 100});
  CHECK(unreferenced->token(0) == "hello");
  CHECK(unreferenced->to_json()["tokens"] == Json::array({"hello"}));
  unreferenced->clear();
  CHECK(unreferenced->num_tokens() == 0);
}

TEST_CASE("TokensLayer JSON") {
  auto doc = make_ref<Document>();
  const auto* text = add_plain_text(*doc, "text", "hello world");
  const auto* tokens = add_tokens(*doc, "words", text);

  Json json = tokens->to_json();
  CHECK(json["timestamp"] == tokens->timestamp());
  json.erase("timestamp");
  CHECK(json == Json::parse(R"({"type": "tokens", "name": "words", "references": {"plain_text_view": "layer_name=text:type=plain_text"},
                                "tokens": [null, "World", "!"], "ranges": [[0, 5], [6, 11]]})"));

  Json copy = json;
  auto loaded = Layer::create_from_json(copy, doc.get());
  const auto& loaded_tokens = dynamic_cast<const TokensLayer&>(*loaded);
  CHECK(&loaded_tokens.plain_text_view()->layer() == text);
  CHECK(loaded_tokens.to_json() == json);

  copy = json;
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy), doctest::Contains("without a document"), LinPipeError);
  copy = json;
  copy["references"]["plain_text_view"] = "text";
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("does not start with a 'layer_name'"), LinPipeError);
  copy = json;
  copy["references"]["plain_text_view"] = "layer_name=unknown:type=plain_text";
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("No layer named 'unknown'"), LinPipeError);
  copy = json;
  copy["references"]["plain_text_view"] = "layer_name=words:type=plain_text";
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("No view of layer 'words"), LinPipeError);
  copy = json;
  copy["references"]["plain_text_view"] = "layer_name=words";
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("is not a 'plain_text' view"), LinPipeError);
  copy = json;
  copy["ranges"][0] = nullptr;
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("neither stored nor given"), LinPipeError);
  copy = json;
  copy["ranges"][1] = Json::array({6, 12});
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("exceeds the plain text"), LinPipeError);

  // When all tokens are given by the plain text, only ranges are stored.
  auto ranges_only = make_ref<TokensLayer>("ranges_only", text->create_view<PlainTextView>({}));
  ranges_only->add_token("hello", Range{0, 5});
  ranges_only->add_token("world", Range{6, 11});
  json = ranges_only->to_json();
  CHECK_FALSE(json.contains("tokens"));
  CHECK(json["ranges"] == Json::parse("[[0, 5], [6, 11]]"));
  auto loaded_ranges_only = Layer::create_from_json(json, doc.get());
  CHECK(dynamic_cast<const TokensLayer&>(*loaded_ranges_only).token(1) == "world");

  // Without ranges, no plain text is needed.
  auto tokens_only = make_ref<TokensLayer>();
  tokens_only->add_token("hi");
  json = tokens_only->to_json();
  CHECK_FALSE(json.contains("references"));
  CHECK_FALSE(json.contains("ranges"));
  auto loaded_tokens_only = Layer::create_from_json(json);
  CHECK(dynamic_cast<const TokensLayer&>(*loaded_tokens_only).token(0) == "hi");
}

TEST_CASE("TokensLayer Layer::create_view") {
  auto doc = make_ref<Document>();
  const auto* text = add_plain_text(*doc, "text", "hello world");
  const auto* tokens = add_tokens(*doc, "words", text);
  auto unreferenced_layer = make_ref<TokensLayer>("other_words");
  unreferenced_layer->add_token("hi");
  const auto* unreferenced = &doc->add_layer(std::move(unreferenced_layer));

  auto view = tokens->create_view<TokensView>({});
  CHECK(&view->layer() == tokens);
  CHECK(view->num_tokens() == 3);
  CHECK(view->token(0) == "hello");
  CHECK(view->token(-1) == "!");
  CHECK(view->token_range(1) == Range{6, 11});
  CHECK(!view->token_range(2));
  CHECK(view->plain_text_view() == tokens->plain_text_view());
  CHECK(!unreferenced->create_view<TokensView>({})->plain_text_view());
  CHECK(fmt::to_string(view->selectors()) == "type=tokens");
  CHECK(&tokens->create_view(view->selectors())->layer() == tokens);

  // The referenced plain text view must match the selectors of all "ref" selectors.
  for (const auto* selectors : {"tokens:ref=layer_name=text", "ref=layer_name=text::plain_text", "ref=plain_text:ref=layer_type=plain_text"})
    CHECK(tokens->create_view(parse_selectors(selectors), false));
  for (const auto* selectors : {"ref=text", "ref=layer_name=words", "ref=layer_name=text::tokens", "ref=layer_name=text:ref=layer_name=other"})
    CHECK_FALSE(tokens->create_view(parse_selectors(selectors), false));
  CHECK_THROWS_AS(tokens->create_view(parse_selectors("ref=layer_name=other")), LinPipeError);

  CHECK(unreferenced->create_view(parse_selectors("tokens"), false));
  CHECK_FALSE(unreferenced->create_view(parse_selectors("tokens:ref=layer_name=text"), false));

  // The views match the "ref" selectors they can be created with.
  CHECK(view->matches(parse_selectors("tokens:ref=layer_name=text:layer_name=words")));
  CHECK_FALSE(view->matches(parse_selectors("tokens:ref=layer_name=other")));
  CHECK_FALSE(view->matches(parse_selectors("plain_text:ref=layer_name=text")));
  CHECK(unreferenced->create_view({})->matches(parse_selectors("tokens")));
  CHECK_FALSE(unreferenced->create_view({})->matches(parse_selectors("tokens:ref=layer_name=text")));

  // The layers match the "ref" selectors like their views.
  CHECK(tokens->matches(parse_selectors("tokens:ref=layer_name=text:name=words")));
  CHECK_FALSE(tokens->matches(parse_selectors("tokens:ref=layer_name=other")));
  CHECK_FALSE(unreferenced->matches(parse_selectors("tokens:ref=layer_name=text")));
  CHECK(doc->get_layer(parse_selectors("tokens:ref=layer_name=text")) == tokens);
  CHECK(view->matches(parse_selectors("layer_ref=layer_name=text")));

  // The document falls back to earlier layers when a view cannot be created.
  CHECK(&doc->create_view(parse_selectors("tokens"))->layer() == unreferenced);
  CHECK(fmt::to_string(doc->create_view(parse_selectors("layer_name=other_words:tokens"))->selectors()) == "type=tokens");
  CHECK(&doc->create_view(parse_selectors("tokens:ref=layer_name=text"))->layer() == tokens);
}

TEST_CASE("TokensLayer View::to_layers") {
  auto doc = make_ref<Document>();
  const auto* text = add_plain_text(*doc, "text", "hello world");
  const auto* tokens = add_tokens(*doc, "words", text);

  auto layers = tokens->create_view({})->to_layers();
  REQUIRE(layers.size() == 1);
  const auto& copy = layers.back();
  CHECK(dynamic_cast<TokensLayer*>(copy.get()));
  CHECK(copy->references() == std::vector<const Layer*>{text});
  CHECK(copy->timestamp() >= tokens->timestamp());
  copy->set_timestamp(tokens->timestamp());
  CHECK(copy->to_json() == tokens->to_json());

  auto unreferenced = make_ref<TokensLayer>("other_words");
  unreferenced->add_token("hi");
  auto unreferenced_copy = unreferenced->create_view({})->to_layers().back();
  unreferenced_copy->set_timestamp(unreferenced->timestamp());
  CHECK(unreferenced_copy->to_json() == unreferenced->to_json());
}

} // namespace linpipe
