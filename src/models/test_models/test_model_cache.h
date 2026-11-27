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
#include "models/model_hub.h"
#include "models/test_models/test_model.h"
#include "utils/test_utils.h"

namespace linpipe {

// Copies the test model to the given directory. The model is downloaded by
// a ModelHub only once per process not to download it repeatedly in tests.
inline void copy_test_model(const std::filesystem::path& models_dir) {
  static TempDir cache_dir("linpipe_test_model_cache");
  static std::once_flag downloaded;
  std::call_once(downloaded, [] {
    EnvGuard cache_models_dir("LINPIPE_MODELS_DIR", cache_dir.path());
    EnvGuard offline("LINPIPE_OFFLINE", nullptr);
    ModelHub(TestModel::TEST_MODELS_JSON_URL).get_model(TestModel::MODEL_NAME);
  });

  std::filesystem::copy(cache_dir.path() / TestModel::MODEL_NAME, models_dir / TestModel::MODEL_NAME, std::filesystem::copy_options::recursive);
}

} // namespace linpipe
