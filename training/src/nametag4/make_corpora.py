# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

"""Two small dummy linpipe Corpora held in a Python list.

Each document has the layers `text`, `words`, `tags`.

Will be removed after linpipe pipeline can be called to read input files into
list[linpipe.Corpus].
"""

from collections.abc import Sequence

import linpipe


def make_document(tokens: list[str], tags: list[str]) -> linpipe.Document:
    """Create a document with the given tokens and their tags."""
    document = linpipe.Document()

    text = linpipe.PlainTextLayer("text")
    text.text = " ".join(tokens)
    text = document.add_layer(text)

    words = linpipe.TokensLayer("words", text.create_view("plain_text"))
    for token in tokens:
        words.add_token(token)
    words = document.add_layer(words)

    tags_layer = linpipe.LabeledTokensLayer("tags", words.create_view("tokens"), "conll", "bio")
    for tag in tags:
        tags_layer.add_label(tag)
    document.add_layer(tags_layer)

    return document


def make_corpus(*documents: linpipe.Document) -> linpipe.Corpus:
    """Create a corpus by moving the given documents into it."""
    corpus = linpipe.Corpus()
    for document in documents:
        corpus.documents().push_back(document)
    return corpus


def make_corpora():
    return [
        # Corpus 1: two documents.
        make_corpus(
            make_document(
                "John Smith sleeps in New York .".split(),
                ["B-PER", "I-PER", "O", "O", "B-LOC", "I-LOC", "O"],
            ),
            make_document(
                "Prague is big .".split(),
                ["B-PER", "I-PER", "O", "O"],
            ),
        ),
        # Corpus 2: one document.
        make_corpus(
            make_document(
                "Mary works for Google in London .".split(),
                ["B-PER", "O", "O", "B-ORG", "O", "B-LOC", "O"],
            ),
        ),
    ]
