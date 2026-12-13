// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#define DOCTEST_CONFIG_IMPLEMENT
#include <lib/doctest/doctest.h>

#include "core/document.h"
#include "core/layer.h"
#include "utils/env_utf8.h"

int main(int argc, char* argv[]) {
  // Unless overridden, disable progress logging in tests.
  if (!linpipe::getenv_utf8("LINPIPE_LOG_LEVEL"))
    linpipe::logging_progress = false;

  int result = doctest::Context(argc, argv).run();

  // All layers and documents must have been freed.
  auto layers = linpipe::Layer::live_objects(), documents = linpipe::Document::live_objects();
  if (layers || documents) {
    std::cerr << "The tests leaked " << layers << " layers and " << documents << " documents" << std::endl;
    if (!result) result = 1;
  }

  return result;
}
