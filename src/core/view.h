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

 protected:
  explicit View(const Layer& layer) : layer_(&layer) {}

 private:
  const Layer* layer_;
};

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
