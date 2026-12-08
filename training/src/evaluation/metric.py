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
from typing import ClassVar

import linpipe


class Metric(abc.ABC):
    """A base class of all evaluation metrics.

    The evaluation is "one-shot": [evaluate][linpipe.training.evaluation.Metric.evaluate]
    is given the complete gold and system corpora, so a metric can be implemented
    either directly in Python, or by an external process consuming the whole corpora.
    """
    NAME: ClassVar[str]
    """The default name of the metric, used as a key in [linpipe.training.evaluation.EvaluationResult][]."""
    DEFAULT_SELECTORS: ClassVar[str]
    """The default selectors of the compared views."""

    @abc.abstractmethod
    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus,
                 selectors: str | None = None, system_selectors: str | None = None) -> float:
        """Evaluate the metric on the given gold and system corpora.

        Args:
          gold: the gold corpus.
          system: the system corpus, whose documents correspond to the gold ones.
          selectors: the selectors of the compared gold view, passed to [linpipe.Document.create_view][]
            of the gold documents; `DEFAULT_SELECTORS` when `None`.
          system_selectors: the selectors of the compared system view, passed to [linpipe.Document.create_view][]
            of the system documents; the gold `selectors` when `None`.

        Returns:
          the metric value.

        Raises:
          ValueError: if the corpora have a different number of documents or cannot be compared.
          LinPipeError: if a document does not provide the selected view.
        """

    def resolve_selectors(self, selectors: str | None, system_selectors: str | None) -> tuple[str, str]:
        """Resolve the gold and system selectors, filling in the defaults described in `evaluate`.

        Args:
          selectors: the selectors of the gold view, or `None`.
          system_selectors: the selectors of the system view, or `None`.

        Returns:
          the resolved gold and system selectors.
        """
        selectors = self.DEFAULT_SELECTORS if selectors is None else selectors
        return selectors, selectors if system_selectors is None else system_selectors

    def __repr__(self) -> str:
        return f"{type(self).__name__}()"
