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
#include "layers/token_segments_layer.h"
#include "layers/token_spans_layer.h"
#include "layers/tokens_layer.h"
#include "lib/doctest/doctest.h"
#include "lib/json/json.h"
#include "views/labeled_tokens_view.h"
#include "views/token_segments_view.h"
#include "views/tokens_view.h"

namespace linpipe {

namespace {

const TokensLayer* add_tokens(Document& doc, std::string_view name, std::initializer_list<std::string_view> tokens) {
  auto layer = make_ref<TokensLayer>(name);
  for (auto token : tokens) layer->add_token(token);
  return &doc.add_layer(std::move(layer));
}

const TokensLayer* add_words(Document& doc) {
  return add_tokens(doc, "words", {"John", "sleeps", ".", "Mary", "runs", "fast", "."});
}

// The sentences "John sleeps ." and "Mary runs fast .".
const TokenSegmentsLayer* add_sentences(Document& doc, std::string_view name, const TokensLayer* tokens) {
  auto layer = make_ref<TokenSegmentsLayer>(name, tokens->create_view<TokensView>({}), "sentences");
  layer->add_segment(3);
  layer->add_segment(7);
  return &doc.add_layer(std::move(layer));
}

} // namespace

TEST_CASE("TokenSegmentsLayer") {
  auto empty = make_ref<TokenSegmentsLayer>();
  CHECK(empty->type() == "token_segments");
  CHECK(empty->name() == "token_segments");
  CHECK(empty->kind().empty());
  CHECK_THROWS_WITH_AS(empty->tokens_view(), doctest::Contains("has no tokens view"), LinPipeError);
  CHECK(empty->references().empty());
  CHECK(empty->num_segments() == 0);
  CHECK_THROWS_AS(empty->add_segment(1), LinPipeError);
  CHECK_FALSE(empty->create_view({}, false));

  auto layer = Layer::create("token_segments", "sents");
  CHECK(layer->name() == "sents");
  CHECK(dynamic_cast<TokenSegmentsLayer*>(layer.get()));

  auto doc = make_ref<Document>();
  const auto* words = add_words(*doc);
  const auto* sentences = add_sentences(*doc, "sentences", words);
  CHECK(&sentences->tokens_view().layer() == words);
  CHECK(sentences->references() == std::vector<const Layer*>{words});
  CHECK(sentences->kind() == "sentences");

  CHECK(sentences->num_segments() == 2);
  CHECK(sentences->segment(0) == Range{0, 3});
  CHECK(sentences->segment(1) == Range{3, 7});
  CHECK(sentences->segment(-2) == Range{0, 3});
  CHECK_THROWS_WITH_AS(sentences->segment(2), doctest::Contains("out of range"), LinPipeError);
  CHECK_THROWS_WITH_AS(sentences->segment(-3), doctest::Contains("out of range"), LinPipeError);

  CHECK(sentences->token_to_segment(0) == 0);
  CHECK(sentences->token_to_segment(2) == 0);
  CHECK(sentences->token_to_segment(3) == 1);
  CHECK(sentences->token_to_segment(-1) == 1);
  CHECK_THROWS_WITH_AS(sentences->token_to_segment(7), doctest::Contains("out of range"), LinPipeError);

  auto partial = make_ref<TokenSegmentsLayer>("partial", words->create_view<TokensView>({}));
  partial->add_segment(3);
  CHECK_THROWS_WITH_AS(partial->add_segment(3), doctest::Contains("does not follow the segment start 3"), LinPipeError);
  CHECK_THROWS_WITH_AS(partial->add_segment(8), doctest::Contains("exceeds the 7 tokens"), LinPipeError);
  CHECK_THROWS_WITH_AS(partial->token_to_segment(3), doctest::Contains("belongs to no segment"), LinPipeError);
  partial->clear();
  CHECK(partial->num_segments() == 0);
  partial->add_segment(7);
  CHECK(partial->segment(0) == Range{0, 7});
}

TEST_CASE("TokenSegmentsLayer JSON") {
  auto doc = make_ref<Document>();
  const auto* words = add_words(*doc);
  const auto* sentences = add_sentences(*doc, "sentences", words);

  Json json = sentences->to_json();
  CHECK(json["timestamp"] == sentences->timestamp());
  json.erase("timestamp");
  CHECK(json == Json::parse(R"({"type": "token_segments", "name": "sentences", "references": {"tokens_view": "layer_name=words:type=tokens"},
                                "kind": "sentences", "segment_ends": [3, 7]})"));

  Json copy = json;
  auto loaded = Layer::create_from_json(copy, doc.get());
  const auto& loaded_sentences = dynamic_cast<const TokenSegmentsLayer&>(*loaded);
  CHECK(&loaded_sentences.tokens_view().layer() == words);
  CHECK(loaded_sentences.kind() == "sentences");
  CHECK(loaded_sentences.to_json() == json);

  copy = json;
  copy.erase("references");
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("has no 'tokens_view' reference"), LinPipeError);
  copy = json;
  copy["segment_ends"] = Json::parse("[3, 3]");
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("does not follow"), LinPipeError);
  copy = json;
  copy["segment_ends"] = Json::parse("[8]");
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("exceeds the 7 tokens"), LinPipeError);

  // Segments exceeding the tokens (possible only by modifying the referenced layer) are not serialized.
  auto shrinking = make_ref<TokensLayer>("shrinking");
  shrinking->add_token("hi");
  auto exceeding = make_ref<TokenSegmentsLayer>("exceeding", shrinking->create_view<TokensView>({}));
  exceeding->add_segment(1);
  shrinking->clear();
  CHECK_THROWS_WITH_AS(exceeding->to_json(), doctest::Contains("exceeds the 0 tokens"), LinPipeError);

  // Without a kind and segments, only the reference is stored.
  auto no_segments = make_ref<TokenSegmentsLayer>("no_segments", words->create_view<TokensView>({}));
  no_segments->set_timestamp("");
  CHECK(no_segments->to_json() == Json::parse(R"({"type": "token_segments", "name": "no_segments",
                                                  "references": {"tokens_view": "layer_name=words:type=tokens"}})"));
}

TEST_CASE("TokenSegmentsLayer Layer::create_view") {
  auto doc = make_ref<Document>();
  const auto* words = add_words(*doc);
  const auto* sentences = add_sentences(*doc, "sentences", words);
  const auto* subwords = add_tokens(*doc, "subwords", {"Jo", "hn"});
  const auto* other = &doc->add_layer(make_ref<TokenSegmentsLayer>("other", subwords->create_view<TokensView>({})));

  auto view = sentences->create_view<TokenSegmentsView>({});
  CHECK(&view->layer() == sentences);
  CHECK(&view->tokens_view().layer() == words);
  CHECK(view->kind() == "sentences");
  CHECK(view->num_segments() == 2);
  CHECK(view->segment(-1) == Range{3, 7});
  CHECK(view->token_to_segment(4) == 1);
  CHECK(fmt::to_string(view->selectors()) == "type=token_segments:kind=sentences");
  CHECK(&sentences->create_view(view->selectors())->layer() == sentences);

  // The kind is omitted from the canonical selectors when empty, but it is matched also then.
  auto other_view = other->create_view<TokenSegmentsView>({});
  CHECK(fmt::to_string(other_view->selectors()) == "type=token_segments");
  CHECK(other_view->matches(parse_selectors("kind=")));
  CHECK_FALSE(other_view->matches(parse_selectors("kind=sentences")));

  CHECK(sentences->create_view(parse_selectors("token_segments:ref=layer_name=words"), false));
  CHECK_FALSE(sentences->create_view(parse_selectors("token_segments:ref=layer_name=subwords"), false));
  CHECK_FALSE(sentences->create_view(parse_selectors("token_segments:kind=paragraphs"), false));
  CHECK(sentences->matches(parse_selectors("token_segments:kind=sentences:ref=layer_name=words")));
  CHECK_FALSE(sentences->matches(parse_selectors("kind=paragraphs")));
  CHECK_FALSE(sentences->matches(parse_selectors("ref=layer_name=subwords")));
  CHECK_FALSE(make_ref<TokenSegmentsLayer>()->matches(parse_selectors("ref=tokens")));
  CHECK(&doc->create_view(parse_selectors("token_segments"))->layer() == other);
  CHECK(&doc->create_view(parse_selectors("token_segments:kind=sentences"))->layer() == sentences);
  CHECK(&doc->create_view(parse_selectors("token_segments:ref=layer_name=words"))->layer() == sentences);

  // The segments are not provided as token spans, so they are never found instead of the spans of another layer.
  CHECK_FALSE(sentences->create_view(parse_selectors("token_spans"), false));
  auto entities = make_ref<TokenSpansLayer>("entities", words->create_view<TokensView>({}));
  entities->add_span({0, 1});
  const auto* entities_layer = &doc->add_layer(std::move(entities));
  doc->add_layer(make_ref<TokenSegmentsLayer>("later", words->create_view<TokensView>({}), "sentences"));
  CHECK(&doc->create_view(parse_selectors("token_spans"))->layer() == entities_layer);
}

TEST_CASE("TokenSegmentsLayer with LabeledTokensLayer") {
  auto doc = make_ref<Document>();
  const auto* words = add_words(*doc);
  add_tokens(*doc, "subwords", {"Jo", "hn"});
  add_sentences(*doc, "sentences", words);
  auto tags = make_ref<LabeledTokensLayer>("tags", words->create_view<TokensView>({}), "upos");
  for (const auto* tag : {"PROPN", "VERB", "PUNCT", "PROPN", "VERB", "ADV", "PUNCT"}) tags->add_label(tag);
  doc->add_layer(std::move(tags));

  // Both layers index the same tokens, which the "ref" selector guarantees, so the segments are just token ranges.
  auto sentences = doc->create_view<TokenSegmentsView>(parse_selectors("token_segments:kind=sentences"));
  auto ref = fmt::format("layer_name={}:{}", sentences->tokens_view().layer().name(), sentences->tokens_view().selectors());
  std::vector<Selector> selectors{{"type", "labeled_tokens"}, {"ref", ref}};
  auto labels = doc->create_view<LabeledTokensView>(selectors);

  std::vector<std::string> tagged;
  for (ptrdiff_t s = 0; s < static_cast<ptrdiff_t>(sentences->num_segments()); s++) {
    Range range = sentences->segment(s);
    std::string sentence;
    for (auto i = static_cast<ptrdiff_t>(range.start); i < static_cast<ptrdiff_t>(range.end); i++)
      sentence.append(sentence.empty() ? "" : " ").append(sentences->tokens_view().token(i)).append("/").append(labels->label(i));
    tagged.push_back(sentence);
  }
  CHECK(tagged == std::vector<std::string>{"John/PROPN sleeps/VERB ./PUNCT", "Mary/PROPN runs/VERB fast/ADV ./PUNCT"});

  CHECK_FALSE(doc->create_view(parse_selectors("labeled_tokens:ref=layer_name=subwords"), false));
}

TEST_CASE("TokenSegmentsLayer View::to_layers") {
  auto doc = make_ref<Document>();
  const auto* words = add_words(*doc);
  const auto* sentences = add_sentences(*doc, "sentences", words);

  auto layers = sentences->create_view({})->to_layers();
  REQUIRE(layers.size() == 1);
  const auto& copy = layers.back();
  CHECK(dynamic_cast<TokenSegmentsLayer*>(copy.get()));
  CHECK(copy->references() == std::vector<const Layer*>{words});
  CHECK(copy->timestamp() >= sentences->timestamp());
  copy->set_timestamp(sentences->timestamp());
  CHECK(copy->to_json() == sentences->to_json());
}

} // namespace linpipe
