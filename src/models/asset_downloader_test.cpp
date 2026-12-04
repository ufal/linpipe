// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <fstream>
#include <sstream>

#include "lib/doctest/doctest.h"
#include "models/asset_downloader.h"
#include "models/test_models/test_model.h"
#include "models/test_models/test_model_repo.h"
#include "utils/json_utils.h"
#include "utils/test_utils.h"

namespace linpipe {

namespace {

std::string read_file(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file);
  std::ostringstream content;
  content << file.rdbuf();
  return content.str();
}

} // namespace

TEST_CASE("AssetDownloader cache_dir") {
  TempDir dir;

  SUBCASE("LINPIPE_MODELS_DIR") {
    EnvGuard models_dir("LINPIPE_MODELS_DIR", dir.path());
    CHECK(AssetDownloader(TestModel::TEST_MODELS_JSON_URL, "model").cache_dir() == dir.path());
  }

  SUBCASE("LINPIPE_CACHE_DIR") {
    EnvGuard models_dir("LINPIPE_MODELS_DIR", nullptr);
    EnvGuard cache_dir("LINPIPE_CACHE_DIR", dir.path());
    CHECK(AssetDownloader(TestModel::TEST_MODELS_JSON_URL, "model").cache_dir() == dir.path() / "models");
  }
}

TEST_CASE("AssetDownloader downloads and verifies a model" * doctest::may_fail(true)) {
  LoggingLevelGuard logging(LoggingLevel::LEVEL_FATAL);
  TempDir dir("linpipe_asset_downloader_test");
  EnvGuard models_dir("LINPIPE_MODELS_DIR", dir.path());
  EnvGuard offline("LINPIPE_OFFLINE", nullptr);

  AssetDownloader downloader(TestModel::TEST_MODELS_JSON_URL, "model");
  auto model_dir = dir.path() / TestModel::MODEL_NAME;

  // Download only the model index.
  CHECK(downloader.assets_entry(TestModel::MODEL_NAME));
  CHECK(!downloader.get_downloaded_asset(TestModel::MODEL_NAME));

  {
    // An offline downloader sees the index, but cannot download the model.
    EnvGuard offline("LINPIPE_OFFLINE", "1");
    AssetDownloader offline_downloader(TestModel::TEST_MODELS_JSON_URL, "model");
    CHECK(offline_downloader.assets_entry(TestModel::MODEL_NAME));
    CHECK_THROWS_WITH_AS(offline_downloader.get_asset(TestModel::MODEL_NAME), doctest::Contains("offline"), LinPipeError);
  }

  // Download the model, which must be the one from the test model repository.
  REQUIRE(downloader.get_asset(TestModel::MODEL_NAME) == model_dir);
  CHECK(read_file(model_dir / "model.json") == read_file(test_model_repo() / TestModel::MODEL_NAME / "model.json"));
  CHECK(read_file(model_dir / TestModel::README_FILE) == TestModel::README_CONTENT);
  CHECK(read_file(model_dir / TestModel::DATA_FILE) == TestModel::DATA_CONTENT);
  CHECK(downloader.get_downloaded_asset(TestModel::MODEL_NAME) == model_dir);

  // An appended character is detected by the size check.
  std::ofstream(model_dir / TestModel::README_FILE, std::ios::binary | std::ios::app) << '!';
  CHECK(!downloader.get_downloaded_asset(TestModel::MODEL_NAME));
  {
    EnvGuard offline("LINPIPE_OFFLINE", "1");
    AssetDownloader offline_downloader(TestModel::TEST_MODELS_JSON_URL, "model");
    CHECK_THROWS_WITH_AS(offline_downloader.get_asset(TestModel::MODEL_NAME), doctest::Contains("offline"), LinPipeError);
  }

  // With a wrong SHA-256 in model.json, the re-download of a missing README.md fails.
  auto model_json = read_file(model_dir / "model.json");
  Json damaged_json = Json::parse(model_json);
  for (auto& file : damaged_json["files"])
    if (json_get<const std::string&>(file, "name") == TestModel::README_FILE)
      file["sha256"] = std::string(64, '0');
  std::ofstream(model_dir / "model.json", std::ios::binary) << damaged_json.dump();
  std::filesystem::remove(model_dir / TestModel::README_FILE);
  CHECK_THROWS_WITH_AS(downloader.get_asset(TestModel::MODEL_NAME), doctest::Contains("SHA-256"), LinPipeError);
  CHECK(!std::filesystem::exists(model_dir / TestModel::README_FILE));
}

TEST_CASE("AssetDownloader local uses only the given directory") {
  TempDir dir("linpipe_asset_downloader_test");

  AssetDownloader downloader(AssetDownloader::Local{}, dir.path(), "model");
  auto model_dir = dir.path() / TestModel::MODEL_NAME;
  CHECK(downloader.cache_dir() == dir.path());
  CHECK(downloader.offline_mode());

  // A missing asset is not downloaded.
  CHECK(!downloader.get_downloaded_asset(TestModel::MODEL_NAME));
  CHECK_THROWS_WITH_AS(downloader.get_asset(TestModel::MODEL_NAME), doctest::Contains("offline"), LinPipeError);

  // A present asset is found.
  install_test_model(dir.path());
  CHECK(downloader.get_downloaded_asset(TestModel::MODEL_NAME) == model_dir);
  CHECK(downloader.get_asset(TestModel::MODEL_NAME) == model_dir);
}

TEST_CASE("AssetDownloader indexes and validates the entries") {
  TempDir dir("linpipe_asset_downloader_test");
  install_test_models_json(dir.path());

  {
    AssetDownloader downloader(AssetDownloader::Local{}, dir.path(), "model");
    const auto* entry = downloader.assets_entry(TestModel::MODEL_NAME);
    REQUIRE(entry);
    CHECK(json_get<const std::string&>(*entry, "name") == TestModel::MODEL_NAME);
    CHECK(!downloader.assets_entry("unknown_model"));
  }

  auto models_json = json_parse_path(dir.path() / "models.json");
  auto& entries = json_get_array(models_json, "entries");

  // Unsorted entries are rejected.
  {
    auto unsorted_json = models_json;
    json_get_array(unsorted_json, "entries").front()["timestamp"] = "2000-01-01T00:00:00Z";
    std::ofstream(dir.path() / "models.json", std::ios::binary) << unsorted_json.dump();

    AssetDownloader downloader(AssetDownloader::Local{}, dir.path(), "model");
    CHECK_THROWS_WITH_AS(downloader.assets_json(), doctest::Contains("not sorted"), LinPipeError);
  }

  // Duplicate entry names are rejected.
  Json duplicate = entries.front();
  entries.push_back(std::move(duplicate));
  std::ofstream(dir.path() / "models.json", std::ios::binary) << models_json.dump();

  AssetDownloader downloader(AssetDownloader::Local{}, dir.path(), "model");
  CHECK_THROWS_WITH_AS(downloader.assets_json(), doctest::Contains("duplicate"), LinPipeError);
}

TEST_CASE("AssetDownloader checks the format versions") {
  TempDir dir("linpipe_asset_downloader_test");
  install_test_models_json(dir.path());
  install_test_model(dir.path());
  auto models_json = json_parse_path(dir.path() / "models.json");
  auto model_json = json_parse_path(dir.path() / TestModel::MODEL_NAME / "model.json");

  auto check = [&](const Json* version, const char* error) {
    auto write = [version](Json json, const std::filesystem::path& path) {
      if (version)
        json["format_version"] = *version;
      else
        json.erase("format_version");
      std::ofstream(path, std::ios::binary) << json.dump();
    };
    write(models_json, dir.path() / "models.json");
    AssetDownloader index_downloader(AssetDownloader::Local{}, dir.path(), "model");
    CHECK_THROWS_WITH_AS(index_downloader.assets_json(), doctest::Contains(error), LinPipeError);
    std::ofstream(dir.path() / "models.json", std::ios::binary) << models_json.dump();

    write(model_json, dir.path() / TestModel::MODEL_NAME / "model.json");
    AssetDownloader downloader(AssetDownloader::Local{}, dir.path(), "model");
    CHECK_THROWS_WITH_AS(downloader.get_downloaded_asset(TestModel::MODEL_NAME), doctest::Contains(error), LinPipeError);
    std::ofstream(dir.path() / TestModel::MODEL_NAME / "model.json", std::ios::binary) << model_json.dump();
  };

  check(nullptr, "has no format_version");
  for (const Json& version : {Json(0), Json(-1), Json(1.5), Json("1")}) check(&version, "invalid format_version value");
  for (const Json& version : {Json(2), Json(UINT64_MAX)}) check(&version, "upgrade to a newer version of LinPipe");

  AssetDownloader downloader(AssetDownloader::Local{}, dir.path(), "model");
  CHECK(downloader.assets_entry(TestModel::MODEL_NAME));
  CHECK(downloader.get_downloaded_asset(TestModel::MODEL_NAME) == dir.path() / TestModel::MODEL_NAME);
}

} // namespace linpipe
