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

// A view of a layer, created by one of the view providers of the layer; it keeps the layer alive. Views are
// reference-counted, so all view types have protected constructors and are created by make_ref. Layers can store
// views of other layers, but never of themselves, which would create a reference cycle.
class View : public RefCounted<View> {
 public:
  static constexpr std::string_view TYPE = "view";

  virtual ~View() = default;

  virtual std::string_view type() const = 0;

  // The layer the view was created from.
  const Layer& layer() const { return *layer_; }
  // The layers the view refers to directly, i.e., its layer and any other layers it depends on that are not
  // referenced by its layer; the references of these layers are not included.
  virtual std::vector<const Layer*> references() const { return {layer_.get()}; }
  // The canonical selectors re-creating an equivalent view by layer().create_view.
  std::span<const Selector> selectors() const { return selectors_; }

  // Whether the view matches all the selectors: those with a key starting with "layer_" must match the layer
  // (with the prefix removed), every other one must be matched by matches_selector.
  bool matches(std::span<const Selector> selectors) const;

  // New layers providing an equivalent view, in topological order, so that they can be added to a document one
  // by one; the last layer provides the view and has the current timestamp and the same name and other metadata
  // as layer(). It is a shallow copy, so it shares the views it refers to, which keep their layers alive. However,
  // a referenced view of layer() itself cannot be shared, because the result must not depend on layer(); the views
  // referring to such views must override to_layers, converting them to helper layers placed before the last one.
  virtual std::vector<Ref<Layer>> to_layers() const = 0;

 protected:
  View(const Layer& layer, std::vector<Selector> selectors) : layer_(&layer), selectors_(std::move(selectors)) {}

  // By default, the selector must match a canonical selector with the same key ("type" if empty); views can
  // override it to match additional selectors, but every view must still match its canonical selectors.
  virtual bool matches_selector(const Selector& selector) const;

  // Helpers for to_layers: share a referenced view independent of layer(), i.e., not a view of it; copy the name
  // and other metadata except the timestamp of layer() to the last layer; and name a helper layer "{name}_{type}"
  // after layer().
  template<std::derived_from<View> T>
  Ref<const T> share_independent(const T& view) const;
  Ref<Layer> with_layer_metadata(Ref<Layer> target) const;
  void set_helper_layer_name(Layer& layer) const;

 private:
  Ref<const Layer> layer_;
  std::vector<Selector> selectors_;
};

template<std::derived_from<View> T>
Ref<const T> View::share_independent(const T& view) const {
  if (&view.layer() == layer_.get())
    throw LinPipeError("Cannot convert the '{}' view of the layer '{}:name={}' to layers, because it refers to another view of "
                       "the same layer; such a view must override to_layers",
                       type(), layer_->type(), layer_->name());
  return Ref(&view);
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
