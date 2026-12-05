// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <algorithm>

#include "core/selector.h"
#include "models/model_hub.h"
#include "utils/json_utils.h"
#include "utils/path_utf8.h"

namespace linpipe {

namespace {

// The name (and an empty key) is matched as a prefix. Any other key matches an entry value of the same key
// if it is a string, or else any element of an entry value of the key with an appended "s" if it is a list of strings.
bool matches_selector(const Json& entry, const Selector& selector) {
  if (selector.key.empty() || selector.key == "name")
    return selector.matches(json_get<const std::string&>(entry, "name"), /*prefix_match=*/true);

  if (auto value = entry.find(selector.key); value != entry.end())
    return value->is_string() && selector.matches(value->get_ref<const std::string&>());

  if (auto values = entry.find(selector.key + "s"); values != entry.end()) {
    auto is_string = [](const Json& element) { return element.is_string(); };
    auto matches = [&selector](const Json& element) { return selector.matches(element.get_ref<const std::string&>()); };
    return values->is_array() && std::ranges::all_of(*values, is_string) && std::ranges::any_of(*values, matches);
  }

  return false;
}

// The normalized absolute path of a model directory, if the name is one.
std::optional<std::filesystem::path> local_model_dir(std::string_view name) {
  std::error_code ec;
  auto path = std::filesystem::absolute(path_from_utf8(name), ec).lexically_normal();
  if (ec) return std::nullopt;
  if (!path.has_filename()) path = path.parent_path();
  if (!std::filesystem::is_regular_file(path / "model.json", ec)) return std::nullopt;
  return path;
}

} // namespace

std::string ModelHub::get_canonical_name(std::string_view name) {
  if (auto path = local_model_dir(name))
    return path_to_utf8(*path);

  // An exact model name is canonical; otherwise, the first (newest) entry matching the selectors is used.
  const Json* entry = asset_downloader_.assets_entry(name);
  if (entry && entry->contains("class"))
    return std::string(name);

  auto selectors = parse_selectors(name);
  if (selectors.empty())
    throw LinPipeError{"No model selectors were given"};

  // The entries are sorted from the newest, so the first matching one is the newest.
  const auto& entries = json_get_array(models_json(), "entries");
  auto match = std::ranges::find_if(entries, [&selectors](const Json& entry) {
    if (!entry.contains("class"))
      return false;
    return std::ranges::all_of(selectors, [&entry](const Selector& selector) {
      return matches_selector(entry, selector);
    });
  });
  if (match == entries.end())
    throw LinPipeError{"No model matches {}", name};

  const auto& canonical_name = json_get<const std::string&>(*match, "name");
  LOG(TRACE, "Resolved model {} to {}", name, canonical_name);
  return canonical_name;
}

std::unique_ptr<Model> ModelHub::get_model(std::string_view canonical_name) {
  std::optional<AssetDownloader> local_downloader;
  std::filesystem::path model_dir;
  if (auto path = local_model_dir(canonical_name)) {
    local_downloader.emplace(AssetDownloader::Local{}, path->parent_path(), family_);
    auto dir = local_downloader->get_downloaded_asset(path_to_utf8(path->filename()));
    if (!dir)
      throw LinPipeError("The model in {} is not valid", *path);
    model_dir = *dir;
  } else {
    const Json* entry = asset_downloader_.assets_entry(canonical_name);
    if (!entry || !entry->contains("class"))
      throw LinPipeError("Cannot find model with canonical name {}", canonical_name);
    model_dir = asset_downloader_.get_asset(canonical_name);
  }
  auto& downloader = local_downloader ? *local_downloader : asset_downloader_;

  Json config = downloader.load_asset_json(model_dir / "model.json");
  auto model_class = json_get<std::string>(config, "class");

  Model::Requirements requirements;
  if (config.contains("requirements"))
    for (const auto& requirement : json_get<std::vector<std::string>>(config, "requirements"))
      requirements.push_back(downloader.get_asset(requirement));

  if (auto model = create_model(model_class, model_dir, std::move(config), std::move(requirements)))
    return model;
  throw LinPipeError("Model {} has an unknown class {}", canonical_name, model_class);
}

} // namespace linpipe
