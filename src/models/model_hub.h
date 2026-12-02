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
#include "models/model.h"
#include "utils/demangled_class_name.h"

namespace linpipe {

class ModelHub {
 public:
  explicit ModelHub(std::string_view models_json_url = {})
      : asset_downloader_(models_json_url.empty() ? default_models_json_url_ : models_json_url, family_) {}

  // Return the canonical name of a model given by a model directory, a name, or selectors: the normalized
  // absolute path for a model directory, otherwise the name of the newest matching entry of the model index.
  std::string get_canonical_name(std::string_view name);

  // Return a model given by its canonical name.
  std::unique_ptr<Model> get_model(std::string_view canonical_name);
  template<std::derived_from<Model> T>
  std::unique_ptr<T> get_model(std::string_view canonical_name);

  // The model index, loaded lazily.
  const Json& models_json() { return asset_downloader_.assets_json(); }

 private:
  // Create a model of the given class, or return nullptr if the class is unknown. Implemented
  // in model_hub_factory.cpp, which is the only place where all model classes are listed.
  static std::unique_ptr<Model> create_model(std::string_view model_class, const std::filesystem::path& dir,
                                             Json config, Model::Requirements requirements);

  // TODO: Replace with real model repo once created
  static constexpr std::string_view default_models_json_url_ = "https://huggingface.co/ufal/linpipe/resolve/main/models.json";
  static constexpr std::string_view family_ = "model";

  AssetDownloader asset_downloader_;
};

template<std::derived_from<Model> T>
std::unique_ptr<T> ModelHub::get_model(std::string_view canonical_name) {
  auto model = get_model(canonical_name);
  if (!dynamic_cast<T*>(model.get()))
    throw LinPipeError("Model {} is not a '{}'", canonical_name, demangled_class_name(typeid(T)));
  return std::unique_ptr<T>(static_cast<T*>(model.release()));
}

} // namespace linpipe
