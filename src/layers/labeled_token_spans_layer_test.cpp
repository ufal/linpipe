// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "core/document.h"
#include "layers/labeled_token_spans_layer.h"
#include "layers/labeled_tokens_layer.h"
#include "layers/token_spans_layer.h"
#include "layers/tokens_layer.h"
#include "lib/doctest/doctest.h"
#include "lib/json/json.h"
#include "views/labeled_token_spans_view.h"
#include "views/token_spans_view.h"
#include "views/tokens_view.h"

namespace linpipe {

namespace {

// The tokens "John Smith visited Prague ." with the spans "John Smith", "John", "Prague", and an empty span.
const TokenSpansLayer* add_token_spans(Document& doc) {
  auto tokens = make_ref<TokensLayer>("words");
  for (const auto* token : {"John", "Smith", "visited", "Prague", "."}) tokens->add_token(token);
  const auto& words = doc.add_layer(std::move(tokens));

  auto spans = make_ref<TokenSpansLayer>("entities", words.create_view<TokensView>({}));
  for (Range span : {Range{0, 2}, Range{0, 1}, Range{3, 4}, Range{5, 5}}) spans->add_span(span);
  return &doc.add_layer(std::move(spans));
}

const LabeledTokenSpansLayer* add_labeled_token_spans(Document& doc, std::string_view name, const TokenSpansLayer* spans,
                                                      std::string_view tagset, std::initializer_list<std::string_view> labels) {
  auto layer = make_ref<LabeledTokenSpansLayer>(name, spans->create_view<TokenSpansView>({}), tagset);
  for (auto label : labels) layer->add_label(label);
  return &doc.add_layer(std::move(layer));
}

// Views of a layer of a different type, as provided for example by a labeled tokens layer with span-encoded labels.
class TestTokenSpansView : public TokenSpansView {
 public:
  const TokensView& tokens_view() const override { return *tokens_view_; }
  size_t num_spans() const override { return spans_.size(); }
  Range span(ptrdiff_t index) const override { return spans_.at(index); }

 protected:
  TestTokenSpansView(const Layer& layer, Ref<const TokensView> tokens_view, std::vector<Range> spans)
      : TokenSpansView(layer, {{"type", std::string(TYPE)}}), tokens_view_(std::move(tokens_view)), spans_(std::move(spans)) {}

 private:
  Ref<const TokensView> tokens_view_;
  std::vector<Range> spans_;
};

class TestLabeledTokenSpansView : public LabeledTokenSpansView {
 public:
  const TokenSpansView& token_spans_view() const override { return *token_spans_view_; }
  std::string_view tagset() const override { return "conll"; }
  size_t num_spans() const override { return labels_.size(); }
  std::string_view label(ptrdiff_t index) const override { return labels_.at(index); }

 protected:
  TestLabeledTokenSpansView(const Layer& layer, Ref<const TokenSpansView> token_spans_view, std::vector<std::string> labels)
      : LabeledTokenSpansView(layer, {{"type", std::string(TYPE)}}), token_spans_view_(std::move(token_spans_view)),
        labels_(std::move(labels)) {}

 private:
  Ref<const TokenSpansView> token_spans_view_;
  std::vector<std::string> labels_;
};

// A view referring to another view of its own layer, which it converts to a helper layer.
class ConvertingLabeledTokenSpansView : public TestLabeledTokenSpansView {
 public:
  std::vector<Ref<Layer>> to_layers() const override {
    auto layers = token_spans_view().to_layers();
    set_helper_layer_name(*layers.back());
    auto labeled = make_ref<LabeledTokenSpansLayer>(layer().name(), layers.back()->create_view<TokenSpansView>({}), tagset());
    for (ptrdiff_t i = 0; i < static_cast<ptrdiff_t>(num_spans()); i++) labeled->add_label(label(i));
    layers.push_back(with_layer_metadata(std::move(labeled)));
    return layers;
  }

 protected:
  using TestLabeledTokenSpansView::TestLabeledTokenSpansView;
};

} // namespace

TEST_CASE("LabeledTokenSpansLayer") {
  auto empty = make_ref<LabeledTokenSpansLayer>();
  CHECK(empty->type() == "labeled_token_spans");
  CHECK(empty->name() == "labeled_token_spans");
  CHECK_THROWS_WITH_AS(empty->token_spans_view(), doctest::Contains("has no token spans view"), LinPipeError);
  CHECK(empty->tagset().empty());
  CHECK(empty->references().empty());
  CHECK_THROWS_AS(empty->num_spans(), LinPipeError);
  CHECK_THROWS_AS(empty->to_json(), LinPipeError);
  CHECK_FALSE(empty->create_view({}, false));

  auto layer = Layer::create("labeled_token_spans", "ner");
  CHECK(layer->name() == "ner");
  CHECK(dynamic_cast<LabeledTokenSpansLayer*>(layer.get()));

  // Multiple labelings of the same spans.
  auto doc = make_ref<Document>();
  const auto* spans = add_token_spans(*doc);
  const auto* ner = add_labeled_token_spans(*doc, "ner", spans, "conll", {"PER", "PER", "LOC"});
  const auto* wikidata = add_labeled_token_spans(*doc, "wikidata", spans, "", {"Q1", "", "Q1085"});
  CHECK(&ner->token_spans_view().layer() == spans);
  CHECK(ner->references() == std::vector<const Layer*>{spans});
  CHECK(ner->tagset() == "conll");
  CHECK(wikidata->tagset().empty());

  CHECK(ner->num_spans() == 4);
  CHECK(ner->label(0) == "PER");
  CHECK(ner->label(-2) == "LOC");
  CHECK(ner->label(3).empty());
  CHECK(wikidata->label(1).empty());
  CHECK(wikidata->label(2) == "Q1085");
  CHECK_THROWS_WITH_AS(ner->label(4), doctest::Contains("out of range"), LinPipeError);
  CHECK_THROWS_WITH_AS(ner->label(-5), doctest::Contains("out of range"), LinPipeError);

  auto full = make_ref<LabeledTokenSpansLayer>("full", spans->create_view<TokenSpansView>({}));
  for (int i = 0; i < 4; i++) full->add_label("X");
  CHECK_THROWS_WITH_AS(full->add_label("X"), doctest::Contains("Cannot add a label of span 4"), LinPipeError);
  full->clear();
  CHECK(full->label(0).empty());
  full->add_label("Y");
  CHECK(full->label(0) == "Y");
}

TEST_CASE("LabeledTokenSpansLayer JSON") {
  auto doc = make_ref<Document>();
  const auto* spans = add_token_spans(*doc);
  const auto* ner = add_labeled_token_spans(*doc, "ner", spans, "conll", {"PER", "", "LOC", ""});

  Json json = ner->to_json();
  CHECK(json["timestamp"] == ner->timestamp());
  json.erase("timestamp");
  CHECK(json == Json::parse(R"({"type": "labeled_token_spans", "name": "ner",
                                "references": {"token_spans_view": "layer_name=entities:type=token_spans"},
                                "tagset": "conll", "labels": ["PER", "", "LOC", ""]})"));

  Json copy = json;
  auto loaded = Layer::create_from_json(copy, doc.get());
  const auto& loaded_ner = dynamic_cast<const LabeledTokenSpansLayer&>(*loaded);
  CHECK(&loaded_ner.token_spans_view().layer() == spans);
  CHECK(loaded_ner.to_json() == json);

  // The trailing empty labels are kept, so add_label continues after them.
  copy = json;
  copy["labels"] = Json::array({"PER", ""});
  loaded = Layer::create_from_json(copy, doc.get());
  CHECK(loaded->to_json()["labels"] == Json::array({"PER", ""}));
  dynamic_cast<LabeledTokenSpansLayer&>(*loaded).add_label("LOC");
  CHECK(dynamic_cast<LabeledTokenSpansLayer&>(*loaded).label(2) == "LOC");

  copy = json;
  copy.erase("references");
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("has no 'token_spans_view' reference"), LinPipeError);
  copy = json;
  copy["labels"] = Json::array({"X", "X", "X", "X", "X"});
  CHECK_THROWS_WITH_AS(Layer::create_from_json(copy, doc.get()), doctest::Contains("has 5 labels, but only 4 spans"), LinPipeError);

  // Without labels and a tagset, only the reference is stored; empty labels are stored.
  auto unlabeled = make_ref<LabeledTokenSpansLayer>("unlabeled", spans->create_view<TokenSpansView>({}));
  unlabeled->set_timestamp("");
  CHECK(unlabeled->to_json() == Json::parse(R"({"type": "labeled_token_spans", "name": "unlabeled",
                                               "references": {"token_spans_view": "layer_name=entities:type=token_spans"}})"));
  unlabeled->add_label("");
  CHECK(unlabeled->to_json()["labels"] == Json::array({""}));

  // Labels exceeding the spans (possible only by modifying the referenced layer) are not serialized.
  auto shrinking = make_ref<TokenSpansLayer>("shrinking", spans->tokens_view().layer().create_view<TokensView>({}));
  shrinking->add_span({0, 1});
  auto exceeding = make_ref<LabeledTokenSpansLayer>("exceeding", shrinking->create_view<TokenSpansView>({}));
  exceeding->add_label("X");
  shrinking->clear();
  CHECK_THROWS_WITH_AS(exceeding->to_json(), doctest::Contains("has 1 labels, but only 0 spans"), LinPipeError);
}

TEST_CASE("LabeledTokenSpansLayer Layer::create_view") {
  auto doc = make_ref<Document>();
  const auto* spans = add_token_spans(*doc);
  const auto* ner = add_labeled_token_spans(*doc, "ner", spans, "conll", {"PER", "PER", "LOC"});
  const auto* wikidata = add_labeled_token_spans(*doc, "wikidata", spans, "", {"Q1"});

  auto view = ner->create_view<LabeledTokenSpansView>({});
  CHECK(&view->layer() == ner);
  CHECK(&view->token_spans_view().layer() == spans);
  CHECK(view->tagset() == "conll");
  CHECK(view->num_spans() == 4);
  CHECK(view->label(0) == "PER");
  CHECK(view->label(-1).empty());
  CHECK(fmt::to_string(view->selectors()) == "type=labeled_token_spans:tagset=conll");
  CHECK(&ner->create_view(view->selectors())->layer() == ner);
  CHECK(fmt::to_string(wikidata->create_view({})->selectors()) == "type=labeled_token_spans");

  // The "ref" selectors can be nested to reach the tokens.
  for (const auto* selectors : {"labeled_token_spans:ref=layer_name=entities", "ref=ref=layer_name=words", "tagset=CoNLL"})
    CHECK(ner->create_view(parse_selectors(selectors), false));
  for (const auto* selectors : {"ref=layer_name=words", "ref=ref=layer_name=other", "tagset=", "tagset=upos"})
    CHECK_FALSE(ner->create_view(parse_selectors(selectors), false));
  CHECK(wikidata->create_view({})->matches(parse_selectors("labeled_token_spans:tagset=")));

  // The layers match the "ref" and "tagset" selectors like their views.
  CHECK(ner->matches(parse_selectors("labeled_token_spans:ref=layer_name=entities:tagset=conll")));
  CHECK(wikidata->matches(parse_selectors("tagset=")));
  CHECK_FALSE(ner->matches(parse_selectors("tagset=")));
  CHECK_FALSE(make_ref<LabeledTokenSpansLayer>()->matches(parse_selectors("ref=token_spans")));
  CHECK(doc->get_layer(parse_selectors("labeled_token_spans:tagset=conll")) == ner);

  CHECK(&doc->create_view(parse_selectors("labeled_token_spans"))->layer() == wikidata);
  CHECK(&doc->create_view(parse_selectors("labeled_token_spans:tagset=conll"))->layer() == ner);
}

TEST_CASE("LabeledTokenSpansLayer View::to_layers") {
  auto doc = make_ref<Document>();
  const auto* spans = add_token_spans(*doc);
  const auto* ner = add_labeled_token_spans(*doc, "ner", spans, "conll", {"PER", "PER", "LOC"});

  auto layers = ner->create_view({})->to_layers();
  REQUIRE(layers.size() == 1);
  const auto& copy = layers.back();
  const auto* copied = dynamic_cast<LabeledTokenSpansLayer*>(copy.get());
  REQUIRE(copied);
  CHECK(copied->name() == "ner");
  CHECK(&copied->token_spans_view().layer() == spans);
  CHECK(copied->tagset() == "conll");
  CHECK(copied->num_spans() == 4);
  for (ptrdiff_t i = 0; i < 4; i++) CHECK(copied->label(i) == ner->label(i));
}

TEST_CASE("LabeledTokenSpansView::to_layers of a view referring to a view of its own layer") {
  auto doc = make_ref<Document>();
  auto tokens = make_ref<TokensLayer>("words");
  for (const auto* token : {"John", "Smith", "visited", "Prague", "."}) tokens->add_token(token);
  const auto& words = doc->add_layer(std::move(tokens));
  auto labeled_tokens = make_ref<LabeledTokensLayer>("ner", words.create_view<TokensView>({}), "conll", SpanEncoding::BIO);
  for (const auto* label : {"B-PER", "I-PER", "O", "B-LOC", "O"}) labeled_tokens->add_label(label);
  labeled_tokens->set_model("LinPipe");
  const auto& ner = doc->add_layer(std::move(labeled_tokens));
  auto spans = make_ref<TestTokenSpansView>(ner, Ref(&ner.tokens_view()), std::vector<Range>{{0, 2}, {3, 4}});

  // The token spans are a view of the labeled tokens layer too, so they cannot be shared.
  CHECK_THROWS_AS(make_ref<TestLabeledTokenSpansView>(ner, spans, std::vector<std::string>{"PER", "LOC"})->to_layers(), LinPipeError);

  // A view overriding to_layers can convert them to a helper layer, sharing the tokens.
  auto layers = make_ref<ConvertingLabeledTokenSpansView>(ner, spans, std::vector<std::string>{"PER", "LOC"})->to_layers();
  REQUIRE(layers.size() == 2);
  const auto* helper = dynamic_cast<const TokenSpansLayer*>(layers[0].get());
  const auto* labeled = dynamic_cast<const LabeledTokenSpansLayer*>(layers[1].get());
  REQUIRE(helper);
  REQUIRE(labeled);
  CHECK(helper->name() == "ner_token_spans");
  CHECK(helper->model() == "LinPipe");
  CHECK(helper->references() == std::vector<const Layer*>{&words});
  CHECK(helper->num_spans() == 2);
  CHECK(helper->span(1) == Range{3, 4});
  CHECK(labeled->name() == "ner");
  CHECK(labeled->model() == "LinPipe");
  CHECK(labeled->references() == std::vector<const Layer*>{helper});
  CHECK(labeled->label(1) == "LOC");

  // After removing the original layer, the layers can be added to the document in order.
  spans.reset();
  CHECK(doc->del_layer(parse_selectors("name=ner")).get() == &ner);
  for (auto& layer : layers) doc->add_layer(layer);
  CHECK(doc->layers()[1].get() == helper);
  CHECK(doc->layers()[2].get() == labeled);
  CHECK(labeled->to_json()["references"]["token_spans_view"] == "layer_name=ner_token_spans:type=token_spans");
}

} // namespace linpipe
