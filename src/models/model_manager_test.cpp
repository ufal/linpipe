// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <thread>

#include "lib/doctest/doctest.h"
#include "models/model_manager.h"
#include "models/test_models/test_model.h"
#include "models/test_models/test_model_repo.h"
#include "models/test_models/test_no_files_model.h"
#include "utils/path_utf8.h"
#include "utils/test_utils.h"

namespace linpipe {

namespace {

struct TestModels {
  TempDir dir{"linpipe_model_manager_test"};
  EnvGuard models_dir{"LINPIPE_MODELS_DIR", dir.path()};
  EnvGuard offline{"LINPIPE_OFFLINE", "1"};

  TestModels() {
    install_test_models_json(dir.path());
    install_test_model(dir.path());
    install_test_model(dir.path(), TestNoFilesModel::MODEL_NAME);
  }
};

} // namespace

TEST_CASE("ModelManager shares models by their canonical names") {
  TestModels models;
  ModelManager manager(1, 0, TestModel::TEST_MODELS_JSON_URL);

  auto model = manager.acquire_model<TestModel>("test_model");
  CHECK(model->content() == TestModel::DATA_CONTENT);
  {
    auto [same, alias] = manager.acquire_models<Model, TestModel>(TestModel::MODEL_NAME, "language=en");
    CHECK(same.get() == model.get());
    CHECK(alias.get() == model.get());
  }

  // The model is in use, so no other model can be loaded.
  CHECK_THROWS_WITH_AS(manager.acquire_model("test_no_files"), doctest::Contains("Timed out"), LinPipeError);
  CHECK_THROWS_WITH_AS((manager.acquire_models<Model, Model>("test_model", "test_no_files")), doctest::Contains("Cannot load 2 models"),
                       LinPipeError);

  // Handles can be moved and reset early.
  auto moved = std::move(model);
  CHECK(!model);  // NOLINT(bugprone-use-after-move)
  CHECK(moved);
  moved.reset();
  CHECK(!moved);

  // A model of a different class is not kept in use, so the released model can be unloaded to load another one.
  CHECK_THROWS_WITH_AS(manager.acquire_model<TestNoFilesModel>("test_model"), doctest::Contains("is not a"), LinPipeError);
  auto no_files = manager.acquire_model<TestNoFilesModel>("test_no_files");
  CHECK(no_files->content() == TestNoFilesModel::CONTENT);
}

TEST_CASE("ModelManager unloads the least recently released models") {
  TestModels models;
  ModelManager manager(2, 0, TestModel::TEST_MODELS_JSON_URL);
  auto model_dir = path_to_utf8(models.dir.path() / TestModel::MODEL_NAME);
  {
    auto [no_files, model] = manager.acquire_models<Model, Model>("test_no_files", "test_model");
    no_files.reset();
    model.reset();
  }
  std::filesystem::remove_all(models.dir.path() / TestNoFilesModel::MODEL_NAME);

  // The requested models are not unloaded, even when released least recently.
  {
    auto [no_files, by_dir] = manager.acquire_models<Model, Model>("test_no_files", model_dir);
    no_files.reset();
    by_dir.reset();
  }

  // Otherwise, the least recently released model is unloaded, and here it cannot be reloaded.
  auto model = manager.acquire_model("test_model");
  CHECK_THROWS_WITH_AS(manager.acquire_model("test_no_files"), doctest::Contains("offline"), LinPipeError);

  // The failed loading does not occupy a slot.
  auto by_dir = manager.acquire_model(model_dir);
  CHECK_THROWS_WITH_AS(manager.acquire_model("test_no_files"), doctest::Contains("Timed out"), LinPipeError);
}

TEST_CASE("ModelManager waits for models to be released") {
  TestModels models;
  ModelManager manager(1, 1, TestModel::TEST_MODELS_JSON_URL);

  auto model = manager.acquire_model("test_model");
  std::thread releaser([&model] {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    model.reset();
  });
  auto no_files = manager.acquire_model<TestNoFilesModel>("test_no_files");
  CHECK(no_files->content() == TestNoFilesModel::CONTENT);
  releaser.join();
}

TEST_CASE("ModelManager loads a model only once for concurrent callers") {
  TestModels models;
  ModelManager manager(0, -1, TestModel::TEST_MODELS_JSON_URL);

  std::vector<ModelManager::Handle<>> handles(8);
  std::vector<std::thread> threads;
  threads.reserve(handles.size());
  for (auto& handle : handles)
    threads.emplace_back([&manager, &handle] { handle = manager.acquire_model("test_model"); });
  for (auto& thread : threads)
    thread.join();

  CHECK(std::ranges::all_of(handles, [&handles](const auto& handle) { return handle.get() == handles.front().get(); }));
}

} // namespace linpipe
