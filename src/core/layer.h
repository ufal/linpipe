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
#include "core/selector.h"

namespace linpipe {

class Document;
class Layer;
class View;

// A view provider offers selectors, where a value "*" accepts any value of the given key (and also its absence).
// The create method receives all the view selectors and the document (which may be nullptr), so it can interpret
// the accepted values; it returns nullptr if the view cannot be created, and throws only on real errors.
// The created views must be views of the given layer, with canonical selectors re-creating an equivalent view.
struct ViewProvider {
  std::vector<Selector> selectors;
  std::unique_ptr<View> (*create)(const Layer& layer, std::span<const Selector> selectors, const Document* document);
};

class Layer {
 public:
  static constexpr std::string_view TYPE = "layer";

  virtual ~Layer() = default;

  // Create an empty layer of the given type. Implemented in layer_factory.cpp, which is
  // the only place where all layer types are listed.
  static std::unique_ptr<Layer> create(std::string_view type, std::string_view name = {});
  // The references to other layers are resolved using the document, which is required only when there are any.
  static std::unique_ptr<Layer> create_from_json(Json& json, const Document* document = nullptr);

  // Move this layer to a newly allocated layer of the same type, resetting
  // this layer to the state of a newly constructed layer of its type.
  virtual std::unique_ptr<Layer> move_to_unique() = 0;

  // The provided views, from the most preferred one.
  virtual std::span<const ViewProvider> views() const = 0;
  // The first successfully created provided view matching all the selectors; if there is none, throws or returns nullptr.
  std::unique_ptr<View> create_view(std::span<const Selector> selectors, const Document* document = nullptr, bool throw_on_error = true) const;
  template<std::derived_from<View> T>
  std::unique_ptr<T> create_view(std::span<const Selector> selectors, const Document* document = nullptr, bool throw_on_error = true) const;

  virtual std::string_view type() const = 0;

  std::string name;
  std::string model;
  std::string license;
  std::string timestamp;  // ISO 8601 date-time in UTC, e.g., 2026-01-01T12:00:00Z

  bool matches(std::span<const Selector> selectors) const;

  // The non-null layers referenced directly, which must be earlier layers of the same document; ideally each just once.
  // The references of these layers are not included, because they are protected from deletion by these layers.
  virtual std::vector<const Layer*> references() const { return {}; }

  virtual Json to_json() const;
  virtual std::string to_html() const = 0;

 protected:
  explicit Layer(std::string_view name) : name(name) {}
  Layer(Layer&&) = default;
  Layer& operator=(Layer&&) = default;

  virtual void from_json(Json& json, const Document* document);
  virtual bool matches_selector(const Selector& selector) const;
  static std::span<const ViewProvider> provided_views() { return {}; }

  // Read and write the given reference to a layer or a view in the "references" object of the JSON; a layer is stored
  // by its name, a view as the selectors "layer_name=NAME:SELECTORS" with the name of its layer and its selectors.
  // A missing key and a nullptr are skipped.
  template<std::derived_from<Layer> T>
  static const T* reference_from_json(const Json& json, std::string_view key, const Document* document);
  template<std::derived_from<View> T>
  static std::unique_ptr<T> reference_from_json(const Json& json, std::string_view key, const Document* document);
  static void reference_to_json(Json& json, std::string_view key, const Layer* layer);
  static void reference_to_json(Json& json, std::string_view key, const View* view);

 private:
  static const std::string* find_reference(const Json& json, std::string_view key, const Document* document);
  static const Layer& find_referenced_layer(std::string_view name, std::string_view key, const Document& document);
  static const Layer* find_layer_reference(const Json& json, std::string_view key, const Document* document);
  // The referenced layer (nullptr if the reference is missing) and the view selectors.
  static std::pair<const Layer*, std::vector<Selector>> find_view_reference(const Json& json, std::string_view key,
                                                                            const Document* document);
};

template<std::derived_from<Layer> T>
const T* Layer::reference_from_json(const Json& json, std::string_view key, const Document* document) {
  const Layer* layer = find_layer_reference(json, key, document);
  if (!layer) return nullptr;
  if (const auto* typed_layer = dynamic_cast<const T*>(layer)) return typed_layer;
  throw LinPipeError("The layer '{}:name={}' referenced by '{}' is not a '{}' layer", layer->type(), layer->name, key, T::TYPE);
}

template<std::derived_from<View> T>
std::unique_ptr<T> Layer::reference_from_json(const Json& json, std::string_view key, const Document* document) {
  auto [layer, selectors] = find_view_reference(json, key, document);
  if (!layer) return nullptr;
  return layer->create_view<T>(selectors, document);
}

template<std::derived_from<View> T>
std::unique_ptr<T> Layer::create_view(std::span<const Selector> selectors, const Document* document, bool throw_on_error) const {
  auto view = create_view(selectors, document, throw_on_error);
  if (!view) return nullptr;
  if (!dynamic_cast<T*>(view.get())) {
    if (!throw_on_error) return nullptr;
    throw LinPipeError("The view of layer '{}:name={}' matching the selectors '{}' is not a '{}' view", type(), name, selectors, T::TYPE);
  }
  return std::unique_ptr<T>(static_cast<T*>(view.release()));
}

template<typename T, typename Base = Layer>
class TypedLayer : public Base {
 public:
  std::string_view type() const override {
    static_assert(T::TYPE != Base::TYPE, "Classes derived from TypedLayer must define their own TYPE");
    return T::TYPE;
  }

  std::span<const ViewProvider> views() const override { return T::provided_views(); }

  std::unique_ptr<Layer> move_to_unique() override {
    T& self = static_cast<T&>(*this);
    auto moved = std::make_unique<T>(std::move(self));
    self = T();
    return moved;
  }

 private:
  template<typename... Args>
  explicit TypedLayer(Args&&... args) : Base(std::forward<Args>(args)...) {}
  friend T;
};

} // namespace linpipe
