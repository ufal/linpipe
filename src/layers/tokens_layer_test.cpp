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
#include "views/tokens_view.h"

namespace linpipe {

namespace {

const PlainTextLayer* add_plain_text(Document& doc, std::string_view name, std::string_view text) {
  auto layer = std::make_unique<PlainTextLayer>(name);
  layer->text = text;
  return &doc.add_layer(std::move(layer));
}

// The tokens "hello" (given by the plain text), "World" (stored with a range), and "!" (stored without a range).
const TokensLayer* add_tokens(Document& doc, std::string_view name, const PlainTextLayer* plain_text) {
  auto layer = std::make_unique<TokensLayer>(name, plain_text);
  layer->add_token("hello", Range{0, 5});
  layer->add_token("World", Range{6, 11});
  layer->add_token("!");
  return &doc.add_layer(std::move(layer));
}

} // namespace

TEST_CASE("TokensLayer") {
  TokensLayer tokens;
  CHECK(tokens.type() == "tokens");
  CHECK(tokens.name == "tokens");
  CHECK(!tokens.plain_text());
  CHECK(tokens.references().empty());
  CHECK(tokens.num_tokens() == 0);

  auto layer = Layer::create("tokens", "words");
  CHECK(layer->name == "words");
  CHECK(dynamic_cast<TokensLayer*>(layer.get()));

  PlainTextLayer text;
  CHECK(TokensLayer("words", &text).references() == std::vector<const Layer*>{&text});
}

TEST_CASE("TokensLayer tokens") {
  Document doc;
  const auto* text = add_plain_text(doc, "text", "hello world");
  const auto* tokens = add_tokens(doc, "words", text);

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
  TokensLayer empty("empty", text);
  empty.add_token("", Range{0, 5});
  empty.add_token("hello", Range::NONE);
  CHECK(empty.token(0).empty());
  CHECK(!empty.token_range(1));
  CHECK(empty.to_json()["tokens"] == Json::array({"", "hello"}));

  TokensLayer invalid("invalid", text);
  CHECK_THROWS_WITH_AS(invalid.add_token("x", Range{3, 2}), doctest::Contains("is invalid"), LinPipeError);
  CHECK_THROWS_WITH_AS(invalid.add_token("x", Range{0, 12}), doctest::Contains("exceeds the plain text"), LinPipeError);
  CHECK(invalid.num_tokens() == 0);

  // Without a plain text, ranges are not checked against it and all tokens are stored.
  TokensLayer unreferenced;
  unreferenced.add_token("hello", Range{0, 100});
  CHECK(unreferenced.token(0) == "hello");
  CHECK(unreferenced.to_json()["tokens"] == Json::array({"hello"}));
  unreferenced.clear();
  CHECK(unreferenced.num_tokens() == 0);
}

TEST_CASE("TokensLayer JSON") {
  Document doc;
  const auto* text = add_plain_text(doc, "text", "hello world");
  const auto* tokens = add_tokens(doc, "words", text);

  Json json = tokens->to_json();
  CHECK(json == Json::parse(R"({"type": "tokens", "name": "words", "references": {"plain_text": "text"},
                                "tokens": [null, "World", "!"], "ranges": [[0, 5], [6, 11]]})"));

  Json copy = json;
  auto loaded = Layer::create_from_json(copy, &doc);
  const auto& loaded_tokens = dynamic_cast<const TokensLayer&>(*loaded);
  CHECK(loaded_tokens.plain_text() == text);
  CHECK(loaded_tokens.to_json() == json);

  copy = json;
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy), doctest::Contains("without a document"), LinPipeError);
  copy = json;
  copy["references"]["plain_text"] = "unknown";
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, &doc), doctest::Contains("No layer named 'unknown'"), LinPipeError);
  copy = json;
  copy["references"]["plain_text"] = "words";
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, &doc), doctest::Contains("is not a 'plain_text' layer"), LinPipeError);
  copy = json;
  copy["ranges"][0] = nullptr;
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, &doc), doctest::Contains("neither stored nor given"), LinPipeError);
  copy = json;
  copy["ranges"][1] = Json::array({6, 12});
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, &doc), doctest::Contains("exceeds the plain text"), LinPipeError);

  // When all tokens are given by the plain text, only ranges are stored.
  TokensLayer ranges_only("ranges_only", text);
  ranges_only.add_token("hello", Range{0, 5});
  ranges_only.add_token("world", Range{6, 11});
  json = ranges_only.to_json();
  CHECK_FALSE(json.contains("tokens"));
  CHECK(json["ranges"] == Json::parse("[[0, 5], [6, 11]]"));
  auto loaded_ranges_only = Layer::create_from_json(json, &doc);
  CHECK(dynamic_cast<const TokensLayer&>(*loaded_ranges_only).token(1) == "world");

  // Without ranges, no plain text is needed.
  TokensLayer tokens_only;
  tokens_only.add_token("hi");
  json = tokens_only.to_json();
  CHECK_FALSE(json.contains("references"));
  CHECK_FALSE(json.contains("ranges"));
  auto loaded_tokens_only = Layer::create_from_json(json);
  CHECK(dynamic_cast<const TokensLayer&>(*loaded_tokens_only).token(0) == "hi");
}

TEST_CASE("TokensLayer Layer::create_view") {
  Document doc;
  const auto* text = add_plain_text(doc, "text", "hello world");
  const auto* tokens = add_tokens(doc, "words", text);
  auto unreferenced_layer = std::make_unique<TokensLayer>("other_words");
  unreferenced_layer->add_token("hi");
  const auto* unreferenced = &doc.add_layer(std::move(unreferenced_layer));

  auto view = tokens->create_view<TokensView>({});
  CHECK(&view->layer() == tokens);
  CHECK(view->num_tokens() == 3);
  CHECK(view->token(0) == "hello");
  CHECK(view->token(-1) == "!");
  CHECK(view->token_range(1) == Range{6, 11});
  CHECK(!view->token_range(2));
  CHECK(fmt::to_string(view->selectors()) == "type=tokens:ref=text");
  CHECK(&tokens->create_view(view->selectors(), &doc)->layer() == tokens);

  // All "ref" selectors must match the name of the referenced layer.
  for (const auto* selectors : {"tokens:ref=text", "ref=text:ref=text"})
    CHECK(tokens->create_view(parse_selectors(selectors), nullptr, false));
  for (const auto* selectors : {"ref=plain_text", "ref=words", "ref=text:ref=other"})
    CHECK_FALSE(tokens->create_view(parse_selectors(selectors), nullptr, false));
  CHECK_THROWS_AS(tokens->create_view(parse_selectors("ref=other")), LinPipeError);

  CHECK(unreferenced->create_view(parse_selectors("tokens"), nullptr, false));
  CHECK_FALSE(unreferenced->create_view(parse_selectors("tokens:ref=text"), nullptr, false));

  // The document falls back to earlier layers when a view cannot be created.
  CHECK(&doc.create_view(parse_selectors("tokens"))->layer() == unreferenced);
  CHECK(fmt::to_string(doc.create_view(parse_selectors("layer_name=other_words:tokens"))->selectors()) == "type=tokens");
  CHECK(&doc.create_view(parse_selectors("tokens:ref=text"))->layer() == tokens);
}

} // namespace linpipe
