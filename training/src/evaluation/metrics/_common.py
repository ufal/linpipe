# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Helpers shared by the metric implementations."""

import collections
from collections.abc import Callable

import linpipe

from ..metric import Metric


def check_same_tokens(gold: linpipe.TokensView, system: linpipe.TokensView) -> None:
    """Raise a ValueError unless the gold and system tokens are identical."""
    if gold.num_tokens() != system.num_tokens():
        raise ValueError(f"the gold layer '{gold.layer().name}' has {gold.num_tokens()} tokens, "
                         f"but the system layer '{system.layer().name}' {system.num_tokens()}")
    for i in range(gold.num_tokens()):
        if gold.token(i) != system.token(i):
            raise ValueError(f"the token {i} is '{gold.token(i)}' in the gold layer '{gold.layer().name}', "
                             f"but '{system.token(i)}' in the system layer '{system.layer().name}'")


def create_view(document: linpipe.Document, selectors: str, *view_types: type) -> linpipe.View:
    """Create the view matching the selectors, checking that it is one of the given types."""
    view = document.create_view(selectors)
    if not isinstance(view, view_types):
        raise ValueError(f"the view selected by '{selectors}' is a '{view.type()}' view, "
                         f"not one of {', '.join(view_type.__name__ for view_type in view_types)}")
    return view


def sum_over_documents(metric: Metric, gold: linpipe.Corpus, system: linpipe.Corpus,
                       counts: Callable[[linpipe.Document, linpipe.Document], collections.Counter[str]],
                       ) -> collections.Counter[str]:
    """Sum the counts of all pairs of gold and system documents, reporting the failing document in errors."""
    if len(gold.documents()) != len(system.documents()):
        raise ValueError(f"The gold corpus has {len(gold.documents())} documents, but the system one {len(system.documents())}")
    total = collections.Counter()
    for index, (gold_document, system_document) in enumerate(zip(gold.documents(), system.documents())):
        try:
            total.update(counts(gold_document, system_document))
        except ValueError as error:
            raise ValueError(f"Cannot evaluate {type(metric).__name__} on document {index}: {error}") from error
    return total
