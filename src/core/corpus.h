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
#include "core/document.h"

namespace linpipe {

// A corpus of documents, which it keeps alive; it is reference-counted, so it is created by make_ref.
class Corpus : public RefCounted<Corpus> {
 public:
  virtual ~Corpus() = default;

  std::vector<Ref<Document>> documents;

 protected:
  Corpus() = default;
};

} // namespace linpipe
