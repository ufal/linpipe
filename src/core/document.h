// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include "common.h"
#include "core/layer.h"
#include "core/selector.h"
#include "core/view.h"
#include "lib/json/json.h"

namespace linpipe {

// A document is a sequence of layers with unique names, from the oldest to the latest.
class Document {
 public:
  // Adds the layer, naming it by its type if unnamed and suffixing a duplicate name by _2, _3, ...
  // The layer can reference only layers already in the document, and it cannot be modified once added.
  template<std::derived_from<Layer> T>
  const T& add_layer(std::unique_ptr<T> layer);

  // Adds the non-empty list of layers in order as by add_layer, so a layer can reference the earlier ones, as do
  // the layers returned by View::to_layer; returns the last one. If a layer cannot be added, the earlier ones
  // stay in the document.
  const Layer& add_layers(std::vector<std::unique_ptr<Layer>> layers);

  // The latest layer matching all the selectors; if there is none, throws or returns nullptr.
  const Layer* get_layer(std::span<const Selector> selectors = {}, bool throw_on_error = true) const;
  // The same, additionally checking that the found layer is a T.
  template<std::derived_from<Layer> T>
  const T* get_layer(std::span<const Selector> selectors = {}, bool throw_on_error = true) const;

  // Removes and returns the single layer matching all the selectors, which must not be referenced by other layers.
  std::unique_ptr<Layer> del_layer(std::span<const Selector> selectors);

  const std::vector<std::unique_ptr<Layer>>& layers() const { return layers_; }

  // The first view matching the view selectors, created from the latest layer matching the layer selectors and
  // providing such a view; the selectors with a key starting with "layer_" are layer selectors (without
  // the prefix), the others are view selectors. If there is no such view, throws or returns nullptr.
  std::unique_ptr<View> create_view(std::span<const Selector> selectors, bool throw_on_error = true) const;
  // The same, additionally checking that the created view is a T.
  template<std::derived_from<View> T>
  std::unique_ptr<T> create_view(std::span<const Selector> selectors, bool throw_on_error = true) const;

  // The metadata must be a JSON object; a missing key in get_metadata_key throws.
  Json& metadata() { return metadata_; }
  const Json& metadata() const { return metadata_; }
  bool has_metadata_key(std::string_view key) const;
  const Json& get_metadata_key(std::string_view key) const;
  Json& get_metadata_key(std::string_view key);
  Json& set_metadata_key(std::string_view key, Json value);
  bool del_metadata_key(std::string_view key);

 private:
  const Layer& append_layer(std::unique_ptr<Layer> layer);

  std::vector<std::unique_ptr<Layer>> layers_;
  Json metadata_ = Json::object();
};

template<std::derived_from<Layer> T>
const T& Document::add_layer(std::unique_ptr<T> layer) {
  return static_cast<const T&>(append_layer(std::move(layer)));
}

template<std::derived_from<Layer> T>
const T* Document::get_layer(std::span<const Selector> selectors, bool throw_on_error) const {
  const auto* layer = get_layer(selectors, throw_on_error);
  if (!layer) return nullptr;
  if (const auto* typed_layer = dynamic_cast<const T*>(layer)) return typed_layer;
  if (!throw_on_error) return nullptr;
  throw LinPipeError("The layer '{}:name={}' matching the selectors '{}' is not a '{}' layer", layer->type(), layer->name, selectors, T::TYPE);
}

template<std::derived_from<View> T>
std::unique_ptr<T> Document::create_view(std::span<const Selector> selectors, bool throw_on_error) const {
  auto view = create_view(selectors, throw_on_error);
  if (!view) return nullptr;
  if (!dynamic_cast<T*>(view.get())) {
    if (!throw_on_error) return nullptr;
    throw LinPipeError("The view of the document matching the selectors '{}' is not a '{}' view", selectors, T::TYPE);
  }
  return std::unique_ptr<T>(static_cast<T*>(view.release()));
}

} // namespace linpipe
