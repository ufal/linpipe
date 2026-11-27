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
#include "models/test_models/test_model_cache.h"
#include "models/test_models/test_model_no_assets.h"
#include "utils/test_utils.h"

namespace linpipe {

TEST_CASE("ModelHub locates and loads models" * doctest::may_fail(true)) {
  LoggingLevelGuard logging(LoggingLevel::LEVEL_FATAL);
  TempDir dir("linpipe_model_hub_test");
  EnvGuard models_dir("LINPIPE_MODELS_DIR", dir.path());
  EnvGuard offline("LINPIPE_OFFLINE", nullptr);

  ModelHub hub(TestModel::TEST_MODELS_JSON_URL);
  auto model_dir = dir.path() / TestModel::MODEL_NAME;

  // Unmatched selectors need only the model index. Every selector must match: the name
  // as a case-insensitive prefix, languages and operations as any element of their lists.
  for (const auto* name : {"nonexistent", "model", "name=test_model_x", "test_model:language=de",
                           "language=en:operation=other", "test_model:language=en:language=de"})
    CHECK_THROWS_WITH_AS(hub.get_model(name), doctest::Contains("No model matches"), LinPipeError);
  CHECK_THROWS_WITH_AS(hub.get_model("test_model:unknown=key"), doctest::Contains("unknown"), LinPipeError);
  CHECK(!std::filesystem::exists(model_dir));

  {
    // An offline hub sees the index, but cannot download the model.
    EnvGuard offline("LINPIPE_OFFLINE", "1");
    CHECK_THROWS_WITH_AS(ModelHub(TestModel::TEST_MODELS_JSON_URL).get_model("test_model"), doctest::Contains("offline"), LinPipeError);
  }

  // The model downloaded once for all tests; the download itself is performed by a ModelHub.
  copy_test_model(dir.path());

  // Already downloaded: the verbatim name, and selectors with a name prefix, languages, and operations.
  CHECK(hub.get_model(TestModel::MODEL_NAME));
  for (const auto* name : {"test", "test_model", "name=test_model", "language=en", "operation=test_operation",
                           "test_model:language=en", "language=en:operation=test_operation",
                           "name=test:language=en:operation=test_operation"})
    CHECK(hub.get_model(name));

  // The language is any code or name.
  for (const auto* name : {"language=eng", "language=English", "test_model:language=ENGLISH"})
    CHECK(hub.get_model(name));

  {
    // An offline hub finds the downloaded model through selectors too.
    EnvGuard offline("LINPIPE_OFFLINE", "1");
    CHECK(ModelHub(TestModel::TEST_MODELS_JSON_URL).get_model("test_model:language=en"));
  }

  // Loading the model reads its files.
  auto test_model = hub.get_model<TestModel>("test_model");
  CHECK(test_model->dir() == model_dir);
  CHECK(test_model->content() == TestModel::DATA_CONTENT);

  // The model of a different class is rejected.
  CHECK_THROWS_AS(hub.get_model<TestModelNoAssets>("test_model"), LinPipeError);
}

} // namespace linpipe
