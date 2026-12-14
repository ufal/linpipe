// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <ctime>

#include "utils/timestamp.h"

namespace linpipe {

std::string current_timestamp() {
  std::time_t now = std::time(nullptr);

  std::tm tm{};
#ifdef _WIN32
  gmtime_s(&tm, &now);
#else
  gmtime_r(&now, &tm);
#endif

  std::string timestamp(std::size("2026-01-01T12:00:00Z") - 1, '\0');
  std::strftime(timestamp.data(), timestamp.size() + 1, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return timestamp;
}

} // namespace linpipe
