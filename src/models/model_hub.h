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
#include "lib/json/json.h"
#include "models/asset_downloader.h"
#include "models/asset_model.h"
#include "models/model.h"
#include "utils/demangled_class_name.h"

namespace linpipe {

class ModelHub {
 public:
  explicit ModelHub(std::string_view models_json_url = {})
      : asset_downloader_(models_json_url.empty() ? default_models_json_url_ : models_json_url, family_) {}

  // Return a model given a name or selectors.
  std::unique_ptr<Model> get_model(std::string_view name);
  template<std::derived_from<Model> T>
  std::unique_ptr<T> get_model(std::string_view name);

  // The model index, loaded lazily.
  const Json& models_json() { return asset_downloader_.assets_json(); }

 private:
  // The class of the model without assets known to the binary by the given model name, or an empty view.
  static std::string_view no_asset_model_class(std::string_view name);

  // Both return nullptr if the class is not known to them.
  static std::unique_ptr<Model> create_no_asset_model(std::string_view model_class);
  static std::unique_ptr<AssetModel> create_asset_model(std::string_view model_class, const std::filesystem::path& dir,
                                                        Json config, AssetModel::Requirements requirements);

  // TODO: Replace with real model repo once created
  static constexpr std::string_view default_models_json_url_ = "https://huggingface.co/ufal/linpipe/resolve/main/models.json";
  static constexpr std::string_view family_ = "model";

  AssetDownloader asset_downloader_;
};

template<std::derived_from<Model> T>
std::unique_ptr<T> ModelHub::get_model(std::string_view name) {
  auto model = get_model(name);
  if (!dynamic_cast<T*>(model.get()))
    throw LinPipeError("Model {} is not a '{}'", name, demangled_class_name(typeid(T)));
  return std::unique_ptr<T>(static_cast<T*>(model.release()));
}

} // namespace linpipe
