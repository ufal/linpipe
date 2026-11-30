#!/bin/sh

# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2014-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

set -e

[ -d fast_float_git ] && rm -rf fast_float_git/
git clone --depth=1 --branch=v8.4.0 https://github.com/fastfloat/fast_float fast_float_git

mkdir -p fast_float
(cd fast_float_git && python3 script/amalgamate.py --license MIT) | sed '
  s/^namespace fast_float {/namespace linpipe::fast_float {/
  s/^} \/\/ namespace fast_float$/} \/\/ namespace linpipe::fast_float/
' >fast_float/fast_float.h

rm -rf fast_float_git/
