// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <algorithm>

#include "lib/download.h"
#include "lib/sha256.h"
#include "models/asset_downloader.h"
#include "utils/env_utf8.h"
#include "utils/file_lock.h"
#include "utils/json_utils.h"
#include "utils/path_utf8.h"
#include "utils/str_icase.h"
#include "utils/streams.h"

namespace linpipe {

namespace {

std::optional<std::filesystem::path> system_cache_dir() {
#ifdef WIN32
  auto base = getenv_utf8_path("LOCALAPPDATA");
  if (!base) {
    if (auto profile = getenv_utf8_path("USERPROFILE")) base = *profile / "AppData" / "Local";
  }
#elif defined(__APPLE__)
  std::optional<std::filesystem::path> base;
  if (auto home = getenv_utf8_path("HOME")) base = *home / "Library" / "Caches";
#else
  auto base = getenv_utf8_path("XDG_CACHE_HOME");
  if (!base || base->is_relative()) {
    base.reset();
    if (auto home = getenv_utf8_path("HOME")) base = *home / ".cache";
  }
#endif

  if (base) *base /= "linpipe";
  return base;
}

std::filesystem::path determine_cache_dirname(std::string_view family) {
  std::string family_dirname = fmt::format("{}s", family);  // "model" -> "models", "lib" -> "libs"

  // 1. LINPIPE_<FAMILY>_DIR.
  std::string family_env = "LINPIPE_";
  for (char c : family_dirname)
    family_env += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
  family_env += "_DIR";
  if (auto dir = getenv_utf8_path(family_env.c_str()))
    return *dir;

  // 2. LINPIPE_CACHE_DIR/<family_dirname>.
  if (auto base = getenv_utf8_path("LINPIPE_CACHE_DIR"))
    return *base / path_from_utf8(family_dirname);

  // 3. <system cache dir>/<family_dirname>.
  if (auto base = system_cache_dir())
    return *base / path_from_utf8(family_dirname);

  throw LinPipeError("Cannot determine the cache directory for '{}' assets, please set the {} or LINPIPE_CACHE_DIR environment variable",
                     family_dirname, family_env);
}

std::filesystem::path allow_only_simple_filename(const std::filesystem::path& path, std::source_location location = std::source_location::current()) {
  if (path.empty() || path != path.filename() || path == "." || path == "..")
    throw LinPipeError(location, "Invalid asset file name '{}'", path);
  return path;
}

bool is_downloaded_file(const std::filesystem::path& path, uint64_t size = {}) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec))
    return false;
  if (!size)
    return true;
  auto actual_size = std::filesystem::file_size(path, ec);
  return !ec && actual_size == size;
}

void download_to_file(std::string_view file_url, const std::filesystem::path& path, uint64_t size = {},
                      std::string_view sha256 = {}, std::string_view compression = {}, bool replace = false) {
  // First check, without the lock.
  if (!replace && is_downloaded_file(path, size))
    return;

  // Disallow AUTO compression, throws on invalid compression name.
  auto file_compression = Compression::from_name(compression, false);

  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec)
    throw LinPipeError("Cannot create directory {}: {}", path.parent_path(), ec.message());

  // Lock path.lock.
  auto lock_path = path;
  lock_path += ".lock";
  FileLock lock(lock_path);

  // Second check, under the lock.
  if (!replace) {
    if (is_downloaded_file(path, size))
      return;
    if (std::filesystem::exists(path, ec))
      LOG(WARN, "File {} is not valid, downloading it again", path);
  }

  // Download to path.tmp.
  auto tmp_path = path;
  tmp_path += ".tmp";

  try {
    {
      OutputStream file(tmp_path, std::ios::binary | std::ios::trunc, file_compression, CompressionMode::DECOMPRESS);
      download_url(file_url, file, true);
      file.close();
    }

    // Verify size and checksum, if given.
    if (size) {
      auto actual_size = std::filesystem::file_size(tmp_path, ec);
      if (ec)
        throw LinPipeError("Cannot get size of {}: {}", tmp_path, ec.message());
      if (actual_size != size)
        throw LinPipeError("File {} has size {} instead of {}", file_url, actual_size, size);
    }

    if (!sha256.empty()) {
      auto actual_sha256 = SHA256::hexdigest(tmp_path);
      if (!str_ascii_icase_eq(actual_sha256, sha256))
        throw LinPipeError("File {} has SHA-256 {} instead of {}", file_url, actual_sha256, sha256);
    }

    // Move the file from tmp to target path.
    std::filesystem::rename(tmp_path, path, ec);
    if (ec)
      throw LinPipeError("Cannot rename {} to {}: {}", tmp_path, path, ec.message());
  } catch (...) {
    // On failure, remove path.tmp before unlocking.
    std::error_code remove_ec;
    std::filesystem::remove(tmp_path, remove_ec);
    throw;
  }
  // The lock is released by the FileLock destructor.
}

// Check that the "format_version" of the given JSON is a positive integer at most the given latest format version.
void check_format_version(const Json& json, int latest, std::string_view description, const std::filesystem::path& path) {
  if (!json.is_object() || !json.contains("format_version"))
    throw LinPipeError("The {} {} has no format_version", description, path);
  const Json& version = json["format_version"];
  if (!version.is_number_integer() || (version.is_number_unsigned() ? version.get<uint64_t>() == 0 : version.get<int64_t>() < 1))
    throw LinPipeError("The {} {} has an invalid format_version value {}; the format version must be a positive integer",
                       description, path, version.dump());
  if (version.get<uint64_t>() > static_cast<uint64_t>(latest))
    throw LinPipeError("The {} {} has format_version {}, but this LinPipe supports format versions up to {}; "
                       "please upgrade to a newer version of LinPipe",
                       description, path, version.get<uint64_t>(), latest);
}

} // namespace

Json AssetDownloader::load_asset_json(const std::filesystem::path& path) const {
  auto json = json_parse_path(path);
  check_format_version(json, ASSET_FORMAT_VERSION_LATEST, family_, path);
  return json;
}

void AssetDownloader::download_asset(std::string_view asset_name) {
  auto asset_dir = cache_dir() / path_from_utf8(asset_name);
  auto json_name = path_from_utf8(fmt::format("{}.json", family_));
  auto json_path = asset_dir / json_name;

  // Download the asset JSON.
  if (!is_downloaded_file(json_path)) {
    const auto* entry = assets_entry(asset_name);
    if (!entry)
      throw LinPipeError("Unknown {} {}", family_, asset_name);

    const auto& asset_json_url = json_get<const std::string&>(*entry, "url");
    download_to_file(asset_json_url, json_path);
  }
  auto json = load_asset_json(json_path);

  // Download all files of the asset, if any.
  if (!json.contains("files"))
    return;
  for (auto& file : json_get_array(json, "files")) {
    auto url = json_extract<std::string>(file, "url");
    auto file_path = asset_dir / allow_only_simple_filename(json_extract<std::filesystem::path>(file, "name"));
    auto size = json_extract<uint64_t>(file, "size");
    auto sha256 = json_extract<std::string>(file, "sha256");
    auto compression = file.contains("compression") ? json_extract<std::string>(file, "compression") : std::string();

    download_to_file(url, file_path, size, sha256, compression);
  }
}

const Json& AssetDownloader::assets_json() {
  std::call_once(assets_json_once_, [this] {
    auto path = cache_dir() / path_from_utf8(fmt::format("{}s.json", family_));
    // The index is the only mutable file, so it is always refreshed when online.
    if (!offline_mode())
      download_to_file(assets_json_url_, path, {}, {}, {}, true);
    assets_json_ = json_parse_path(path);
    check_format_version(assets_json_, ASSETS_FORMAT_VERSION_LATEST, fmt::format("{} index", family_), path);

    // The entries must have unique names and be sorted from the newest to the oldest.
    assets_entries_.clear();
    const std::string* previous_timestamp = nullptr;
    for (const auto& entry : json_get_array(assets_json_, "entries")) {
      const auto& name = json_get<const std::string&>(entry, "name");
      if (!assets_entries_.try_emplace(name, &entry).second)
        throw LinPipeError("The {} index {} contains a duplicate entry {}", family_, path, name);

      const auto& timestamp = json_get<const std::string&>(entry, "timestamp");
      if (previous_timestamp && *previous_timestamp < timestamp)
        throw LinPipeError("The {} index {} is not sorted from the newest, entry {} is out of order", family_, path, name);
      previous_timestamp = &timestamp;
    }
  });
  return assets_json_;
}

const Json* AssetDownloader::assets_entry(std::string_view asset_name) {
  assets_json();
  auto it = assets_entries_.find(asset_name);
  return it != assets_entries_.end() ? it->second : nullptr;
}

const std::filesystem::path& AssetDownloader::cache_dir() {
  if (local_)
    return cache_dir_;

  std::call_once(cache_dir_once_, [this] {
    cache_dir_ = determine_cache_dirname(family_);
  });
  return cache_dir_;
}

bool AssetDownloader::offline_mode() {
  if (local_)
    return true;

  std::call_once(offline_mode_once_, [this] {
    auto value = getenv_utf8("LINPIPE_OFFLINE");
    offline_mode_ = value && !value->empty() && *value != "0";
  });
  return offline_mode_;
}

std::optional<std::filesystem::path> AssetDownloader::get_downloaded_asset(std::string_view asset_name) {
  std::vector<std::string> seen_assets;
  return get_downloaded_asset(asset_name, seen_assets);
}

std::optional<std::filesystem::path> AssetDownloader::get_downloaded_asset(std::string_view asset_name, std::vector<std::string>& seen_assets) {
  if (std::ranges::find(seen_assets, asset_name) != seen_assets.end())
    return cache_dir() / path_from_utf8(asset_name);
  seen_assets.emplace_back(asset_name);

  auto asset_dir = get_single_downloaded_asset(asset_name);
  if (!asset_dir)
    return std::nullopt;

  auto json_path = *asset_dir / path_from_utf8(fmt::format("{}.json", family_));
  auto json = load_asset_json(json_path);
  if (json.contains("requirements"))
    for (const auto& requirement : json_extract<std::vector<std::string>>(json, "requirements"))
      if (!get_downloaded_asset(requirement, seen_assets))
        return std::nullopt;
  return asset_dir;
}

// Lock-free: every file is published atomically, so an asset is complete exactly when
// its JSON and all files listed in it exist. A missing file is a normal state (the asset
// is not downloaded, or is being downloaded); a size mismatch indicates damage.
std::optional<std::filesystem::path> AssetDownloader::get_single_downloaded_asset(std::string_view asset_name) {
  auto asset_dir = cache_dir() / path_from_utf8(asset_name);
  auto json_name = path_from_utf8(fmt::format("{}.json", family_));
  auto json_path = asset_dir / json_name;
  if (!is_downloaded_file(json_path))
    return std::nullopt;

  auto json = load_asset_json(json_path);
  if (!json.contains("files"))
    return asset_dir;
  for (auto& file : json_get_array(json, "files")) {
    auto file_name = allow_only_simple_filename(json_extract<std::filesystem::path>(file, "name"));
    auto file_path = asset_dir / file_name;

    std::error_code ec;
    if (!std::filesystem::is_regular_file(file_path, ec))
      return std::nullopt;

    auto expected_size = json_extract<uint64_t>(file, "size");
    auto actual_size = std::filesystem::file_size(file_path, ec);
    if (ec) {
      LOG(ERROR, "Cannot get size of file {} of asset {}", file_name, asset_name);
      return std::nullopt;
    }
    if (actual_size != expected_size) {
      LOG(ERROR, "File {} of asset {} has size {} instead of {}", file_name, asset_name, actual_size, expected_size);
      return std::nullopt;
    }
  }

  return asset_dir;
}

std::filesystem::path AssetDownloader::get_asset(std::string_view asset_name) {
  std::vector<std::string> seen_assets;
  return get_asset(asset_name, seen_assets);
}

std::filesystem::path AssetDownloader::get_asset(std::string_view asset_name, std::vector<std::string>& seen_assets) {
  if (std::ranges::find(seen_assets, asset_name) != seen_assets.end())
    return cache_dir() / path_from_utf8(asset_name);
  seen_assets.emplace_back(asset_name);

  auto asset_dir = get_single_asset(asset_name);

  auto json_path = asset_dir / path_from_utf8(fmt::format("{}.json", family_));
  auto json = load_asset_json(json_path);
  if (json.contains("requirements"))
    for (const auto& requirement : json_extract<std::vector<std::string>>(json, "requirements"))
      get_asset(requirement, seen_assets);
  return asset_dir;
}

std::filesystem::path AssetDownloader::get_single_asset(std::string_view asset_name) {
  if (auto path = get_single_downloaded_asset(asset_name); path)
    return path.value();

  if (offline_mode())
    throw LinPipeError("Cannot download missing asset in offline mode: {}", asset_name);

  download_asset(asset_name);

  if (auto path = get_single_downloaded_asset(asset_name); path)
    return path.value();

  throw LinPipeError("The downloaded {} {} in {} is not valid", family_, asset_name, cache_dir() / path_from_utf8(asset_name));
}

} // namespace linpipe
