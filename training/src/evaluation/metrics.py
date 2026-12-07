# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The available evaluation metrics."""

import collections
from collections.abc import Callable, Hashable

import linpipe

from .metric import Metric


def _check_same_tokens(gold: linpipe.TokensView, system: linpipe.TokensView) -> None:
    """Raise a ValueError unless the gold and system tokens are identical."""
    if gold.num_tokens() != system.num_tokens():
        raise ValueError(f"the gold layer '{gold.layer().name}' has {gold.num_tokens()} tokens, "
                         f"but the system layer '{system.layer().name}' {system.num_tokens()}")
    for i in range(gold.num_tokens()):
        if gold.token(i) != system.token(i):
            raise ValueError(f"the token {i} is '{gold.token(i)}' in the gold layer '{gold.layer().name}', "
                             f"but '{system.token(i)}' in the system layer '{system.layer().name}'")


def _create_view(document: linpipe.Document, selectors: str, *view_types: type) -> linpipe.View:
    """Create the view matching the selectors, checking that it is one of the given types."""
    view = document.create_view(selectors)
    if not isinstance(view, view_types):
        raise ValueError(f"the view selected by '{selectors}' is a '{view.type()}' view, "
                         f"not one of {', '.join(view_type.__name__ for view_type in view_types)}")
    return view


class Accuracy(Metric):
    """The accuracy of token labels, i.e., the fraction of tokens whose system label equals the gold label.

    The compared views must be [linpipe.LabeledTokensView][]s, and the system
    must keep the gold tokenization. The accuracy of a corpus without tokens is 0.
    """
    NAME = "accuracy"
    DEFAULT_SELECTORS = "labeled_tokens"

    def statistics(self, gold: linpipe.Document, system: linpipe.Document) -> collections.Counter[str]:
        gold_view = _create_view(gold, self.selectors, linpipe.LabeledTokensView)
        system_view = _create_view(system, self.system_selectors, linpipe.LabeledTokensView)
        _check_same_tokens(gold_view.tokens_view(), system_view.tokens_view())
        correct = sum(gold_view.label(i) == system_view.label(i) for i in range(gold_view.num_tokens()))
        return collections.Counter(correct=correct, total=gold_view.num_tokens())

    def compute(self, statistics: collections.Counter[str]) -> float:
        return statistics["correct"] / statistics["total"] if statistics["total"] else 0.0


class _SpanMetric(Metric):
    """A base class of span metrics, comparing the multisets of gold and system spans.

    The compared views must be [linpipe.LabeledTokenSpansView][]s, where a span
    matches only if both its tokens and its label are equal, or [linpipe.TokenSpansView][]s
    (or `labeled=False`), where only the tokens of the spans are compared. The
    system must keep the gold tokenization.
    """
    DEFAULT_SELECTORS = "labeled_token_spans"

    def __init__(self, selectors: str | None = None, name: str | None = None, system_selectors: str | None = None,
                 labeled: bool = True) -> None:
        """Create the metric.

        Args:
          selectors: the selectors of the compared gold view; `DEFAULT_SELECTORS` when `None`.
          name: the name of the metric; `NAME` when `None`.
          system_selectors: the selectors of the compared system view; the gold `selectors` when `None`.
          labeled: whether the labels of the spans must match, when the views provide them.
        """
        super().__init__(selectors, name, system_selectors)
        self.labeled = labeled

    @property
    def statistics_key(self) -> Hashable:
        return (_SpanMetric, self.selectors, self.system_selectors, self.labeled)

    def _spans(self, document: linpipe.Document, selectors: str) -> tuple[linpipe.TokensView, collections.Counter[tuple[int, int, str]]]:
        view = _create_view(document, selectors, linpipe.LabeledTokenSpansView, linpipe.TokenSpansView)
        if isinstance(view, linpipe.LabeledTokenSpansView):
            spans_view, labels = view.token_spans_view(), view if self.labeled else None
        else:
            spans_view, labels = view, None
        spans = collections.Counter()
        for i in range(spans_view.num_spans()):
            span = spans_view.span(i)
            spans[(span.start, span.end, labels.label(i) if labels is not None else "")] += 1
        return spans_view.tokens_view(), spans

    def statistics(self, gold: linpipe.Document, system: linpipe.Document) -> collections.Counter[str]:
        gold_tokens, gold_spans = self._spans(gold, self.selectors)
        system_tokens, system_spans = self._spans(system, self.system_selectors)
        _check_same_tokens(gold_tokens, system_tokens)
        return collections.Counter(correct=(gold_spans & system_spans).total(), gold=gold_spans.total(), system=system_spans.total())


class SpanPrecision(_SpanMetric):
    """The precision of spans, i.e., the fraction of system spans that are also gold spans; 0 without system spans."""
    NAME = "span_precision"

    def compute(self, statistics: collections.Counter[str]) -> float:
        return statistics["correct"] / statistics["system"] if statistics["system"] else 0.0


class SpanRecall(_SpanMetric):
    """The recall of spans, i.e., the fraction of gold spans that are also system spans; 0 without gold spans."""
    NAME = "span_recall"

    def compute(self, statistics: collections.Counter[str]) -> float:
        return statistics["correct"] / statistics["gold"] if statistics["gold"] else 0.0


class SpanF1(_SpanMetric):
    """The F1 score of spans, i.e., the harmonic mean of span precision and recall; 0 without any spans."""
    NAME = "span_f1"

    def compute(self, statistics: collections.Counter[str]) -> float:
        total = statistics["gold"] + statistics["system"]
        return 2 * statistics["correct"] / total if total else 0.0


METRICS: dict[str, Callable[[], Metric]] = {
    metric.NAME: metric for metric in [Accuracy, SpanPrecision, SpanRecall, SpanF1]
}
"""The metrics available by name, created with their default selectors."""
