# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The available evaluation metrics, each implemented in its own module."""

from collections.abc import Callable

from ..metric import Metric
from .accuracy import Accuracy
from .span_f1 import SpanF1

METRICS: dict[str, Callable[[], Metric]] = {
    "accuracy": Accuracy,
    "span_f1": SpanF1,
}
"""The metrics available by name, created with their default options."""
