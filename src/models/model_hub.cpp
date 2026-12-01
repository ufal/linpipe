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

// Model classes created by ModelHub
#include "models/test_models/test_model.h"
#include "models/test_models/test_no_files_model.h"

namespace linpipe {

namespace {

bool any_element_matches(const Json& entry, std::string_view key, const Selector& selector) {
  if (!entry.contains(key))
    return false;
  return std::ranges::any_of(json_get_array(entry, key), [&selector](const Json& element) {
    return selector.matches(json_get<const std::string&>(element));
  });
}

bool matches_selector(const Json& entry, const Selector& selector) {
  if (selector.key.empty() || selector.key == "name")
    return selector.matches(json_get<const std::string&>(entry, "name"), /*prefix_match=*/true);
  if (selector.key == "language") return any_element_matches(entry, "languages", selector);
  if (selector.key == "operation") return any_element_matches(entry, "operations", selector);
  throw LinPipeError{"Unknown model selector key '{}'; the supported ones are 'name', 'language', and 'operation'", selector.key};
}

} // namespace

std::unique_ptr<Model> ModelHub::get_model(std::string_view name) {
  // A model directory on disk, or a model from the index.
  std::error_code ec;
  auto path = std::filesystem::absolute(path_from_utf8(name), ec).lexically_normal();
  if (!path.has_filename()) path = path.parent_path();
  std::optional<AssetDownloader> local_downloader;
  if (!ec && std::filesystem::is_regular_file(path / "model.json", ec))
    local_downloader.emplace(AssetDownloader::Local{}, path.parent_path(), family_);
  auto& downloader = local_downloader ? *local_downloader : asset_downloader_;

  std::filesystem::path model_dir;
  if (local_downloader) {
    auto dir = local_downloader->get_downloaded_asset(path_to_utf8(path.filename()));
    if (!dir)
      throw LinPipeError("The model in {} is not valid", path);
    model_dir = *dir;
  } else {
    // An exact model name is used directly; otherwise, the first (newest) entry matching the selectors is used.
    const Json* best_entry = asset_downloader_.assets_entry(name);
    if (!best_entry || !best_entry->contains("class")) {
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
      best_entry = &*match;
    }

    const auto& best_name = json_get<const std::string&>(*best_entry, "name");
    if (best_name != name)
      LOG(TRACE, "Resolved model {} to {}", name, best_name);

    model_dir = asset_downloader_.get_asset(best_name);
  }

  Json config = json_parse_path(model_dir / "model.json");
  auto model_class = json_get<std::string>(config, "class");

  Model::Requirements requirements;
  if (config.contains("requirements"))
    for (const auto& requirement : json_get<std::vector<std::string>>(config, "requirements"))
      requirements.push_back(downloader.get_asset(requirement));

  if (auto model = create_model(model_class, model_dir, std::move(config), std::move(requirements)))
    return model;
  throw LinPipeError("Model {} has an unknown class {}", name, model_class);
}

std::unique_ptr<Model> ModelHub::create_model(std::string_view model_class, const std::filesystem::path& dir,
                                              Json config, Model::Requirements requirements) {
  if (model_class == "TestModel") return std::make_unique<TestModel>(dir, std::move(config), std::move(requirements));
  if (model_class == "TestNoFilesModel") return std::make_unique<TestNoFilesModel>(dir, std::move(config), std::move(requirements));
  return nullptr;
}

} // namespace linpipe
