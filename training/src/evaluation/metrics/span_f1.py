# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The F1 score of spans."""

import collections
from collections.abc import Sequence

import linpipe

from ..metric import Metric
from ._common import check_same_tokens, create_view, sum_over_documents


class SpanF1(Metric):
    """The F1 score of spans, comparing the multisets of gold and system spans.

    Besides the F1 score (the harmonic mean of precision and recall), the metric can also
    report the precision (the fraction of system spans that are also gold spans) and the
    recall (the fraction of gold spans that are also system spans); all of them are computed
    from a single pass over the corpora, and all of them are 0 when undefined.

    The compared views must be [linpipe.LabeledTokenSpansView][]s, where a span
    matches only if both its tokens and its label are equal, or [linpipe.TokenSpansView][]s
    (or `labeled=False`), where only the tokens of the spans are compared. The
    system must keep the gold tokenization.
    """
    NAME = "span"
    VALUES = ("f1", "precision", "recall")
    DEFAULT_VALUES = ("f1",)
    DEFAULT_SELECTORS = "labeled_token_spans"

    def __init__(self, name: str | None = None, selectors: str | None = None, *, gold_selectors: str | None = None,
                 system_selectors: str | None = None, values: Sequence[str] | None = None, labeled: bool = True) -> None:
        """Create the metric.

        Args:
          name: the name of the metric; a single reported value is keyed by just this name,
            several reported values are prefixed by it. When `None`, the values are prefixed by `NAME`.
          selectors: the selectors of both compared views, used when `gold_selectors` or `system_selectors`
            are `None`; `DEFAULT_SELECTORS` when `None`.
          gold_selectors: the selectors of the compared gold view; `selectors` when `None`.
          system_selectors: the selectors of the compared system view; `selectors` when `None`.
          values: the names of the reported values, a non-empty subset of `VALUES`; `DEFAULT_VALUES` when `None`.
          labeled: whether the labels of the spans must match, when the views provide them.

        Raises:
          ValueError: if no or an unknown value is given.
        """
        super().__init__(name, selectors, gold_selectors=gold_selectors, system_selectors=system_selectors, values=values)
        self.labeled = labeled

    def compute_values(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> dict[str, float]:
        counts = sum_over_documents(self, gold, system, self._counts)
        correct, gold_spans, system_spans = counts["correct"], counts["gold"], counts["system"]
        return {
            "f1": 2 * correct / (gold_spans + system_spans) if gold_spans + system_spans else 0.0,
            "precision": correct / system_spans if system_spans else 0.0,
            "recall": correct / gold_spans if gold_spans else 0.0,
        }

    def _spans(self, document: linpipe.Document, selectors: str) -> tuple[linpipe.TokensView, collections.Counter[tuple[int, int, str]]]:
        view = create_view(document, selectors, linpipe.LabeledTokenSpansView, linpipe.TokenSpansView)
        if isinstance(view, linpipe.LabeledTokenSpansView):
            spans_view, labels = view.token_spans_view(), view if self.labeled else None
        else:
            spans_view, labels = view, None
        spans = collections.Counter()
        for i in range(spans_view.num_spans()):
            span = spans_view.span(i)
            spans[(span.start(), span.end(), labels.label(i) if labels is not None else "")] += 1
        return spans_view.tokens_view(), spans

    def __repr__(self) -> str:
        return f"{super().__repr__()[:-1]}, labeled={self.labeled!r})"

    def _counts(self, gold: linpipe.Document, system: linpipe.Document) -> collections.Counter[str]:
        gold_tokens, gold_spans = self._spans(gold, self.gold_selectors)
        system_tokens, system_spans = self._spans(system, self.system_selectors)
        check_same_tokens(gold_tokens, system_tokens)
        return collections.Counter(correct=(gold_spans & system_spans).total(), gold=gold_spans.total(), system=system_spans.total())
