// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "core/document.h"
#include "layers/labeled_tokens_layer.h"
#include "layers/tokens_layer.h"
#include "lib/doctest/doctest.h"
#include "lib/json/json.h"
#include "views/labeled_tokens_view.h"
#include "views/tokens_view.h"

namespace linpipe {

namespace {

const TokensLayer* add_tokens(Document& doc, std::string_view name, std::initializer_list<std::string_view> tokens) {
  auto layer = make_ref<TokensLayer>(name);
  for (auto token : tokens) layer->add_token(token);
  return &doc.add_layer(std::move(layer));
}

// The labels "B-PER", empty, and "O" of three tokens, followed by an unlabeled token.
const LabeledTokensLayer* add_labeled_tokens(Document& doc, std::string_view name, const TokensLayer* tokens) {
  auto layer = make_ref<LabeledTokensLayer>(name, tokens->create_view<TokensView>({}), "conll", SpanEncoding::BIO);
  layer->add_label("B-PER");
  layer->add_label("");
  layer->add_label("O");
  return &doc.add_layer(std::move(layer));
}

} // namespace

TEST_CASE("LabeledTokensLayer") {
  auto empty = make_ref<LabeledTokensLayer>();
  CHECK(empty->type() == "labeled_tokens");
  CHECK(empty->name() == "labeled_tokens");
  CHECK_THROWS_WITH_AS(empty->tokens_view(), doctest::Contains("has no tokens view"), LinPipeError);
  CHECK(empty->tagset().empty());
  CHECK(empty->span_encoding() == SpanEncoding::NONE);
  CHECK(empty->references().empty());
  CHECK_THROWS_AS(empty->num_tokens(), LinPipeError);
  CHECK_THROWS_AS(empty->to_json(), LinPipeError);
  CHECK_FALSE(empty->create_view({}, false));

  auto layer = Layer::create("labeled_tokens", "ner");
  CHECK(layer->name() == "ner");
  CHECK(dynamic_cast<LabeledTokensLayer*>(layer.get()));

  auto doc = make_ref<Document>();
  const auto* tokens = add_tokens(*doc, "words", {"John", "Smith", "sleeps", "."});
  const auto* labeled = add_labeled_tokens(*doc, "ner", tokens);
  CHECK(&labeled->tokens_view().layer() == tokens);
  CHECK(labeled->references() == std::vector<const Layer*>{tokens});
  CHECK(labeled->tagset() == "conll");
  CHECK(labeled->span_encoding() == SpanEncoding::BIO);

  CHECK(labeled->num_tokens() == 4);
  CHECK(labeled->label(0) == "B-PER");
  CHECK(labeled->label(1).empty());
  CHECK(labeled->label(-2) == "O");
  CHECK(labeled->label(3).empty());
  CHECK_THROWS_WITH_AS(labeled->label(4), doctest::Contains("out of range"), LinPipeError);
  CHECK_THROWS_WITH_AS(labeled->label(-5), doctest::Contains("out of range"), LinPipeError);

  auto full = make_ref<LabeledTokensLayer>("full", tokens->create_view<TokensView>({}));
  for (int i = 0; i < 4; i++) full->add_label("");
  CHECK(full->label(0) == "");
  CHECK_THROWS_WITH_AS(full->add_label("O"), doctest::Contains("Cannot add a label of token 4"), LinPipeError);
  full->clear();
  CHECK(full->label(0).empty());
  full->add_label("O");
  CHECK(full->label(0) == "O");
  CHECK_THROWS_AS(empty->add_label("O"), LinPipeError);
}

TEST_CASE("LabeledTokensLayer JSON") {
  auto doc = make_ref<Document>();
  const auto* tokens = add_tokens(*doc, "words", {"John", "Smith", "sleeps", "."});
  const auto* labeled = add_labeled_tokens(*doc, "ner", tokens);

  Json json = labeled->to_json();
  CHECK(json["timestamp"] == labeled->timestamp());
  json.erase("timestamp");
  CHECK(json == Json::parse(R"({"type": "labeled_tokens", "name": "ner", "references": {"tokens_view": "layer_name=words:type=tokens"},
                                "tagset": "conll", "span_encoding": "BIO", "labels": ["B-PER", "", "O"]})"));

  Json copy = json;
  auto loaded = Layer::create_from_json(copy, doc.get());
  const auto& loaded_labeled = dynamic_cast<const LabeledTokensLayer&>(*loaded);
  CHECK(&loaded_labeled.tokens_view().layer() == tokens);
  CHECK(loaded_labeled.to_json() == json);

  // The span encoding is read case-insensitively, the trailing empty labels are kept, so add_label continues after them.
  copy = json;
  copy["span_encoding"] = "iob";
  copy["labels"] = Json::array({"B-PER", "", ""});
  loaded = Layer::create_from_json(copy, doc.get());
  auto& loaded_iob = dynamic_cast<LabeledTokensLayer&>(*loaded);
  CHECK(loaded_iob.span_encoding() == SpanEncoding::IOB);
  CHECK(loaded_iob.to_json()["labels"] == Json::array({"B-PER", "", ""}));
  loaded_iob.add_label("O");
  CHECK(loaded_iob.label(3) == "O");

  // A missing span encoding means NONE.
  copy = json;
  copy.erase("span_encoding");
  loaded = Layer::create_from_json(copy, doc.get());
  CHECK(dynamic_cast<const LabeledTokensLayer&>(*loaded).span_encoding() == SpanEncoding::NONE);

  // The nested BIO labels are stored with the canonical uppercase span encoding name, which is also a canonical selector.
  copy = json;
  copy["span_encoding"] = "nested_bio";
  copy["labels"] = Json::array({"B-ORG|B-PER", "I-ORG", "O"});
  loaded = Layer::create_from_json(copy, doc.get());
  const auto& loaded_nested = dynamic_cast<const LabeledTokensLayer&>(*loaded);
  CHECK(loaded_nested.span_encoding() == SpanEncoding::NESTED_BIO);
  CHECK(loaded_nested.label(0) == "B-ORG|B-PER");
  CHECK(loaded_nested.to_json()["span_encoding"] == "NESTED_BIO");
  CHECK(fmt::to_string(loaded_nested.create_view({})->selectors()) == "type=labeled_tokens:tagset=conll:span_encoding=NESTED_BIO");
  CHECK(loaded_nested.matches(parse_selectors("span_encoding=nested_bio")));
  CHECK_FALSE(loaded_nested.matches(parse_selectors("span_encoding=BIO")));

  copy = json;
  copy.erase("references");
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("has no 'tokens_view' reference"), LinPipeError);
  copy = json;
  for (const auto* span_encoding : {"", "IOB2"}) {
    copy = json;
    copy["span_encoding"] = span_encoding;
    CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("Unsupported span encoding"), LinPipeError);
  }
  copy = json;
  copy["labels"] = Json::array({"O", "O", "O", "O", "O"});
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("has 5 labels, but only 4 tokens"), LinPipeError);

  // Without labels, a tagset, and a span encoding, only the reference is stored; empty labels are stored.
  auto unlabeled = make_ref<LabeledTokensLayer>("unlabeled", tokens->create_view<TokensView>({}));
  unlabeled->set_timestamp("");
  CHECK(unlabeled->to_json() == Json::parse(R"({"type": "labeled_tokens", "name": "unlabeled",
                                               "references": {"tokens_view": "layer_name=words:type=tokens"}})"));
  unlabeled->add_label("");
  CHECK(unlabeled->to_json()["labels"] == Json::array({""}));

  // Labels exceeding the tokens (possible only by modifying the referenced layer) are not serialized.
  auto shrinking = make_ref<TokensLayer>("shrinking");
  shrinking->add_token("hi");
  auto exceeding = make_ref<LabeledTokensLayer>("exceeding", shrinking->create_view<TokensView>({}));
  exceeding->add_label("X");
  shrinking->clear();
  CHECK_THROWS_WITH_AS(exceeding->to_json(), doctest::Contains("has 1 labels, but only 0 tokens"), LinPipeError);
}

TEST_CASE("LabeledTokensLayer Layer::create_view") {
  auto doc = make_ref<Document>();
  const auto* words = add_tokens(*doc, "words", {"John", "Smith", "sleeps", "."});
  const auto* labeled = add_labeled_tokens(*doc, "ner", words);
  const auto* other = &doc->add_layer(make_ref<LabeledTokensLayer>("pos", words->create_view<TokensView>({})));

  auto view = labeled->create_view<LabeledTokensView>({});
  CHECK(&view->layer() == labeled);
  CHECK(&view->tokens_view().layer() == words);
  CHECK(view->tagset() == "conll");
  CHECK(view->span_encoding() == SpanEncoding::BIO);
  CHECK(view->num_tokens() == 4);
  CHECK(view->label(0) == "B-PER");
  CHECK(view->label(-1).empty());
  CHECK(fmt::to_string(view->selectors()) == "type=labeled_tokens:tagset=conll:span_encoding=BIO");
  CHECK(&labeled->create_view(view->selectors())->layer() == labeled);
  CHECK(fmt::to_string(other->create_view({})->selectors()) == "type=labeled_tokens");

  for (const auto* selectors : {"labeled_tokens:ref=layer_name=words", "tagset=CoNLL", "span_encoding=bio"})
    CHECK(labeled->create_view(parse_selectors(selectors), false));
  for (const auto* selectors : {"ref=layer_name=other", "ref=plain_text", "tagset=upos", "span_encoding=IOB", "span_encoding=IOB2"})
    CHECK_FALSE(labeled->create_view(parse_selectors(selectors), false));
  CHECK_FALSE(other->create_view(parse_selectors("tagset=conll"), false));
  CHECK_FALSE(other->create_view(parse_selectors("span_encoding=BIO"), false));

  // The default tagset and span encoding are matched, even if they are not canonical selectors.
  CHECK(other->create_view({})->matches(parse_selectors("labeled_tokens:tagset=:span_encoding=none")));
  CHECK_FALSE(view->matches(parse_selectors("tagset=")));
  CHECK_FALSE(view->matches(parse_selectors("span_encoding=NONE")));
  CHECK(&doc->create_view(parse_selectors("labeled_tokens:tagset="))->layer() == other);

  // The layers match the "ref", "tagset", and "span_encoding" selectors like their views.
  CHECK(labeled->matches(parse_selectors("labeled_tokens:ref=layer_name=words:tagset=CoNLL:span_encoding=bio")));
  CHECK(other->matches(parse_selectors("tagset=:span_encoding=NONE")));
  for (const auto* selectors : {"ref=layer_name=other", "tagset=", "span_encoding=NONE"})
    CHECK_FALSE(labeled->matches(parse_selectors(selectors)));
  CHECK_FALSE(make_ref<LabeledTokensLayer>()->matches(parse_selectors("ref=tokens")));
  CHECK(doc->get_layer(parse_selectors("labeled_tokens:tagset=conll")) == labeled);
  CHECK(doc->get_layer(parse_selectors("labeled_tokens:span_encoding=NONE")) == other);
  CHECK(view->matches(parse_selectors("layer_tagset=conll:layer_span_encoding=BIO")));

  CHECK(view->matches(parse_selectors("labeled_tokens:ref=layer_name=words::tokens:layer_name=ner")));
  CHECK_FALSE(view->matches(parse_selectors("labeled_tokens:ref=layer_name=other")));

  CHECK(&doc->create_view(parse_selectors("labeled_tokens"))->layer() == other);
  CHECK(&doc->create_view(parse_selectors("labeled_tokens:span_encoding=BIO"))->layer() == labeled);
}

TEST_CASE("LabeledTokensLayer View::to_layers") {
  auto doc = make_ref<Document>();
  const auto* words = add_tokens(*doc, "words", {"John", "Smith", "sleeps", "."});
  const auto* labeled = add_labeled_tokens(*doc, "ner", words);

  auto layers = labeled->create_view({})->to_layers();
  REQUIRE(layers.size() == 1);
  const auto& copy = layers.back();
  const auto* copied = dynamic_cast<LabeledTokensLayer*>(copy.get());
  REQUIRE(copied);
  CHECK(copied->name() == "ner");
  CHECK(&copied->tokens_view().layer() == words);
  CHECK(copied->tagset() == "conll");
  CHECK(copied->span_encoding() == SpanEncoding::BIO);
  CHECK(copied->num_tokens() == 4);
  for (ptrdiff_t i = 0; i < 4; i++) CHECK(copied->label(i) == labeled->label(i));
}

} // namespace linpipe
