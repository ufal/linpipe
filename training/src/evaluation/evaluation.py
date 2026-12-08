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
        evaluations = [Evaluation("accuracy"), Evaluation(SpanF1(), "labeled_token_spans:tagset=conll", name="ner_f1")]
        result = Evaluation.evaluate_all(evaluations, gold, system)
        print(result["accuracy"], result["ner_f1"])
        ```
    """

    def __init__(self, metric: Metric | str, selectors: str | None = None, system_selectors: str | None = None,
                 name: str | None = None) -> None:
        """Create the evaluation.

        Args:
          metric: the metric, either a [linpipe.training.evaluation.Metric][] instance,
            or a name of a [linpipe.training.evaluation.METRICS][] metric.
          selectors: the selectors of the compared gold view; the metric's `DEFAULT_SELECTORS` when `None`.
          system_selectors: the selectors of the compared system view; the gold `selectors` when `None`.
          name: the key of the metric value in [linpipe.training.evaluation.EvaluationResult][];
            the metric's `NAME` when `None`.

        Raises:
          ValueError: if an unknown metric name is given.
        """
        if not isinstance(metric, Metric):
            if metric not in METRICS:
                raise ValueError(f"Unknown metric '{metric}'; the available ones are {', '.join(METRICS)}")
            metric = METRICS[metric]()
        self.metric = metric
        self.selectors = selectors
        self.system_selectors = system_selectors
        self.name = metric.NAME if name is None else name

    def evaluate(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> float:
        """Evaluate the metric on the given gold and system corpora.

        Args:
          gold: the gold corpus.
          system: the system corpus, whose documents correspond to the gold ones.

        Returns:
          the metric value.

        Raises:
          ValueError: if the corpora have a different number of documents or cannot be compared.
          LinPipeError: if a document does not provide the selected view.
        """
        return self.metric.evaluate(gold, system, self.selectors, self.system_selectors)

    @staticmethod
    def evaluate_all(evaluations: Sequence["Evaluation | Metric | str"],
                     gold: linpipe.Corpus, system: linpipe.Corpus) -> EvaluationResult:
        """Run the given evaluations on the given gold and system corpora.

        Args:
          evaluations: the evaluations to run; a [linpipe.training.evaluation.Metric][] instance or
            a name of a [linpipe.training.evaluation.METRICS][] metric is evaluated on its default selectors.
          gold: the gold corpus.
          system: the system corpus, whose documents correspond to the gold ones.

        Returns:
          the metric values keyed by the evaluation names, in the order of the evaluations.

        Raises:
          ValueError: if no or an unknown metric is given, the evaluation names are not unique,
            or the corpora cannot be compared.
        """
        if not evaluations:
            raise ValueError(f"No metrics to evaluate were given; the available ones are {', '.join(METRICS)}")
        evaluations = [evaluation if isinstance(evaluation, Evaluation) else Evaluation(evaluation)
                       for evaluation in evaluations]
        names = [evaluation.name for evaluation in evaluations]
        if duplicates := sorted({name for name in names if names.count(name) > 1}):
            raise ValueError(f"The evaluation names must be unique, but {', '.join(duplicates)} occur multiple times")
        if len(gold.documents) != len(system.documents):
            raise ValueError(f"The gold corpus has {len(gold.documents)} documents, but the system one {len(system.documents)}")

        return EvaluationResult({evaluation.name: evaluation.evaluate(gold, system) for evaluation in evaluations})

    def __repr__(self) -> str:
        return (f"Evaluation({self.metric!r}, selectors={self.selectors!r}, "
                f"system_selectors={self.system_selectors!r}, name={self.name!r})")
