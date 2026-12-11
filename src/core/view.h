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

namespace linpipe {

// A view of a layer, created by one of the view providers of the layer; it refers to the layer,
// so the layer must outlive it.
class View {
 public:
  static constexpr std::string_view TYPE = "view";

  virtual ~View() = default;

  virtual std::string_view type() const = 0;

  // The layer the view was created from.
  const Layer& layer() const { return *layer_; }
  // The layers the view refers to directly, i.e., its layer and any other layers it depends on that are not
  // referenced by its layer; the references of these layers are not included.
  virtual std::vector<const Layer*> references() const { return {layer_}; }
  // The canonical selectors re-creating an equivalent view by layer().create_view.
  std::span<const Selector> selectors() const { return selectors_; }

  // Whether the view matches all the selectors: those with a key starting with "layer_" must match the layer
  // (with the prefix removed), every other one must be matched by matches_selector.
  bool matches(std::span<const Selector> selectors) const;

  // New layers providing an equivalent view, in topological order, so that they can be added to a document
  // one by one; the last layer provides the view, and every layer can refer to earlier ones. All the layers
  // have the default name of their type (made unique by the document when added) and the model, license, and
  // timestamp of layer(). The views referred to by this view (directly or
  // indirectly) are re-created from their layers when these differ from layer(), so the result is a shallow
  // copy and the layers it refers to must outlive it; but the views of layer() itself (e.g., the token spans
  // of a labeled token spans view of a labeled tokens layer) are converted by their to_layer to the earlier
  // layers, so that the result does not depend on layer().
  virtual std::vector<std::unique_ptr<Layer>> to_layer() const = 0;

 protected:
  View(const Layer& layer, std::vector<Selector> selectors) : layer_(&layer), selectors_(std::move(selectors)) {}

  // By default, the selector must match a canonical selector with the same key ("type" if empty); views can
  // override it to match additional selectors, but every view must still match its canonical selectors.
  virtual bool matches_selector(const Selector& selector) const;

  // Helpers for to_layer: an equivalent of the given referenced view, either re-created from its layer, or, if it
  // is a view of layer(), created from the last of the layers of its to_layer, which are appended to the layers
  // (the created view has the canonical selectors of the new layer); and appending a layer with the model, license,
  // and timestamp of layer() to the layers.
  template<std::derived_from<View> T>
  std::unique_ptr<T> recreate(const T& view, std::vector<std::unique_ptr<Layer>>& layers) const;
  void add_with_layer_metadata(std::unique_ptr<Layer> target, std::vector<std::unique_ptr<Layer>>& layers) const;

 private:
  const Layer* layer_;
  std::vector<Selector> selectors_;
};

template<std::derived_from<View> T>
std::unique_ptr<T> View::recreate(const T& view, std::vector<std::unique_ptr<Layer>>& layers) const {
  if (&view.layer() != layer_) return view.layer().template create_view<T>(view.selectors());
  for (auto& layer : view.to_layer()) layers.push_back(std::move(layer));
  return layers.back()->template create_view<T>(std::vector<Selector>{{"type", std::string(T::TYPE)}});
}

template<typename T, typename Base = View>
class TypedView : public Base {
 public:
  std::string_view type() const override {
    static_assert(T::TYPE != Base::TYPE, "Classes derived from TypedView must define their own TYPE");
    return T::TYPE;
  }

 private:
  template<typename... Args>
  explicit TypedView(Args&&... args) : Base(std::forward<Args>(args)...) {}
  friend T;
};

} // namespace linpipe
