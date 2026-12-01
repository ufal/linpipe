// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.
#include "models/model_hub.h"

// All model classes created by ModelHub
#include "models/test_models/test_model.h"
#include "models/test_models/test_no_files_model.h"

namespace linpipe {

std::unique_ptr<Model> ModelHub::create_model(std::string_view model_class, const std::filesystem::path& dir,
                                              Json config, Model::Requirements requirements) {
  if (model_class == "TestModel") return std::make_unique<TestModel>(dir, std::move(config), std::move(requirements));
  if (model_class == "TestNoFilesModel") return std::make_unique<TestNoFilesModel>(dir, std::move(config), std::move(requirements));
  return nullptr;
}

} // namespace linpipe
