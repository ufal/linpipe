# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

"""The `linpipe` command-line tool, running LinPipe with the command-line arguments."""

import signal
import sys

from . import Strings, main as linpipe_main


def main() -> int:
    # Python ignores SIGPIPE and handles SIGINT only between bytecodes; restore
    # the default handlers so that a closed pipe or Ctrl+C terminate LinPipe
    # immediately, like the native executable.
    signal.signal(signal.SIGINT, signal.SIG_DFL)
    if hasattr(signal, "SIGPIPE"):
        signal.signal(signal.SIGPIPE, signal.SIG_DFL)
    return linpipe_main(Strings(sys.argv[1:]))


if __name__ == "__main__":
    sys.exit(main())
