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

#include "core/document.h"
#include "core/layer.h"
#include "core/view.h"
#include "utils/json_utils.h"

namespace linpipe {

std::unique_ptr<Layer> Layer::create_from_json(Json& json, const Document* document) {
  auto type = json_extract<std::string>(json, "type");
  auto name = json_extract<std::string>(json, "name");
  auto layer = create(type, name);
  layer->from_json(json, document);
  return layer;
}

void Layer::from_json(Json& json, const Document* /*document*/) {
  if (json.contains("model")) model = json_extract<std::string>(json, "model");
  if (json.contains("license")) license = json_extract<std::string>(json, "license");
  if (json.contains("timestamp")) timestamp = json_extract<std::string>(json, "timestamp");
}

Json Layer::to_json() const {
  Json json{{"type", type()}, {"name", name}};
  if (!model.empty()) json["model"] = model;
  if (!license.empty()) json["license"] = license;
  if (!timestamp.empty()) json["timestamp"] = timestamp;
  return json;
}

void Layer::reference_to_json(Json& json, std::string_view key, const Layer* layer) {
  if (layer) json["references"][key] = layer->name;
}

void Layer::reference_to_json(Json& json, std::string_view key, const View* view) {
  if (!view) return;
  std::vector<Selector> selectors{{"layer_name", view->layer().name}};
  selectors.insert(selectors.end(), view->selectors().begin(), view->selectors().end());
  json["references"][key] = fmt::to_string(selectors);
}

const std::string* Layer::find_reference(const Json& json, std::string_view key, const Document* document) {
  if (!json.contains("references")) return nullptr;
  const auto& references = json_get_object(json, "references");
  if (!references.contains(key)) return nullptr;
  const auto& reference = json_get<const std::string&>(references, key);
  if (!document)
    throw LinPipeError("Cannot resolve the reference '{}' to '{}' without a document", key, reference);
  return &reference;
}

const Layer& Layer::find_referenced_layer(std::string_view name, std::string_view key, const Document& document) {
  auto layer = std::ranges::find_if(document.layers(), [&name](const std::unique_ptr<Layer>& layer) { return layer->name == name; });
  if (layer == document.layers().end())
    throw LinPipeError("No layer named '{}' referenced by '{}' exists in the document", name, key);
  return **layer;
}

const Layer* Layer::find_layer_reference(const Json& json, std::string_view key, const Document* document) {
  const auto* reference = find_reference(json, key, document);
  if (!reference) return nullptr;
  return &find_referenced_layer(*reference, key, *document);
}

std::pair<const Layer*, std::vector<Selector>> Layer::find_view_reference(const Json& json, std::string_view key,
                                                                          const Document* document) {
  const auto* reference = find_reference(json, key, document);
  if (!reference) return {};
  auto selectors = parse_selectors(*reference);
  if (selectors.empty() || selectors.front().key != "layer_name")
    throw LinPipeError("The reference '{}' to the view '{}' does not start with a 'layer_name' selector", key, *reference);
  const auto* layer = &find_referenced_layer(selectors.front().value, key, *document);
  selectors.erase(selectors.begin());
  return {layer, std::move(selectors)};
}

bool Layer::matches(std::span<const Selector> selectors) const {
  return std::ranges::all_of(selectors, std::bind_front(&Layer::matches_selector, this));
}

bool Layer::matches_selector(const Selector& selector) const {
  if (selector.key.empty() || selector.key == "type") return selector.matches(type());
  if (selector.key == "name") return selector.matches(name);
  if (selector.key == "model") return selector.matches(model);
  return false;
}

std::unique_ptr<View> Layer::create_view(std::span<const Selector> selectors, const Document* document, bool throw_on_error) const {
  auto provides = [selectors](const ViewProvider& provider) {
    return std::ranges::all_of(selectors, [&provider](const Selector& selector) {
      return std::ranges::any_of(provider.selectors, [&selector](const Selector& offered) {
        return (selector.key == offered.key || (selector.key.empty() && offered.key == "type")) &&
            (offered.value == "*" || selector.matches(offered.value));
      });
    });
  };

  for (const auto& provider : views())
    if (provides(provider))
      if (auto view = provider.create(*this, selectors, document))
        return view;

  if (!throw_on_error) return nullptr;
  throw LinPipeError("No view of layer '{}:type={}' matches the selectors '{}'", name, type(), selectors);
}

} // namespace linpipe
