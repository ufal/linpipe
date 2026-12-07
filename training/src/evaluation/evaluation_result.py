# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The result of an evaluation."""

from collections.abc import Iterator, Mapping


class EvaluationResult(Mapping[str, float]):
    """The result of an evaluation, i.e., a read-only mapping from metric names to their values.

    Only the requested metrics are present, in the order they were requested.
    """

    def __init__(self, metrics: Mapping[str, float] | None = None) -> None:
        """Create the evaluation result.

        Args:
          metrics: the metric values keyed by the metric names.
        """
        self.metrics: dict[str, float] = dict(metrics or {})

    def __getitem__(self, name: str) -> float:
        return self.metrics[name]

    def __iter__(self) -> Iterator[str]:
        return iter(self.metrics)

    def __len__(self) -> int:
        return len(self.metrics)

    def __repr__(self) -> str:
        return f"EvaluationResult({self.metrics!r})"

    def __str__(self) -> str:
        return ", ".join(f"{name}: {100 * value:.2f}%" for name, value in self.metrics.items())
