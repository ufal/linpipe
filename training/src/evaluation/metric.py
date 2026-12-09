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
from collections.abc import Sequence
from typing import ClassVar

import linpipe


class Metric(abc.ABC):
    """A base class of all evaluation metrics.

    A metric may compute several values at once (e.g., span F1 together with precision
    and recall); the `values` given to [evaluate][linpipe.training.evaluation.Metric.evaluate]
    select which ones are reported.

    The evaluation is "one-shot": [evaluate][linpipe.training.evaluation.Metric.evaluate]
    is given the complete gold and system corpora, so a metric can be implemented
    either directly in Python, or by an external process consuming the whole corpora.
    """
    NAME: ClassVar[str]
    """The default name of the metric, prefixing its value names in [linpipe.training.evaluation.EvaluationResult][];
    an empty name means no prefix."""
    VALUES: ClassVar[tuple[str, ...]]
    """The names of all values the metric can report."""
    DEFAULT_VALUES: ClassVar[tuple[str, ...]]
    """The names of the values reported by default."""
    DEFAULT_SELECTORS: ClassVar[str]
    """The default selectors of the compared views."""

    @abc.abstractmethod
    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus, selectors: str | None = None,
                 gold_selectors: str | None = None, system_selectors: str | None = None,
                 values: Sequence[str] | None = None) -> dict[str, float]:
        """Evaluate the metric on the given gold and system corpora.

        Args:
          gold: the gold corpus.
          system: the system corpus, whose documents correspond to the gold ones.
          selectors: the selectors of both compared views, used when `gold_selectors` or `system_selectors`
            are `None`; `DEFAULT_SELECTORS` when `None`.
          gold_selectors: the selectors of the compared gold view, passed to [linpipe.Document.create_view][]
            of the gold documents; `selectors` when `None`.
          system_selectors: the selectors of the compared system view, passed to [linpipe.Document.create_view][]
            of the system documents; `selectors` when `None`.
          values: the names of the reported values, a non-empty subset of `VALUES`; `DEFAULT_VALUES` when `None`.

        Returns:
          the reported values keyed by their names, in the order of `values`.

        Raises:
          ValueError: if no or an unknown value is given, the corpora have a different number of documents,
            or they cannot be compared.
          LinPipeError: if a document does not provide the selected view.
        """

    def resolve_selectors(self, selectors: str | None, gold_selectors: str | None,
                          system_selectors: str | None) -> tuple[str, str]:
        """Resolve the gold and system selectors, filling in the defaults described in `evaluate`.

        Args:
          selectors: the selectors of both views, or `None`.
          gold_selectors: the selectors of the gold view, or `None`.
          system_selectors: the selectors of the system view, or `None`.

        Returns:
          the resolved gold and system selectors.
        """
        selectors = self.DEFAULT_SELECTORS if selectors is None else selectors
        return (selectors if gold_selectors is None else gold_selectors,
                selectors if system_selectors is None else system_selectors)

    def resolve_values(self, values: Sequence[str] | None) -> tuple[str, ...]:
        """Resolve and check the names of the reported values, filling in the default described in `evaluate`.

        Args:
          values: the names of the reported values, or `None`.

        Returns:
          the resolved names of the reported values.

        Raises:
          ValueError: if no or an unknown value is given.
        """
        values = self.DEFAULT_VALUES if values is None else tuple(values)
        if not values:
            raise ValueError(f"No values of {type(self).__name__} were given; the available ones are {', '.join(self.VALUES)}")
        if unknown := [value for value in values if value not in self.VALUES]:
            raise ValueError(f"Unknown values {', '.join(unknown)} of {type(self).__name__}; "
                             f"the available ones are {', '.join(self.VALUES)}")
        return values

    def __repr__(self) -> str:
        return f"{type(self).__name__}()"
