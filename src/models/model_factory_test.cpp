// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <fstream>

#include "lib/doctest/doctest.h"
#include "models/model_factory.h"
#include "models/test_models/test_model.h"
#include "models/test_models/test_model_no_assets.h"
#include "utils/json_utils.h"
#include "utils/test_utils.h"

namespace linpipe {

TEST_CASE("create_model creates a model with assets from its dir and config") {
  LoggingLevelGuard logging(LoggingLevel::LEVEL_FATAL);
  TempDir dir("linpipe_model_factory_test");
  auto model_dir = dir.path() / TestModel::MODEL_NAME;
  std::filesystem::create_directory(model_dir);
  {
    std::ofstream file(model_dir / TestModel::DATA_FILE, std::ios::binary);
    file << TestModel::DATA_CONTENT;
  }

  Json config = {{"key", "value"}};
  auto model = create_model("TestModel", model_dir, std::move(config), {}, TestModel::MODEL_NAME);
  auto* test_model = dynamic_cast<TestModel*>(model.get());
  REQUIRE(test_model);
  CHECK(test_model->dir() == model_dir);
  CHECK(json_get<const std::string&>(test_model->config(), "key") == "value");
  CHECK(test_model->content() == TestModel::DATA_CONTENT);
  CHECK(test_model->requirements().empty());
}

TEST_CASE("create_model passes the requirement directories to the model") {
  LoggingLevelGuard logging(LoggingLevel::LEVEL_FATAL);
  TempDir dir("linpipe_model_factory_test");
  auto model_dir = dir.path() / TestModel::MODEL_NAME;
  std::filesystem::create_directory(model_dir);
  {
    std::ofstream file(model_dir / TestModel::DATA_FILE, std::ios::binary);
    file << TestModel::DATA_CONTENT;
  }

  auto model = create_model("TestModel", model_dir, {}, {{"some_lib", dir.path() / "some_lib"}});
  REQUIRE(model->requirements().size() == 1);
  CHECK(model->requirement("some_lib") == dir.path() / "some_lib");
  CHECK_THROWS_WITH_AS(model->requirement("other_lib"), doctest::Contains("other_lib is not available"), LinPipeError);
}

TEST_CASE("create_model creates a model without assets by class name alone") {
  LoggingLevelGuard logging(LoggingLevel::LEVEL_FATAL);

  auto model = create_model("TestModelNoAssets");
  auto* test_model = dynamic_cast<TestModelNoAssets*>(model.get());
  REQUIRE(test_model);
  CHECK(test_model->dir().empty());
  CHECK(test_model->config().is_null());
  CHECK(test_model->content() == TestModelNoAssets::CONTENT);
}

TEST_CASE("create_model rejects an unknown class") {
  CHECK_THROWS_WITH_AS(create_model("NonexistentModel"), doctest::Contains("the class is unknown"), LinPipeError);
  CHECK_THROWS_WITH_AS(create_model("NonexistentModel", {}, {}, {}, "my_model"),
                       doctest::Contains("Model my_model of class NonexistentModel"), LinPipeError);
}

} // namespace linpipe
