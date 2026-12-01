// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "lib/doctest/doctest.h"
#include "models/model_hub.h"
#include "models/test_models/test_model.h"
#include "models/test_models/test_model_repo.h"
#include "models/test_models/test_no_files_model.h"
#include "utils/path_utf8.h"
#include "utils/test_utils.h"

namespace linpipe {

TEST_CASE("ModelHub locates and loads models") {
  TempDir dir("linpipe_model_hub_test");
  EnvGuard models_dir("LINPIPE_MODELS_DIR", dir.path());
  EnvGuard offline("LINPIPE_OFFLINE", "1");

  // Offline, the hub uses the installed model index and models.
  install_test_models_json(dir.path());
  ModelHub hub(TestModel::TEST_MODELS_JSON_URL);
  auto model_dir = dir.path() / TestModel::MODEL_NAME;
  CHECK(json_get_array(hub.models_json(), "entries").size() == 2);

  // Unmatched selectors need only the model index. Every selector must match: the name
  // as a case-insensitive prefix, operations and languages as any element of their lists.
  for (const auto* name : {"nonexistent", "model", "name=test_model_x", "test_model:language=de",
                           "operation=other:language=en", "test_model:language=en:language=de"})
    CHECK_THROWS_WITH_AS(hub.get_model(name), doctest::Contains("No model matches"), LinPipeError);
  CHECK_THROWS_WITH_AS(hub.get_model("test_model:unknown=key"), doctest::Contains("unknown"), LinPipeError);
  CHECK(!std::filesystem::exists(model_dir));

  // A model which is not installed cannot be downloaded offline.
  CHECK_THROWS_WITH_AS(hub.get_model("test_model"), doctest::Contains("offline"), LinPipeError);

  install_test_model(dir.path());

  // Already downloaded: the verbatim name, and selectors with a name prefix, operations, and languages.
  CHECK(hub.get_model(TestModel::MODEL_NAME));
  for (const auto* name : {"test", "test_model", "name=test_model", "operation=test_operation", "language=en",
                           "test_model:language=en", "operation=test_operation:language=en",
                           "name=test:operation=test_operation:language=en"})
    CHECK(hub.get_model(name));

  // The language is any code or name.
  for (const auto* name : {"language=eng", "language=English", "test_model:language=ENGLISH"})
    CHECK(hub.get_model(name));

  // Loading the model reads its files.
  auto test_model = hub.get_model<TestModel>("test_model");
  CHECK(test_model->dir() == model_dir);
  CHECK(test_model->content() == TestModel::DATA_CONTENT);

  // The model of a different class is rejected.
  CHECK_THROWS_AS(hub.get_model<TestNoFilesModel>("test_model"), LinPipeError);

  // A model without files still needs its model.json to be downloaded.
  CHECK_THROWS_WITH_AS(hub.get_model("test_no_files"), doctest::Contains("offline"), LinPipeError);

  install_test_model(dir.path(), TestNoFilesModel::MODEL_NAME);
  for (const auto* name : {"test_no_files", "operation=test_no_files_operation", "language=de", "language=German"}) {
    auto model = hub.get_model<TestNoFilesModel>(name);
    CHECK(model->dir() == dir.path() / TestNoFilesModel::MODEL_NAME);
    CHECK(model->content() == TestNoFilesModel::CONTENT);
  }
}

} // namespace linpipe
