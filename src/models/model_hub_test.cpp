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
  // A selector with a key missing in the entry does not match.
  for (const auto* name : {"nonexistent", "model", "name=test_model_x", "test_model:language=de", "operation=other:language=en",
                           "test_model:language=en:language=de", "test_model:unknown=key"})
    CHECK_THROWS_WITH_AS(hub.get_canonical_name(name), doctest::Contains("No model matches"), LinPipeError);

  // The verbatim name, and selectors with a name prefix, operations, and languages; the language is any code or name.
  for (const auto* name : {"test_model-en-261005", "test", "test_model", "name=test_model", "operation=test_operation",
                           "language=en", "test_model:language=en", "operation=test_operation:language=en",
                           "name=test:operation=test_operation:language=en", "language=eng", "language=English",
                           "test_model:language=ENGLISH"})
    CHECK(hub.get_canonical_name(name) == TestModel::MODEL_NAME);
  CHECK(!std::filesystem::exists(model_dir));

  // Only canonical names are accepted when loading models.
  CHECK_THROWS_WITH_AS(hub.get_model("test_model"), doctest::Contains("Cannot find model with canonical name"), LinPipeError);

  // A model which is not installed cannot be downloaded offline.
  CHECK_THROWS_WITH_AS(hub.get_model(TestModel::MODEL_NAME), doctest::Contains("offline"), LinPipeError);

  install_test_model(dir.path());

  // Loading the model reads its files.
  auto test_model = hub.get_model<TestModel>(TestModel::MODEL_NAME);
  CHECK(test_model->dir() == model_dir);
  CHECK(test_model->content() == TestModel::DATA_CONTENT);

  // The model of a different class is rejected.
  CHECK_THROWS_AS(hub.get_model<TestNoFilesModel>(TestModel::MODEL_NAME), LinPipeError);

  // A model directory is canonically given by its normalized absolute path.
  auto model_dir_name = path_to_utf8(model_dir);
  for (const auto& name : {model_dir_name, model_dir_name + "/", path_to_utf8(model_dir / ".." / TestModel::MODEL_NAME)})
    CHECK(hub.get_canonical_name(name) == model_dir_name);
  CHECK(hub.get_model<TestModel>(model_dir_name)->content() == TestModel::DATA_CONTENT);

  // A model without files still needs its model.json to be downloaded.
  CHECK(hub.get_canonical_name("test_no_files") == TestNoFilesModel::MODEL_NAME);
  CHECK_THROWS_WITH_AS(hub.get_model(TestNoFilesModel::MODEL_NAME), doctest::Contains("offline"), LinPipeError);

  install_test_model(dir.path(), TestNoFilesModel::MODEL_NAME);
  for (const auto* name : {"test_no_files", "operation=test_no_files_operation", "language=de", "language=German"}) {
    auto model = hub.get_model<TestNoFilesModel>(hub.get_canonical_name(name));
    CHECK(model->dir() == dir.path() / TestNoFilesModel::MODEL_NAME);
    CHECK(model->content() == TestNoFilesModel::CONTENT);
  }
}

TEST_CASE("ModelHub matches string and list-of-strings keys") {
  TempDir dir("linpipe_model_hub_test");
  EnvGuard models_dir("LINPIPE_MODELS_DIR", dir.path());
  EnvGuard offline("LINPIPE_OFFLINE", "1");

  // Additional keys of the test model entry: a string, a list of strings, and values of other types.
  install_test_models_json(dir.path());
  auto models_json = json_parse_path(dir.path() / "models.json");
  auto& entry = json_get_array(models_json, "entries").front();
  REQUIRE(json_get<const std::string&>(entry, "name") == TestModel::MODEL_NAME);
  entry["domain"] = "news";
  entry["tagsets"] = Json{"upos", "xpos"};
  entry["genre"] = Json{"fiction"};
  entry["sizes"] = Json{"base", 42};
  entry["year"] = 2026;
  std::ofstream(dir.path() / "models.json", std::ios::binary) << models_json.dump();
  ModelHub hub(TestModel::TEST_MODELS_JSON_URL);

  // A string value is matched by its key, a list of strings by its key without the trailing "s".
  for (const auto* name : {"domain=news", "domain=NEWS", "tagset=upos", "tagset=xpos", "class=TestModel", "test:domain=news:tagset=upos"})
    CHECK(hub.get_canonical_name(name) == TestModel::MODEL_NAME);

  // No prefix matching, no list for the key itself, no string for the key with "s", and no other types.
  for (const auto* name : {"domain=new", "tagsets=upos", "genre=fiction", "domains=news", "size=base", "year=2026", "tagset=ud"})
    CHECK_THROWS_WITH_AS(hub.get_canonical_name(name), doctest::Contains("No model matches"), LinPipeError);
}

} // namespace linpipe
