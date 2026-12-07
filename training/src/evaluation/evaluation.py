# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The evaluation of a system corpus against a gold corpus."""

import linpipe

from .evaluation_result import EvaluationResult
from .metric import Metric
from .metrics import METRICS


class Evaluation:
    """The evaluation of a system corpus against a gold corpus.

    Example:
        ```python
        evaluation = Evaluation(gold, system)
        result = evaluation.evaluate("accuracy", SpanF1("labeled_token_spans:tagset=conll", name="ner_f1"))
        print(result["accuracy"], result["ner_f1"])
        ```
    """

    def __init__(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> None:
        """Create the evaluation of the given corpora.

        The corpora are referenced, not copied, so they must not be modified during the evaluation.

        Args:
          gold: the gold corpus.
          system: the system corpus, whose documents correspond to the gold ones.

        Raises:
          ValueError: if the corpora have a different number of documents.
        """
        if len(gold.documents) != len(system.documents):
            raise ValueError(f"The gold corpus has {len(gold.documents)} documents, but the system one {len(system.documents)}")
        self.gold = gold
        self.system = system

    def evaluate(self, *metrics: Metric | str) -> EvaluationResult:
        """Evaluate the given metrics.

        Metrics collecting identical statistics (e.g., span precision, recall,
        and F1 with the same selectors) collect them only once.

        Args:
          metrics: the metrics to evaluate, either [linpipe.training.evaluation.Metric][]
            instances, or names of [linpipe.training.evaluation.METRICS][] with default selectors.

        Returns:
          the values of the given metrics, keyed by their names.

        Raises:
          ValueError: if no or an unknown metric is given, the metric names are not unique,
            or the corpora cannot be compared.
        """
        if not metrics:
            raise ValueError(f"No metrics to evaluate were given; the available ones are {', '.join(METRICS)}")
        resolved = [self._resolve_metric(metric) for metric in metrics]
        names = [metric.name for metric in resolved]
        if duplicates := sorted({name for name in names if names.count(name) > 1}):
            raise ValueError(f"The metric names must be unique, but {', '.join(duplicates)} occur multiple times")

        statistics, result = {}, {}
        for metric in resolved:
            if metric.statistics_key not in statistics:
                statistics[metric.statistics_key] = metric.corpus_statistics(self.gold, self.system)
            result[metric.name] = metric.compute(statistics[metric.statistics_key])
        return EvaluationResult(result)

    @staticmethod
    def _resolve_metric(metric: Metric | str) -> Metric:
        if isinstance(metric, Metric):
            return metric
        if metric not in METRICS:
            raise ValueError(f"Unknown metric '{metric}'; the available ones are {', '.join(METRICS)}")
        return METRICS[metric]()
