// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "layers/plain_text_layer.h"
#include "views/plain_text_view.h"

namespace linpipe {

std::vector<Ref<Layer>> PlainTextView::to_layers() const {
  auto plain_text = make_ref<PlainTextLayer>(layer().name());
  plain_text->set_text(text());
  return {with_layer_metadata(std::move(plain_text))};
}

} // namespace linpipe
