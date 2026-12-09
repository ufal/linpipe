# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The accuracy of token labels."""

import collections
from collections.abc import Sequence

import linpipe

from ..metric import Metric
from ._common import check_same_tokens, create_view, sum_over_documents


class Accuracy(Metric):
    """The accuracy of token labels, i.e., the fraction of tokens whose system label equals the gold label.

    The compared views must be [linpipe.LabeledTokensView][]s, and the system
    must keep the gold tokenization. The accuracy of a corpus without tokens is 0.
    """
    NAME = ""
    VALUES = ("accuracy",)
    DEFAULT_VALUES = ("accuracy",)
    DEFAULT_SELECTORS = "labeled_tokens"

    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus, selectors: str | None = None,
                 gold_selectors: str | None = None, system_selectors: str | None = None,
                 values: Sequence[str] | None = None) -> dict[str, float]:
        values = self.resolve_values(values)
        gold_selectors, system_selectors = self.resolve_selectors(selectors, gold_selectors, system_selectors)
        counts = sum_over_documents(self, gold, system, lambda gold_document, system_document: self._counts(
            gold_document, system_document, gold_selectors, system_selectors))
        results = {"accuracy": counts["correct"] / counts["total"] if counts["total"] else 0.0}
        return {value: results[value] for value in values}

    def _counts(self, gold: linpipe.Document, system: linpipe.Document,
                gold_selectors: str, system_selectors: str) -> collections.Counter[str]:
        gold_view = create_view(gold, gold_selectors, linpipe.LabeledTokensView)
        system_view = create_view(system, system_selectors, linpipe.LabeledTokensView)
        check_same_tokens(gold_view.tokens_view(), system_view.tokens_view())
        correct = sum(gold_view.label(i) == system_view.label(i) for i in range(gold_view.num_tokens()))
        return collections.Counter(correct=correct, total=gold_view.num_tokens())
