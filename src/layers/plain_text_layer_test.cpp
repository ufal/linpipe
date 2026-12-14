// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/plain_text_layer.h"
#include "lib/doctest/doctest.h"
#include "lib/json/json.h"
#include "utils/timestamp.h"
#include "views/plain_text_view.h"
#include "views/tokens_view.h"

namespace linpipe {

TEST_CASE("PlainTextLayer") {
  auto plain_text = make_ref<PlainTextLayer>();
  CHECK(plain_text->type() == "plain_text");
  CHECK(plain_text->name() == "plain_text");
  CHECK(make_ref<PlainTextLayer>("text")->name() == "text");

  // The timestamp is set to the current time on construction.
  std::string before = current_timestamp();
  CHECK(make_ref<PlainTextLayer>()->timestamp() >= before);
  CHECK(make_ref<PlainTextLayer>()->timestamp() <= current_timestamp());
}

TEST_CASE("PlainTextLayer Layer::create") {
  auto layer = Layer::create("plain_text", "text");
  CHECK(layer->type() == "plain_text");
  CHECK(layer->name() == "text");
  CHECK(dynamic_cast<PlainTextLayer*>(layer.get()));

  CHECK_THROWS_AS(Layer::create("unknown"), LinPipeError);
}

TEST_CASE("PlainTextLayer Layer::matches") {
  auto layer = make_ref<PlainTextLayer>("text");
  layer->set_model("udpipe");

  CHECK(layer->matches({}));
  CHECK(layer->matches(std::vector<Selector>{{"type", "plain_text"}}));
  CHECK(layer->matches(std::vector<Selector>{{"", "plain_text"}}));
  CHECK_FALSE(layer->matches(std::vector<Selector>{{"", "text"}}));
  CHECK(layer->matches(std::vector<Selector>{{"name", "text"}, {"model", "udpipe"}}));
  CHECK_FALSE(layer->matches(std::vector<Selector>{{"name", "other"}}));
  CHECK_FALSE(layer->matches(std::vector<Selector>{{"name", "text"}, {"model", "other"}}));
  CHECK_FALSE(layer->matches(std::vector<Selector>{{"unknown", "text"}}));
}

TEST_CASE("PlainTextLayer Layer::create_view") {
  auto layer = make_ref<PlainTextLayer>("text");
  layer->set_text("hello world");

  REQUIRE(layer->views().size() == 1);
  REQUIRE(layer->views()[0].selectors.size() == 1);
  CHECK(layer->views()[0].selectors[0].key == "type");
  CHECK(layer->views()[0].selectors[0].value == "plain_text");

  for (auto selectors : {std::vector<Selector>{}, std::vector<Selector>{{"type", "plain_text"}}, std::vector<Selector>{{"", "plain_text"}}}) {
    auto view = layer->create_view(selectors);
    CHECK(view->type() == "plain_text");
    CHECK(dynamic_cast<const PlainTextView&>(*view).text() == "hello world");
    CHECK(&view->layer() == layer.get());
    CHECK(view->references() == std::vector<const Layer*>{layer.get()});
    CHECK(fmt::to_string(view->selectors()) == "type=plain_text");
  }

  auto matched = layer->create_view({});
  for (const auto* selectors : {"", "plain_text", "type=plain_text:layer_name=text", "layer_type=plain_text:layer_name=TEXT"})
    CHECK(matched->matches(parse_selectors(selectors)));
  for (const auto* selectors : {"tokens", "name=text", "layer_name=other", "layer_type=tokens"})
    CHECK_FALSE(matched->matches(parse_selectors(selectors)));

  CHECK_THROWS_AS(layer->create_view(std::vector<Selector>{{"", "other"}}), LinPipeError);
  CHECK_THROWS_AS(layer->create_view(std::vector<Selector>{{"type", "plain_text"}, {"name", "text"}}), LinPipeError);

  Ref<const PlainTextView> view = layer->create_view<PlainTextView>({});
  CHECK(view->text() == "hello world");
  CHECK(layer->create_view<View>({})->type() == "plain_text");
  CHECK_THROWS_AS(layer->create_view<TokensView>({}), LinPipeError);

  CHECK(layer->create_view(std::vector<Selector>{{"", "plain_text"}}, false));
  CHECK_FALSE(layer->create_view(std::vector<Selector>{{"", "other"}}, false));
  CHECK(layer->create_view<PlainTextView>({}, false));
  CHECK_FALSE(layer->create_view<PlainTextView>(std::vector<Selector>{{"", "other"}}, false));
  CHECK_FALSE(layer->create_view<TokensView>({}, false));
}

TEST_CASE("PlainTextLayer Layer::create_from_json") {
  auto create_from_json = [](Json json) { return Layer::create_from_json(json); };
  CHECK_THROWS_AS(create_from_json(Json(42)), LinPipeError);
  CHECK_THROWS_AS(create_from_json(Json{{"name", "text"}, {"text", "hello world"}}), LinPipeError);
  CHECK_THROWS_AS(create_from_json(Json{{"type", "plain_text"}, {"text", "hello world"}}), LinPipeError);
  CHECK_THROWS_AS(create_from_json(Json{{"type", "unknown"}, {"name", "text"}, {"text", "hello world"}}), LinPipeError);
  CHECK_THROWS_AS(create_from_json(Json{{"type", "plain_text"}, {"name", "text"}}), LinPipeError);
  CHECK_THROWS_AS(create_from_json(Json{{"type", "plain_text"}, {"name", "text"}, {"text", 42}}), LinPipeError);

  Json json{{"type", "plain_text"}, {"name", "text"}, {"text", "hello world"}};
  auto layer = create_from_json(json);
  CHECK(layer->type() == "plain_text");
  CHECK(layer->name() == "text");
  CHECK(dynamic_cast<PlainTextLayer&>(*layer).text() == "hello world");
  CHECK(layer->model().empty());
  CHECK(layer->license().empty());
  CHECK(layer->timestamp().empty());
  CHECK(layer->to_json() == json);

  json.update(Json{{"model", "LinPipe"}, {"license", "CC BY-SA"}, {"timestamp", "2026-01-01T12:00:00Z"}});
  layer = create_from_json(json);
  CHECK(layer->model() == "LinPipe");
  CHECK(layer->license() == "CC BY-SA");
  CHECK(layer->timestamp() == "2026-01-01T12:00:00Z");
  CHECK(layer->to_json() == json);

  CHECK_THROWS_AS(create_from_json(Json{{"type", "plain_text"}, {"name", "text"}, {"text", "hello world"}, {"model", 42}}), LinPipeError);
}

TEST_CASE("PlainTextLayer View::to_layers") {
  auto layer = make_ref<PlainTextLayer>("text");
  layer->set_text("hello world");
  layer->set_model("LinPipe");
  layer->set_license("CC BY-SA");
  layer->set_timestamp("2026-01-01T12:00:00Z");

  auto layers = layer->create_view({})->to_layers();
  REQUIRE(layers.size() == 1);
  const auto& copy = layers.back();
  CHECK(dynamic_cast<PlainTextLayer*>(copy.get()));
  CHECK(copy->timestamp() > layer->timestamp());
  copy->set_timestamp(layer->timestamp());
  CHECK(copy->to_json() == layer->to_json());
}

} // namespace linpipe
