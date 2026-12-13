// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "common.h"
#include "core/corpus.h"
#include "layers/plain_text_layer.h"
#include "lib/doctest/doctest.h"

namespace linpipe {

TEST_CASE("Corpus keeps its documents alive") {
  auto corpus = make_ref<Corpus>();
  auto doc = make_ref<Document>();
  doc->add_layer(make_ref<PlainTextLayer>());
  corpus->documents.push_back(doc);
  corpus->documents.push_back(make_ref<Document>());

  doc.reset();
  CHECK(Document::live_objects() == 2);
  CHECK(Layer::live_objects() == 1);

  corpus.reset();
  CHECK(Document::live_objects() == 0);
  CHECK(Layer::live_objects() == 0);
}

} // namespace linpipe
