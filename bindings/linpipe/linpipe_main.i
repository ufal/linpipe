// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.
%{
#include <cstdio>

#include "operations/main.h"

// A language-specific interface file may define LINPIPE_MAIN_FLUSH_CALLER()
// flushing the buffered output of the caller, so that it precedes the output of main.
#ifndef LINPIPE_MAIN_FLUSH_CALLER
#define LINPIPE_MAIN_FLUSH_CALLER()
#endif

// The output is flushed, so that it precedes any later output of the caller.
static int linpipe_main(const std::vector<std::string>& args) {
  LINPIPE_MAIN_FLUSH_CALLER();
  std::vector<std::string_view> arg_views(args.begin(), args.end());
  int exit_code = linpipe::main(arg_views);
  std::cout.flush();
  std::cerr.flush();
  std::fflush(stdout);
  std::fflush(stderr);
  return exit_code;
}
%}

%rename(main) linpipe_main;
/**
 Run LinPipe with the given command-line arguments, like the `linpipe` executable.

 The help and version are written to the standard output and the errors to the
 standard error, both directly by the C++ runtime, bypassing [sys.stdout][] and
 [sys.stderr][].

 Args:
   args: the command-line arguments, without the program name.

 Returns:
   the exit code: 0 on success, 1 on a runtime failure, 2 on invalid arguments.*/
int linpipe_main(const std::vector<std::string>& args);
