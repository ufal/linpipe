// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <algorithm>
#include <functional>

#include "core/view.h"

namespace linpipe {

bool View::matches(std::span<const Selector> selectors) const {
  auto [layer_selectors, view_selectors] = split_layer_selectors(selectors);
  return layer_->matches(layer_selectors) && std::ranges::all_of(view_selectors, std::bind_front(&View::matches_selector, this));
}

bool View::matches_selector(const Selector& selector) const {
  return std::ranges::any_of(selectors_, [&selector](const Selector& canonical) {
    return (selector.key == canonical.key || (selector.key.empty() && canonical.key == "type")) && selector.matches(canonical.value);
  });
}

void View::add_with_layer_metadata(std::unique_ptr<Layer> target, std::vector<std::unique_ptr<Layer>>& layers) const {
  target->model = layer_->model;
  target->license = layer_->license;
  target->timestamp = layer_->timestamp;
  layers.push_back(std::move(target));
}

} // namespace linpipe
