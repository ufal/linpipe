// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <algorithm>

#include "core/document.h"
#include "utils/json_utils.h"

namespace linpipe {

Document::~Document() {
  for (auto& layer : layers_) layer->document_ = nullptr;
}

const Layer& Document::append_layer(Ref<Layer> layer) {
  if (!layer)
    throw LinPipeError("Cannot add a null layer to a document");
  if (layer->document_)
    throw LinPipeError("Cannot add the layer '{}:name={}' already in {} document", layer->type(), layer->name(),
                       layer->document_ == this ? "this" : "another");

  for (const Layer* reference : layer->references())
    if (std::ranges::none_of(layers_, [reference](const Ref<Layer>& layer) { return layer.get() == reference; }))
      throw LinPipeError("Cannot add the layer '{}:name={}' referencing a layer not in the document", layer->type(), layer->name());

  if (layer->name().empty())
    layer->set_name(layer->type());

  auto has_name = [this](std::string_view name) {
    return std::ranges::any_of(layers_, [name](const Ref<Layer>& layer) { return layer->name() == name; });
  };
  if (has_name(layer->name())) {
    int suffix = 2;
    while (has_name(fmt::format("{}_{}", layer->name(), suffix)))
      suffix++;
    layer->set_name(fmt::format("{}_{}", layer->name(), suffix));
  }

  layer->document_ = this;
  layers_.push_back(std::move(layer));
  return *layers_.back();
}

const Layer* Document::get_layer(std::span<const Selector> selectors, bool throw_on_error) const {
  auto latest_layers = layers_ | std::views::reverse;
  auto layer = std::ranges::find_if(latest_layers, [selectors](const Ref<Layer>& layer) {
    return layer->matches(selectors);
  });
  if (layer != latest_layers.end()) return layer->get();
  if (!throw_on_error) return nullptr;
  throw LinPipeError("No layer of the document matches the selectors '{}'", selectors);
}

Ref<Layer> Document::del_layer(std::span<const Selector> selectors) {
  auto matches = [selectors](const Ref<Layer>& layer) { return layer->matches(selectors); };
  auto layer = std::ranges::find_if(layers_, matches);
  if (layer == layers_.end())
    throw LinPipeError("No layer of the document matches the selectors '{}'", selectors);
  if (std::ranges::any_of(std::next(layer), layers_.end(), matches))
    throw LinPipeError("Multiple layers of the document match the selectors '{}'", selectors);
  for (const auto& later : std::ranges::subrange(std::next(layer), layers_.end()))
    if (auto references = later->references(); std::ranges::find(references, layer->get()) != references.end())
      throw LinPipeError("Cannot delete the layer '{}:name={}' referenced by the layer '{}:name={}'", (*layer)->type(), (*layer)->name(),
                         later->type(), later->name());

  auto deleted = std::move(*layer);
  layers_.erase(layer);
  deleted->document_ = nullptr;
  return deleted;
}

Ref<const View> Document::create_view(std::span<const Selector> selectors, bool throw_on_error) const {
  auto [layer_selectors, view_selectors] = split_layer_selectors(selectors);

  for (const auto& layer : layers_ | std::views::reverse)
    if (layer->matches(layer_selectors))
      if (auto view = layer->create_view(view_selectors, false))
        return view;

  if (!throw_on_error) return nullptr;
  throw LinPipeError("No layer of the document provides a view matching the selectors '{}'", selectors);
}

bool Document::has_metadata_key(std::string_view key) const {
  json_assert_object(metadata_);
  return metadata_.contains(key);
}

const Json& Document::get_metadata_key(std::string_view key) const {
  json_assert_object(metadata_);
  auto value = metadata_.find(key);
  if (value == metadata_.end())
    throw LinPipeError("The document metadata do not contain a key '{}'", key);
  return *value;
}

Json& Document::get_metadata_key(std::string_view key) {
  return const_cast<Json&>(std::as_const(*this).get_metadata_key(key));
}

Json& Document::set_metadata_key(std::string_view key, Json value) {
  json_assert_object(metadata_);
  auto& stored = metadata_[key];
  stored = std::move(value);
  return stored;
}

bool Document::del_metadata_key(std::string_view key) {
  json_assert_object(metadata_);
  return metadata_.erase(key) > 0;
}

} // namespace linpipe
