# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The evaluation of system corpora against gold corpora using a list of metrics."""

from collections.abc import Mapping, Sequence

import linpipe

from .metric import Metric


class Evaluation:
    """The evaluation of system corpora against gold corpora using a list of metrics.

    The evaluation is usually created once at the beginning of the program and then
    used repeatedly on various corpora, e.g., at every evaluation epoch or on several dev sets.

    Example:
        ```python
        evaluation = Evaluation([
            Accuracy(),
            SpanF1("ner", "labeled_token_spans:tagset=conll", values=["f1", "precision", "recall"]),
        ])
        for epoch in range(epochs):
            ...
            for name, (gold, system) in dev_corpora.items():
                logs |= evaluation.evaluate(gold, system, f"{name}:")
            print(Evaluation.to_string(logs))
        ```
    """

    def __init__(self, metrics: Sequence[Metric]) -> None:
        """Create the evaluation.

        Args:
          metrics: the [linpipe.training.evaluation.Metric][]s to evaluate.

        Raises:
          ValueError: if no metric is given, or the names of the reported values are not unique.
          TypeError: if a given metric is not a [linpipe.training.evaluation.Metric][].
        """
        if not metrics:
            raise ValueError("No metrics to evaluate were given")
        if invalid := [metric for metric in metrics if not isinstance(metric, Metric)]:
            raise TypeError(f"The metrics must be Metric instances, not {', '.join(map(repr, invalid))}")
        self.metrics = list(metrics)

        names = self.value_names
        if duplicates := sorted({name for name in names if names.count(name) > 1}):
            raise ValueError(f"The names of the reported values must be unique, but {', '.join(duplicates)} occur multiple times")

    @property
    def value_names(self) -> list[str]:
        """The names of all reported values, in the order of the metrics, without any prefix."""
        return [name for metric in self.metrics for name in metric.value_names]

    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus, prefix: str = "") -> dict[str, float]:
        """Evaluate all metrics on the given gold and system corpora.

        Args:
          gold: the gold corpus.
          system: the system corpus, whose documents correspond to the gold ones.
          prefix: the prefix of all value names, e.g., `"dev:"` or `"test:"`.

        Returns:
          the values of all metrics keyed by their prefixed names, in the order of the metrics.

        Raises:
          ValueError: if the corpora have a different number of documents or cannot be compared.
          LinPipeError: if a document does not provide a selected view.
        """
        if len(gold.documents()) != len(system.documents()):
            raise ValueError(f"The gold corpus has {len(gold.documents())} documents, but the system one {len(system.documents())}")
        return {prefix + name: value for metric in self.metrics for name, value in metric.evaluate(gold, system).items()}

    @staticmethod
    def to_string(values: Mapping[str, float]) -> str:
        """Format the given values as percentages, e.g., `dev:accuracy: 97.50%, dev:ner_f1: 89.12%`.

        Args:
          values: the values to format, e.g., the result of [evaluate][linpipe.training.evaluation.Evaluation.evaluate].

        Returns:
          the comma-separated values with their names, in the order of the mapping.
        """
        return ", ".join(f"{name}: {100 * value:.2f}%" for name, value in values.items())

    def __repr__(self) -> str:
        return f"Evaluation({self.metrics!r})"
