# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""A temporary reader of NameTag CoNLL-like files into LinPipe corpora.

To be replaced by the LinPipe pipeline once LinPipe core can read these files.

The format is the one of NameTag 3 and of the NameTag 4 preprocessing scripts:
- every line contains a word form, and optionally a tab and its label; further
  columns are ignored;
- empty lines separate sentences;
- a line with the form `-DOCSTART-` starts a new document; a file without any
  `-DOCSTART-` is a single document;
- labels are BIO or IOB encoded, nested entities as `|`-joined BIO labels (NESTED_BIO).

Every file becomes one `linpipe.Corpus`, whose documents have the layers:
- `text`: the forms, separated by spaces, and the sentences by newlines;
- `words`: the forms as tokens;
- `ner`: when labels are read, the labels as labeled tokens with the corpus tagset,
  and the span encoding `NESTED_BIO` if any label of the file contains `|`, and `BIO`
  otherwise (IOB labels are converted by `NameTag4Dataset` the same way as BIO ones).
"""

import sys
from collections.abc import Sequence

import linpipe

DOCSTART = "-DOCSTART-"
"""The form of the line starting a new document."""


def read(paths: str | Sequence[str], tagsets: str | Sequence[str | None] | None = None, *,
         labels: bool = True) -> list[linpipe.Corpus]:
    """Read the given files into LinPipe corpora, one corpus per file.

    Args:
      paths: the files, either as a sequence, or as a comma-separated string, e.g., `args.train`.
      tagsets: the tagsets of the corpora, aligned with the files, either as a sequence or
        as a comma-separated string, e.g., `args.tagsets`; `None` for no tagsets.
      labels: whether to read the labels from the second column; when `False`, only the
        forms are read, e.g., for test data without gold labels.

    Raises:
      ValueError: if the number of tagsets differs from the number of files, or if
        a line has no label while labels are read.
    """
    paths = paths.split(",") if isinstance(paths, str) else list(paths)
    tagsets = tagsets.split(",") if isinstance(tagsets, str) else list(tagsets or [None] * len(paths))
    if len(tagsets) != len(paths):
        raise ValueError(f"Got {len(tagsets)} tagsets for {len(paths)} files")
    return [read_file(path, tagset, labels=labels) for path, tagset in zip(paths, tagsets)]


def read_file(path: str, tagset: str | None = None, *, labels: bool = True) -> linpipe.Corpus:
    """Read a single file into a LinPipe corpus, see the module docstring for the format.

    Raises:
      ValueError: if a line has no label while labels are read.
    """
    # Documents as lists of sentences, sentences as lists of (form, label); the forms before
    # the first -DOCSTART- form a document too, and empty documents are dropped at the end.
    documents, sentence = [[]], []

    def end_sentence() -> None:
        nonlocal sentence
        if sentence:
            documents[-1].append(sentence)
            sentence = []

    with open(path, "r", encoding="utf-8") as file:
        for line_number, line in enumerate(file, start=1):
            line = line.rstrip("\r\n")
            if not line:
                end_sentence()
                continue
            columns = line.split("\t")
            if columns[0] == DOCSTART:
                end_sentence()
                documents.append([])
                continue
            if labels and len(columns) < 2:
                raise ValueError(f"{path}:{line_number}: no label after the form '{columns[0]}'")
            sentence.append((columns[0], columns[1] if labels else None))
    end_sentence()
    documents = [document for document in documents if document]

    nested = labels and any("|" in label for document in documents for sentence in document for _, label in sentence)
    corpus = linpipe.Corpus()
    for document in documents:
        corpus.documents().push_back(_make_document(document, tagset or "", "NESTED_BIO" if nested else "BIO", labels))

    print(f"Read {len(documents)} documents, {sum(map(len, documents))} sentences, and"
          f" {sum(len(sentence) for document in documents for sentence in document)} words from \"{path}\"",
          file=sys.stderr, flush=True)
    return corpus


def _make_document(sentences: list[list[tuple[str, str | None]]], tagset: str, span_encoding: str,
                   labels: bool) -> linpipe.Document:
    """Create a document with the `text`, `words`, and optionally the `ner` layers."""
    document = linpipe.Document()
    text = linpipe.PlainTextLayer("text")
    text.set_text("\n".join(" ".join(form for form, _ in sentence) for sentence in sentences))
    text = document.add_layer(text)

    words = linpipe.TokensLayer("words", text.create_view("plain_text"))
    for sentence in sentences:
        for form, _ in sentence:
            words.add_token(form)
    words = document.add_layer(words)

    if labels:
        ner = linpipe.LabeledTokensLayer("ner", words.create_view("tokens"), tagset, span_encoding)
        for sentence in sentences:
            for _, label in sentence:
                ner.add_label(label)
        document.add_layer(ner)
    return document
