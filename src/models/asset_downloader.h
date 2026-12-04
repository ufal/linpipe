// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include <mutex>

#include "common.h"
#include "lib/hash_map.h"
#include "lib/json/json.h"

namespace linpipe {

class AssetDownloader {
 public:
  // The latest format versions of the asset JSONs and the asset index JSONs supported by this LinPipe.
  static constexpr int ASSET_FORMAT_VERSION_LATEST = 1;
  static constexpr int ASSETS_FORMAT_VERSION_LATEST = 1;

  // Online downloader using a user-specific cache directory.
  AssetDownloader(std::string_view assets_json_url, std::string_view family) : assets_json_url_(assets_json_url), family_(family) {}

  // Offline downloader using only the assets already present in the given directory.
  struct Local {};
  AssetDownloader(Local /*local*/, std::filesystem::path dir, std::string_view family)
      : local_(true), family_(family), cache_dir_(std::move(dir)) {}

  // Lazy accessors
  const Json& assets_json();
  const std::filesystem::path& cache_dir();
  bool offline_mode();

  // The index entry of the given asset, or nullptr when the index does not contain it.
  const Json* assets_entry(std::string_view asset_name);

  // Non-commital, offline, non-downloading asset getter
  std::optional<std::filesystem::path> get_downloaded_asset(std::string_view asset_name);

  std::filesystem::path get_asset(std::string_view asset_name);

  // Parse the given asset JSON, checking that its format version is supported.
  Json load_asset_json(const std::filesystem::path& path) const;

 private:
  void download_asset(std::string_view asset_name);
  std::optional<std::filesystem::path> get_downloaded_asset(std::string_view asset_name, std::vector<std::string>& seen_assets);
  std::optional<std::filesystem::path> get_single_downloaded_asset(std::string_view asset_name);
  std::filesystem::path get_asset(std::string_view asset_name, std::vector<std::string>& seen_assets);
  std::filesystem::path get_single_asset(std::string_view asset_name);

  bool local_ = false;
  std::string assets_json_url_;
  std::string family_;  // "model", "lib"

  // Lazily initialized
  std::filesystem::path cache_dir_;
  Json assets_json_;
  HashMap<std::string_view, const Json*> assets_entries_;  // Points into assets_json_
  bool offline_mode_ = false;
  std::once_flag assets_json_once_, cache_dir_once_, offline_mode_once_;
};

} // namespace linpipe
