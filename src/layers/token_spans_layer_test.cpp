// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "core/document.h"
#include "layers/token_spans_layer.h"
#include "layers/tokens_layer.h"
#include "lib/doctest/doctest.h"
#include "lib/json/json.h"
#include "views/token_spans_view.h"
#include "views/tokens_view.h"

namespace linpipe {

namespace {

const TokensLayer* add_tokens(Document& doc, std::string_view name, std::initializer_list<std::string_view> tokens) {
  auto layer = make_ref<TokensLayer>(name);
  for (auto token : tokens) layer->add_token(token);
  return &doc.add_layer(std::move(layer));
}

// The spans "John Smith", "John", "sleeps", and an empty span before "sleeps".
const TokenSpansLayer* add_token_spans(Document& doc, std::string_view name, const TokensLayer* tokens) {
  auto layer = make_ref<TokenSpansLayer>(name, tokens->create_view<TokensView>({}));
  layer->add_span({0, 2});
  layer->add_span({0, 1});
  layer->add_span({2, 3});
  layer->add_span({2, 2});
  return &doc.add_layer(std::move(layer));
}

} // namespace

TEST_CASE("TokenSpansLayer") {
  auto empty = make_ref<TokenSpansLayer>();
  CHECK(empty->type() == "token_spans");
  CHECK(empty->name() == "token_spans");
  CHECK_THROWS_WITH_AS(empty->tokens_view(), doctest::Contains("has no tokens view"), LinPipeError);
  CHECK(empty->references().empty());
  CHECK(empty->num_spans() == 0);
  CHECK_THROWS_AS(empty->add_span({0, 0}), LinPipeError);
  CHECK_FALSE(empty->create_view({}, false));

  auto layer = Layer::create("token_spans", "entities");
  CHECK(layer->name() == "entities");
  CHECK(dynamic_cast<TokenSpansLayer*>(layer.get()));

  auto doc = make_ref<Document>();
  const auto* tokens = add_tokens(*doc, "words", {"John", "Smith", "sleeps", "."});
  const auto* spans = add_token_spans(*doc, "entities", tokens);
  CHECK(&spans->tokens_view().layer() == tokens);
  CHECK(spans->references() == std::vector<const Layer*>{tokens});

  CHECK(spans->num_spans() == 4);
  CHECK(spans->span(0) == Range{0, 2});
  CHECK(spans->span(2) == Range{2, 3});
  CHECK(spans->span(-1) == Range{2, 2});
  CHECK_THROWS_WITH_AS(spans->span(4), doctest::Contains("out of range"), LinPipeError);
  CHECK_THROWS_WITH_AS(spans->span(-5), doctest::Contains("out of range"), LinPipeError);

  auto sorted = make_ref<TokenSpansLayer>("sorted", tokens->create_view<TokensView>({}));
  sorted->add_span({1, 3});
  CHECK_THROWS_WITH_AS(sorted->add_span({0, 4}), doctest::Contains("is not sorted after the span [1, 3)"), LinPipeError);
  CHECK_THROWS_WITH_AS(sorted->add_span({1, 4}), doctest::Contains("is not sorted after the span [1, 3)"), LinPipeError);
  sorted->add_span({1, 3});
  sorted->add_span({1, 1});
  CHECK_THROWS_WITH_AS(sorted->add_span({3, 2}), doctest::Contains("is invalid"), LinPipeError);
  CHECK_THROWS_WITH_AS(sorted->add_span({3, 5}), doctest::Contains("exceeds the 4 tokens"), LinPipeError);
  sorted->add_span({4, 4});
  CHECK(sorted->num_spans() == 4);
  sorted->clear();
  CHECK(sorted->num_spans() == 0);
  sorted->add_span({0, 1});
  CHECK(sorted->span(0) == Range{0, 1});
}

TEST_CASE("TokenSpansLayer JSON") {
  auto doc = make_ref<Document>();
  const auto* tokens = add_tokens(*doc, "words", {"John", "Smith", "sleeps", "."});
  const auto* spans = add_token_spans(*doc, "entities", tokens);

  Json json = spans->to_json();
  CHECK(json["timestamp"] == spans->timestamp());
  json.erase("timestamp");
  CHECK(json == Json::parse(R"({"type": "token_spans", "name": "entities", "references": {"tokens_view": "layer_name=words:type=tokens"},
                                "spans": [[0, 2], [0, 1], [2, 3], [2, 2]]})"));

  Json copy = json;
  auto loaded = Layer::create_from_json(copy, doc.get());
  const auto& loaded_spans = dynamic_cast<const TokenSpansLayer&>(*loaded);
  CHECK(&loaded_spans.tokens_view().layer() == tokens);
  CHECK(loaded_spans.to_json() == json);

  copy = json;
  copy.erase("references");
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("has no 'tokens_view' reference"), LinPipeError);
  copy = json;
  copy["spans"] = Json::parse("[[0, 1], [0, 2]]");
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("is not sorted"), LinPipeError);
  copy = json;
  copy["spans"] = Json::parse("[[2, 1]]");
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("is invalid"), LinPipeError);
  copy = json;
  copy["spans"] = Json::parse("[[0, 5]]");
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("exceeds the 4 tokens"), LinPipeError);

  // Spans exceeding the tokens (possible only by modifying the referenced layer) are not serialized.
  auto shrinking = make_ref<TokensLayer>("shrinking");
  shrinking->add_token("hi");
  auto exceeding = make_ref<TokenSpansLayer>("exceeding", shrinking->create_view<TokensView>({}));
  exceeding->add_span({0, 1});
  shrinking->clear();
  CHECK_THROWS_WITH_AS(exceeding->to_json(), doctest::Contains("exceeds the 0 tokens"), LinPipeError);

  // Without spans, only the reference is stored.
  auto no_spans = make_ref<TokenSpansLayer>("no_spans", tokens->create_view<TokensView>({}));
  no_spans->set_timestamp("");
  CHECK(no_spans->to_json() == Json::parse(R"({"type": "token_spans", "name": "no_spans",
                                               "references": {"tokens_view": "layer_name=words:type=tokens"}})"));
}

TEST_CASE("TokenSpansLayer Layer::create_view") {
  auto doc = make_ref<Document>();
  const auto* words = add_tokens(*doc, "words", {"John", "Smith", "sleeps", "."});
  const auto* spans = add_token_spans(*doc, "entities", words);
  const auto* subwords = add_tokens(*doc, "subwords", {"Jo", "hn"});
  const auto* other = &doc->add_layer(make_ref<TokenSpansLayer>("other", subwords->create_view<TokensView>({})));

  auto view = spans->create_view<TokenSpansView>({});
  CHECK(&view->layer() == spans);
  CHECK(&view->tokens_view().layer() == words);
  CHECK(view->num_spans() == 4);
  CHECK(view->span(0) == Range{0, 2});
  CHECK(view->span(-1) == Range{2, 2});
  CHECK(fmt::to_string(view->selectors()) == "type=token_spans");
  CHECK(&spans->create_view(view->selectors())->layer() == spans);

  CHECK(spans->create_view(parse_selectors("token_spans:ref=layer_name=words"), false));
  CHECK_FALSE(spans->create_view(parse_selectors("token_spans:ref=layer_name=subwords"), false));
  CHECK(view->matches(parse_selectors("token_spans:ref=layer_name=words::tokens:layer_name=entities")));
  CHECK_FALSE(view->matches(parse_selectors("tokens")));

  // The layers match the "ref" selectors like their views.
  CHECK(spans->matches(parse_selectors("token_spans:ref=layer_name=words")));
  CHECK_FALSE(spans->matches(parse_selectors("ref=layer_name=subwords")));
  CHECK_FALSE(make_ref<TokenSpansLayer>()->matches(parse_selectors("ref=tokens")));
  CHECK(doc->get_layer(parse_selectors("token_spans:ref=layer_name=words")) == spans);

  CHECK(&doc->create_view(parse_selectors("token_spans"))->layer() == other);
  CHECK(&doc->create_view(parse_selectors("token_spans:ref=layer_name=words"))->layer() == spans);
}

TEST_CASE("TokenSpansLayer View::to_layers") {
  auto doc = make_ref<Document>();
  const auto* words = add_tokens(*doc, "words", {"John", "Smith", "sleeps", "."});
  const auto* spans = add_token_spans(*doc, "entities", words);

  auto layers = spans->create_view({})->to_layers();
  REQUIRE(layers.size() == 1);
  const auto& copy = layers.back();
  CHECK(dynamic_cast<TokenSpansLayer*>(copy.get()));
  CHECK(copy->references() == std::vector<const Layer*>{words});
  CHECK(copy->timestamp() >= spans->timestamp());
  copy->set_timestamp(spans->timestamp());
  CHECK(copy->to_json() == spans->to_json());
}

} // namespace linpipe
