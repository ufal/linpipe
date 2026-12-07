# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The base class of all evaluation metrics."""

import abc
import collections
from collections.abc import Hashable
from typing import ClassVar

import linpipe


class Metric(abc.ABC):
    """A base class of all evaluation metrics.

    A metric compares the view selected by its selectors in the gold documents with
    the view selected by its system selectors (the same ones by default) in the
    system documents. It first collects additive statistics of every document pair (e.g.,
    the number of correct and all tokens) using [statistics][linpipe.training.evaluation.Metric.statistics],
    sums them over the corpus, and then computes the metric value from the sums
    using [compute][linpipe.training.evaluation.Metric.compute]; the metric is
    therefore micro-averaged over the documents.

    Metrics with equal [statistics_key][linpipe.training.evaluation.Metric.statistics_key]
    collect identical statistics (e.g., span precision, recall, and F1), which
    allows [linpipe.training.evaluation.Evaluation][] to collect them only once.
    """
    NAME: ClassVar[str]
    """The default name of the metric."""
    DEFAULT_SELECTORS: ClassVar[str]
    """The default selectors of the compared views."""

    def __init__(self, selectors: str | None = None, name: str | None = None, system_selectors: str | None = None) -> None:
        """Create the metric.

        Args:
          selectors: the selectors of the compared gold view, passed to [linpipe.Document.create_view][]
            of the gold documents; `DEFAULT_SELECTORS` when `None`.
          name: the name of the metric, used as a key in [linpipe.training.evaluation.EvaluationResult][];
            `NAME` when `None`.
          system_selectors: the selectors of the compared system view, passed to [linpipe.Document.create_view][]
            of the system documents; the gold `selectors` when `None`.
        """
        self.selectors = self.DEFAULT_SELECTORS if selectors is None else selectors
        self.system_selectors = self.selectors if system_selectors is None else system_selectors
        self.name = self.NAME if name is None else name

    @property
    def statistics_key(self) -> Hashable:
        """A key identifying the statistics; metrics with equal keys must collect identical statistics."""
        return (type(self), self.selectors, self.system_selectors)

    @abc.abstractmethod
    def statistics(self, gold: linpipe.Document, system: linpipe.Document) -> collections.Counter[str]:
        """Collect the additive statistics of a single pair of gold and system documents.

        Args:
          gold: the gold document.
          system: the system document.

        Returns:
          the statistics, which are summed over all document pairs.

        Raises:
          ValueError: if the documents cannot be compared, e.g., because of a different tokenization.
          LinPipeError: if a document does not provide the selected view.
        """

    @abc.abstractmethod
    def compute(self, statistics: collections.Counter[str]) -> float:
        """Compute the metric value from the statistics summed over all document pairs.

        Args:
          statistics: the summed statistics.

        Returns:
          the metric value.
        """

    def corpus_statistics(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> collections.Counter[str]:
        """Collect the statistics summed over all pairs of gold and system documents.

        Args:
          gold: the gold corpus.
          system: the system corpus, which must have the same number of documents.

        Returns:
          the summed statistics.

        Raises:
          ValueError: if the corpora have a different number of documents or cannot be compared.
        """
        if len(gold.documents) != len(system.documents):
            raise ValueError(f"The gold corpus has {len(gold.documents)} documents, but the system one {len(system.documents)}")
        statistics = collections.Counter()
        for index, (gold_document, system_document) in enumerate(zip(gold.documents, system.documents)):
            try:
                statistics.update(self.statistics(gold_document, system_document))
            except ValueError as error:
                raise ValueError(f"Cannot evaluate '{self.name}' on document {index}: {error}") from error
        return statistics

    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> float:
        """Evaluate the metric on the given gold and system corpora.

        Args:
          gold: the gold corpus.
          system: the system corpus, which must have the same number of documents.

        Returns:
          the metric value.

        Raises:
          ValueError: if the corpora have a different number of documents or cannot be compared.
        """
        return self.compute(self.corpus_statistics(gold, system))

    def __repr__(self) -> str:
        return f"{type(self).__name__}(selectors={self.selectors!r}, name={self.name!r}, system_selectors={self.system_selectors!r})"
