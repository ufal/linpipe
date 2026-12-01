// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "models/test_models/test_no_files_model.h"

namespace linpipe {

TestNoFilesModel::TestNoFilesModel(std::filesystem::path dir, Json config, Requirements requirements)
    : Model(std::move(dir), std::move(config), std::move(requirements)), content_(CONTENT) {
  LOG(TRACE, "TestNoFilesModel loaded from {}: {}", this->dir(), content_);
}

} // namespace linpipe
