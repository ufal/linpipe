# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The evaluation of a metric on given views of system and gold corpora."""

from collections.abc import Sequence

import linpipe

from .evaluation_result import EvaluationResult
from .metric import Metric
from .metrics import METRICS


class Evaluation:
    """The evaluation of a metric on the given views of system and gold corpora.

    Example:
        ```python
        evaluations = [
            Evaluation("accuracy"),
            Evaluation(SpanF1(), "ner", "labeled_token_spans:tagset=conll", values=["f1", "precision", "recall"]),
        ]
        result = Evaluation.evaluate_all(evaluations, gold, system)
        print(result["accuracy"], result["ner_f1"], result["ner_precision"], result["ner_recall"])
        ```
    """

    def __init__(self, metric: Metric | str, name: str | None = None, selectors: str | None = None,
                 gold_selectors: str | None = None, system_selectors: str | None = None,
                 values: Sequence[str] | None = None) -> None:
        """Create the evaluation.

        Args:
          metric: the metric, either a [linpipe.training.evaluation.Metric][] instance,
            or a name of a [linpipe.training.evaluation.METRICS][] metric.
          name: the name of the evaluation, prefixing the names of the metric values (a value `v` is
            reported as `name_v`, or as just `v` for an empty name); the metric's `NAME` when `None`.
          selectors: the selectors of both compared views, used when `gold_selectors` or `system_selectors`
            are `None`; the metric's `DEFAULT_SELECTORS` when `None`.
          gold_selectors: the selectors of the compared gold view; `selectors` when `None`.
          system_selectors: the selectors of the compared system view; `selectors` when `None`.
          values: the names of the reported metric values, a non-empty subset of the metric's `VALUES`;
            the metric's `DEFAULT_VALUES` when `None`.

        Raises:
          ValueError: if an unknown metric name is given, or no or an unknown value is given.
        """
        if not isinstance(metric, Metric):
            if metric not in METRICS:
                raise ValueError(f"Unknown metric '{metric}'; the available ones are {', '.join(METRICS)}")
            metric = METRICS[metric]()
        self.metric = metric
        self.name = metric.NAME if name is None else name
        self.selectors = selectors
        self.gold_selectors = gold_selectors
        self.system_selectors = system_selectors
        self.values = metric.resolve_values(values)

    @property
    def value_names(self) -> list[str]:
        """The names of the reported values, i.e., the `values` prefixed by the evaluation name."""
        return [self._value_name(value) for value in self.values]

    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> dict[str, float]:
        """Evaluate the metric on the given gold and system corpora.

        Args:
          gold: the gold corpus.
          system: the system corpus, whose documents correspond to the gold ones.

        Returns:
          the metric values keyed by their names prefixed by the evaluation name.

        Raises:
          ValueError: if the corpora have a different number of documents or cannot be compared.
          LinPipeError: if a document does not provide the selected view.
        """
        results = self.metric.evaluate(
            gold, system, self.selectors, self.gold_selectors, self.system_selectors, self.values)
        return {self._value_name(value): result for value, result in results.items()}

    def _value_name(self, value: str) -> str:
        return f"{self.name}_{value}" if self.name else value

    @staticmethod
    def evaluate_all(evaluations: Sequence["Evaluation | Metric | str"],
                     gold: linpipe.Corpus, system: linpipe.Corpus) -> EvaluationResult:
        """Run the given evaluations on the given gold and system corpora.

        Args:
          evaluations: the evaluations to run; a [linpipe.training.evaluation.Metric][] instance or
            a name of a [linpipe.training.evaluation.METRICS][] metric is evaluated with its default selectors and values.
          gold: the gold corpus.
          system: the system corpus, whose documents correspond to the gold ones.

        Returns:
          the values of all evaluations keyed by their prefixed names, in the order of the evaluations.

        Raises:
          ValueError: if no or an unknown metric is given, the prefixed value names are not unique,
            or the corpora cannot be compared.
        """
        if not evaluations:
            raise ValueError(f"No metrics to evaluate were given; the available ones are {', '.join(METRICS)}")
        evaluations = [evaluation if isinstance(evaluation, Evaluation) else Evaluation(evaluation)
                       for evaluation in evaluations]
        names = [name for evaluation in evaluations for name in evaluation.value_names]
        if duplicates := sorted({name for name in names if names.count(name) > 1}):
            raise ValueError(f"The value names must be unique, but {', '.join(duplicates)} occur multiple times")
        if len(gold.documents) != len(system.documents):
            raise ValueError(f"The gold corpus has {len(gold.documents)} documents, but the system one {len(system.documents)}")

        return EvaluationResult({
            name: value for evaluation in evaluations for name, value in evaluation.evaluate(gold, system).items()})

    def __repr__(self) -> str:
        return (f"Evaluation({self.metric!r}, name={self.name!r}, selectors={self.selectors!r}, "
                f"gold_selectors={self.gold_selectors!r}, system_selectors={self.system_selectors!r}, "
                f"values={self.values!r})")
