// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include "common.h"
#include "lib/json/json.h"
#include "models/model.h"

namespace linpipe {

class TestNoFilesModel : public Model {
 public:
  static constexpr std::string_view MODEL_NAME = "test_no_files_model-261005";
  static constexpr std::string_view CONTENT = "TestNoFilesModel content";

  TestNoFilesModel(std::filesystem::path dir, Json config, Requirements requirements = {});

  const std::string& content() const { return content_; }

 private:
  std::string content_;
};

} // namespace linpipe
