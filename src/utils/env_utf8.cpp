// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <charconv>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "utils/env_utf8.h"
#include "utils/path_utf8.h"

namespace linpipe {

#ifdef _WIN32
namespace {

std::optional<std::wstring> utf8_to_wide(const char* str) {
  int wstr_len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str, -1, nullptr, 0);
  if (wstr_len <= 0)
    return std::nullopt;

  std::wstring wstr(wstr_len - 1, L'\0');
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str, -1, wstr.data(), wstr_len);
  return wstr;
}

std::optional<std::string> wide_to_utf8(const wchar_t* wstr) {
  int str_len = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wstr, -1, nullptr, 0, nullptr, nullptr);
  if (str_len <= 0)
    return std::nullopt;

  std::string str(str_len - 1, '\0');
  WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wstr, -1, str.data(), str_len, nullptr, nullptr);
  return str;
}

} // namespace
#endif

std::optional<std::string> getenv_utf8(const char* name) {
  if (!name) return std::nullopt;

#ifndef _WIN32
  const auto* value = std::getenv(name);

  if (!value) return std::nullopt;
  return value;

#else
  auto wname = utf8_to_wide(name);
  if (!wname)
    return std::nullopt;

  auto wvalue_len = GetEnvironmentVariableW(wname->c_str(), nullptr, 0);
  if (wvalue_len == 0) return std::nullopt;

  std::wstring wvalue;
  while (true) {
    wvalue.resize(wvalue_len - 1);

    SetLastError(ERROR_SUCCESS);
    auto new_len = GetEnvironmentVariableW(wname->c_str(), wvalue.data(), wvalue_len);
    if (new_len == 0) {
      if (GetLastError() != ERROR_SUCCESS) return std::nullopt;
      return "";
    }

    if (new_len < wvalue_len) {
      wvalue.resize(new_len);
      break;
    }
    wvalue_len = new_len;
  }

  return wide_to_utf8(wvalue.c_str());

#endif
}

std::optional<std::filesystem::path> getenv_utf8_path(const char* name) {
  auto value = getenv_utf8(name);
  if (!value || value->empty()) return std::nullopt;
  return {path_from_utf8(*value)};
}

int getenv_int(const char* name, int default_value) {
  auto value = getenv_utf8(name);
  if (!value) return default_value;

  int result = 0;
  auto [ptr, ec] = std::from_chars(value->data(), value->data() + value->size(), result);
  if (ec != std::errc() || ptr != value->data() + value->size()) {
    LOG(WARN, "Ignoring an invalid value '{}' of {}, using the default {}", *value, name, default_value);
    return default_value;
  }
  return result;
}

bool setenv_utf8(const char* name, const char* value) {
  if (!name || !*name) return false;

#ifndef _WIN32
  return (value ? setenv(name, value, 1) : unsetenv(name)) == 0;

#else
  auto wname = utf8_to_wide(name);
  if (!wname) return false;

  if (!value) return SetEnvironmentVariableW(wname->c_str(), nullptr);

  auto wvalue = utf8_to_wide(value);
  if (!wvalue) return false;
  return SetEnvironmentVariableW(wname->c_str(), wvalue->c_str());

#endif
}

bool setenv_utf8_path(const char* name, const std::filesystem::path& value) {
  return setenv_utf8(name, path_to_utf8(value).c_str());
}

bool unsetenv_utf8(const char* name) {
  if (!name || !*name) return false;

#ifndef _WIN32
  return unsetenv(name) == 0;

#else
  auto wname = utf8_to_wide(name);
  if (!wname) return false;

  return SetEnvironmentVariableW(wname->c_str(), nullptr);
#endif
}

} // namespace linpipe
