# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""The F1 score of spans computed by the external conlleval script of the CoNLL shared tasks."""

import os
import re
import subprocess
from collections.abc import Sequence

import linpipe

from ..metric import Metric
from ._common import check_same_tokens, create_view

CONLLEVAL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "conlleval")
"""The path of the conlleval Perl script, distributed with this module."""


class ConllevalSpanF1(Metric):
    """The F1 score of flat spans, computed by the external `conlleval` script of the CoNLL shared tasks.

    The script is run by Perl, which must be available as `perl`. The gold and system
    labels of all documents are passed to it as per-token BIO tags, every document
    ending a chunk. Besides the F1 score, the metric can report the precision, the recall,
    and the token-level `accuracy` of the tags, all of them computed by a single run of
    the script, as fractions; the script prints them as percentages with two decimal
    digits, so they are precise only to `1e-4`.

    The compared views must be [linpipe.LabeledTokenSpansView][]s, whose spans must be
    flat (not nested, overlapping, or duplicate), as conlleval evaluates only flat
    chunks; or span-encoded [linpipe.LabeledTokensView][]s with the BIO or IOB span
    encoding, whose labels are passed as they are (conlleval accepts both encodings).
    For flat entities, the F1 score equals the one of [linpipe.training.evaluation.SpanF1][],
    up to the precision of the script output. The system must keep the gold tokenization.
    """
    NAME = "conlleval"
    VALUES = ("f1", "precision", "recall", "accuracy")
    DEFAULT_VALUES = ("f1",)
    DEFAULT_SELECTORS = "labeled_token_spans"

    def __init__(self, name: str | None = None, selectors: str | None = None, *, gold_selectors: str | None = None,
                 system_selectors: str | None = None, values: Sequence[str] | None = None,
                 timeout: float | None = 300) -> None:
        """Create the metric.

        Args:
          name: the name of the metric; a single reported value is keyed by just this name,
            several reported values are prefixed by it. When `None`, the values are prefixed by `NAME`.
          selectors: the selectors of both compared views, used when `gold_selectors` or `system_selectors`
            are `None`; `DEFAULT_SELECTORS` when `None`.
          gold_selectors: the selectors of the compared gold view; `selectors` when `None`.
          system_selectors: the selectors of the compared system view; `selectors` when `None`.
          values: the names of the reported values, a non-empty subset of `VALUES`; `DEFAULT_VALUES` when `None`.
          timeout: the maximum running time of the script in seconds; `None` for no limit.

        Raises:
          ValueError: if no or an unknown value is given.
        """
        super().__init__(name, selectors, gold_selectors=gold_selectors, system_selectors=system_selectors,
                         values=values)
        self.timeout = timeout

    def compute_values(self, gold: linpipe.Corpus, system: linpipe.Corpus) -> dict[str, float]:
        # The script uses only the last two columns, the gold and the system tags; the first column is
        # a placeholder, so that no word can be mistaken for the sentence boundary `-X-` of the script.
        lines = []
        for index, (gold_document, system_document) in enumerate(zip(gold.documents(), system.documents())):
            try:
                gold_tokens, gold_tags = self._tags(gold_document, self.gold_selectors)
                system_tokens, system_tags = self._tags(system_document, self.system_selectors)
                check_same_tokens(gold_tokens, system_tokens)
            except ValueError as error:
                raise ValueError(f"Cannot evaluate {type(self).__name__} on document {index}: {error}") from error
            lines.extend(f"_\t{gold_tag}\t{system_tag}" for gold_tag, system_tag in zip(gold_tags, system_tags))
            lines.append("")

        try:
            result = subprocess.run(["perl", CONLLEVAL, "-d", "\t"], input="\n".join(lines) + "\n",
                                    capture_output=True, text=True, timeout=self.timeout)
        except FileNotFoundError as error:
            raise RuntimeError(f"{type(self).__name__} needs Perl to run the conlleval script: {error}") from error
        if result.returncode:
            raise RuntimeError(f"The conlleval script failed with the exit code {result.returncode}:\n{result.stderr}")

        match = re.search(r"accuracy:\s*([\d.]+)%; precision:\s*([\d.]+)%; recall:\s*([\d.]+)%; FB1:\s*([\d.]+)",
                          result.stdout)
        if match is None:
            if re.search(r"processed 0 tokens", result.stdout):  # no tokens at all
                return dict.fromkeys(self.VALUES, 0.0)
            raise RuntimeError(f"Cannot parse the output of the conlleval script:\n{result.stdout}")
        accuracy, precision, recall, f1 = (float(value) / 100 for value in match.groups())
        return {"f1": f1, "precision": precision, "recall": recall, "accuracy": accuracy}

    def _tags(self, document: linpipe.Document, selectors: str) -> tuple[linpipe.TokensView, list[str]]:
        """Return the tokens and the per-token tags of the selected view of the document."""
        view = create_view(document, selectors, linpipe.LabeledTokenSpansView, linpipe.LabeledTokensView)
        if isinstance(view, linpipe.LabeledTokensView):
            if view.span_encoding() not in ("BIO", "IOB"):
                raise ValueError(f"the labeled tokens selected by '{selectors}' have the span encoding "
                                 f"'{view.span_encoding()}', but conlleval needs BIO or IOB")
            tokens = view.tokens_view()
            return tokens, [view.label(i) or "O" for i in range(tokens.num_tokens())]

        spans, tokens = view.token_spans_view(), view.token_spans_view().tokens_view()
        tags, last_end = ["O"] * tokens.num_tokens(), 0
        for i in range(spans.num_spans()):
            start, end = spans.span(i).start(), spans.span(i).end()
            if start >= end:
                continue
            if start < last_end:
                raise ValueError(f"the spans selected by '{selectors}' are nested, overlapping, or duplicate, "
                                 "but conlleval evaluates only flat spans")
            tags[start:end] = [f"B-{view.label(i)}"] + [f"I-{view.label(i)}"] * (end - start - 1)
            last_end = end
        return tokens, tags

    def __repr__(self) -> str:
        return f"{super().__repr__()[:-1]}, timeout={self.timeout!r})"
