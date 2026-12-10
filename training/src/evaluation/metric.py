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

    A metric is configured once by its constructor (its name, the compared views,
    and the reported values) and can then [evaluate][linpipe.training.evaluation.Metric.evaluate]
    any number of gold and system corpora, e.g., at every evaluation during training.

    A metric may compute several values at once (e.g., span F1 together with precision
    and recall); the `values` given to the constructor select which ones are reported.
    Every reported value `v` is keyed by `name_v`, or just `v` for an empty name.

    The evaluation is "one-shot": the complete gold and system corpora are given to
    [compute_values][linpipe.training.evaluation.Metric.compute_values], so a metric can
    be implemented either directly in Python, or by an external process consuming the whole corpora.
    """
    NAME: ClassVar[str]
    """The default name of the metric, prefixing its value names; an empty name means no prefix."""
    VALUES: ClassVar[tuple[str, ...]]
    """The names of all values the metric can report."""
    DEFAULT_VALUES: ClassVar[tuple[str, ...]]
    """The names of the values reported by default."""
    DEFAULT_SELECTORS: ClassVar[str]
    """The default selectors of the compared views."""

    def __init__(self, name: str | None = None, selectors: str | None = None, *, gold_selectors: str | None = None,
                 system_selectors: str | None = None, values: Sequence[str] | None = None) -> None:
        """Create the metric.

        Only `name` and `selectors` can be passed positionally; the selectors of a single side
        (`gold_selectors` or `system_selectors`) and the `values` must be passed by keyword.

        Args:
          name: the name of the metric, prefixing the names of its values; `NAME` when `None`.
          selectors: the selectors of both compared views, used when `gold_selectors` or `system_selectors`
            are `None`; `DEFAULT_SELECTORS` when `None`.
          gold_selectors: the selectors of the compared gold view, passed to [linpipe.Document.create_view][]
            of the gold documents; `selectors` when `None`.
          system_selectors: the selectors of the compared system view, passed to [linpipe.Document.create_view][]
            of the system documents; `selectors` when `None`.
          values: the names of the reported values, a non-empty subset of `VALUES`; `DEFAULT_VALUES` when `None`.

        Raises:
          ValueError: if no or an unknown value is given.
        """
        self.name = self.NAME if name is None else name
        self.selectors = self.DEFAULT_SELECTORS if selectors is None else selectors
        self.gold_selectors = self.selectors if gold_selectors is None else gold_selectors
        self.system_selectors = self.selectors if system_selectors is None else system_selectors

        self.values = self.DEFAULT_VALUES if values is None else tuple(values)
        if not self.values:
            raise ValueError(f"No values of {type(self).__name__} were given; the available ones are {', '.join(self.VALUES)}")
        if unknown := [value for value in self.values if value not in self.VALUES]:
            raise ValueError(f"Unknown values {', '.join(unknown)} of {type(self).__name__}; "
                             f"the available ones are {', '.join(self.VALUES)}")

    @property
    def value_names(self) -> list[str]:
        """The names of the reported values, i.e., the `values` prefixed by the metric name."""
        return [f"{self.name}_{value}" if self.name else value for value in self.values]

    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> dict[str, float]:
        """Evaluate the metric on the given gold and system corpora.

        Args:
          gold: the gold corpus.
          system: the system corpus, whose documents correspond to the gold ones.

        Returns:
          the reported values keyed by their [value_names][linpipe.training.evaluation.Metric.value_names].

        Raises:
          ValueError: if the corpora have a different number of documents or cannot be compared.
          LinPipeError: if a document does not provide the selected view.
        """
        if len(gold.documents) != len(system.documents):
            raise ValueError(f"The gold corpus has {len(gold.documents)} documents, but the system one {len(system.documents)}")
        results = self.compute_values(gold, system)
        if missing := [value for value in self.values if value not in results]:
            raise ValueError(f"{type(self).__name__} did not compute the values {', '.join(missing)}")
        return {name: results[value] for name, value in zip(self.value_names, self.values)}

    @abc.abstractmethod
    def compute_values(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> dict[str, float]:
        """Compute the reported values on the given gold and system corpora.

        This method is implemented by the individual metrics; it should compare the views selected
        by `gold_selectors` and `system_selectors`, and compute at least the values in `values`.

        Args:
          gold: the gold corpus.
          system: the system corpus, with the same number of documents as the gold one.

        Returns:
          the computed values keyed by their names without the metric name, i.e., elements of `VALUES`.

        Raises:
          ValueError: if the corpora cannot be compared.
          LinPipeError: if a document does not provide the selected view.
        """

    def __repr__(self) -> str:
        return (f"{type(self).__name__}(name={self.name!r}, gold_selectors={self.gold_selectors!r}, "
                f"system_selectors={self.system_selectors!r}, values={self.values!r})")
