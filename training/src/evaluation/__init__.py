# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Evaluation module."""

from .evaluation import Evaluation
from .evaluation_result import EvaluationResult
from .metric import Metric
from .metrics import METRICS, Accuracy, SpanF1, SpanPrecision, SpanRecall
