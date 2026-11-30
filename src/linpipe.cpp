// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.
#include "operations/main.h"

int main(int argc, char* argv[]) {
  std::iostream::sync_with_stdio(false);

  std::vector<std::string_view> args(argv + 1, argv + argc);
  return linpipe::main(args);
}
