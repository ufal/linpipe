// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <fstream>

#include "common.h"
#include "models/test_models/test_model.h"
#include "utils/json_utils.h"
#include "utils/path_utf8.h"
#include "utils/streams.h"

namespace linpipe {

// The test model repository, relative to the src directory, in which the tests are run.
inline const std::filesystem::path& test_model_repo() {
  static const std::filesystem::path repo = "models/test_models/test_model_repo";
  if (!std::filesystem::is_directory(repo))
    throw LinPipeError("The test model repository {} does not exist, the tests must be run in the src directory", repo);
  return repo;
}

// Installs the test model index to the models directory, as an AssetDownloader would download it.
inline void install_test_models_json(const std::filesystem::path& models_dir) {
  std::filesystem::create_directories(models_dir);
  std::filesystem::copy_file(test_model_repo() / "models.json", models_dir / "models.json");
}

// Installs the test model to models_dir/name, as an AssetDownloader would download it.
inline void install_test_model(const std::filesystem::path& models_dir, std::string_view name = TestModel::MODEL_NAME) {
  auto source = test_model_repo() / path_from_utf8(name);
  auto target = models_dir / path_from_utf8(name);
  std::filesystem::create_directories(target);
  std::filesystem::copy_file(source / "model.json", target / "model.json");

  // The repository file is the last component of its URL, decompressed when needed.
  auto model_json = json_parse_path(source / "model.json");
  if (!model_json.contains("files"))
    return;
  for (const auto& file : json_get_array(model_json, "files")) {
    const auto& url = json_get<const std::string&>(file, "url");
    auto compression = file.contains("compression") ? json_get<std::string>(file, "compression") : std::string();
    InputStream input(source / path_from_utf8(url.substr(url.rfind('/') + 1)), std::ios::binary,
                      Compression::from_name(compression, false));
    std::ofstream output(target / path_from_utf8(json_get<const std::string&>(file, "name")), std::ios::binary);
    output << input.rdbuf();
  }
}

} // namespace linpipe
