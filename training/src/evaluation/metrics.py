# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The available evaluation metrics."""

import abc
import collections
from collections.abc import Callable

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


def _sum_over_documents(metric: Metric, gold: linpipe.Corpus, system: linpipe.Corpus,
                        counts: Callable[[linpipe.Document, linpipe.Document], collections.Counter[str]],
                        ) -> collections.Counter[str]:
    """Sum the counts of all pairs of gold and system documents, reporting the failing document in errors."""
    if len(gold.documents) != len(system.documents):
        raise ValueError(f"The gold corpus has {len(gold.documents)} documents, but the system one {len(system.documents)}")
    total = collections.Counter()
    for index, (gold_document, system_document) in enumerate(zip(gold.documents, system.documents)):
        try:
            total.update(counts(gold_document, system_document))
        except ValueError as error:
            raise ValueError(f"Cannot evaluate '{metric.NAME}' on document {index}: {error}") from error
    return total


class Accuracy(Metric):
    """The accuracy of token labels, i.e., the fraction of tokens whose system label equals the gold label.

    The compared views must be [linpipe.LabeledTokensView][]s, and the system
    must keep the gold tokenization. The accuracy of a corpus without tokens is 0.
    """
    NAME = "accuracy"
    DEFAULT_SELECTORS = "labeled_tokens"

    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus,
                 selectors: str | None = None, system_selectors: str | None = None) -> float:
        selectors, system_selectors = self.resolve_selectors(selectors, system_selectors)
        counts = _sum_over_documents(self, gold, system, lambda gold_document, system_document: self._counts(
            gold_document, system_document, selectors, system_selectors))
        return counts["correct"] / counts["total"] if counts["total"] else 0.0

    def _counts(self, gold: linpipe.Document, system: linpipe.Document,
                selectors: str, system_selectors: str) -> collections.Counter[str]:
        gold_view = _create_view(gold, selectors, linpipe.LabeledTokensView)
        system_view = _create_view(system, system_selectors, linpipe.LabeledTokensView)
        _check_same_tokens(gold_view.tokens_view(), system_view.tokens_view())
        correct = sum(gold_view.label(i) == system_view.label(i) for i in range(gold_view.num_tokens()))
        return collections.Counter(correct=correct, total=gold_view.num_tokens())


class _SpanMetric(Metric, abc.ABC):
    """A base class of span metrics, comparing the multisets of gold and system spans.

    The compared views must be [linpipe.LabeledTokenSpansView][]s, where a span
    matches only if both its tokens and its label are equal, or [linpipe.TokenSpansView][]s
    (or `labeled=False`), where only the tokens of the spans are compared. The
    system must keep the gold tokenization.
    """
    DEFAULT_SELECTORS = "labeled_token_spans"

    def __init__(self, labeled: bool = True) -> None:
        """Create the metric.

        Args:
          labeled: whether the labels of the spans must match, when the views provide them.
        """
        self.labeled = labeled

    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus,
                 selectors: str | None = None, system_selectors: str | None = None) -> float:
        selectors, system_selectors = self.resolve_selectors(selectors, system_selectors)
        counts = _sum_over_documents(self, gold, system, lambda gold_document, system_document: self._counts(
            gold_document, system_document, selectors, system_selectors))
        return self._compute(counts["correct"], counts["gold"], counts["system"])

    @abc.abstractmethod
    def _compute(self, correct: int, gold: int, system: int) -> float:
        """Compute the metric from the number of correct, gold, and system spans in the corpus."""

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

    def __repr__(self) -> str:
        return f"{type(self).__name__}(labeled={self.labeled!r})"

    def _counts(self, gold: linpipe.Document, system: linpipe.Document,
                selectors: str, system_selectors: str) -> collections.Counter[str]:
        gold_tokens, gold_spans = self._spans(gold, selectors)
        system_tokens, system_spans = self._spans(system, system_selectors)
        _check_same_tokens(gold_tokens, system_tokens)
        return collections.Counter(correct=(gold_spans & system_spans).total(), gold=gold_spans.total(), system=system_spans.total())


class SpanPrecision(_SpanMetric):
    """The precision of spans, i.e., the fraction of system spans that are also gold spans; 0 without system spans."""
    NAME = "span_precision"

    def _compute(self, correct: int, gold: int, system: int) -> float:
        return correct / system if system else 0.0


class SpanRecall(_SpanMetric):
    """The recall of spans, i.e., the fraction of gold spans that are also system spans; 0 without gold spans."""
    NAME = "span_recall"

    def _compute(self, correct: int, gold: int, system: int) -> float:
        return correct / gold if gold else 0.0


class SpanF1(_SpanMetric):
    """The F1 score of spans, i.e., the harmonic mean of span precision and recall; 0 without any spans."""
    NAME = "span_f1"

    def _compute(self, correct: int, gold: int, system: int) -> float:
        return 2 * correct / (gold + system) if gold + system else 0.0


METRICS: dict[str, Callable[[], Metric]] = {
    metric.NAME: metric for metric in [Accuracy, SpanPrecision, SpanRecall, SpanF1]
}
"""The metrics available by name, created with their default selectors."""
