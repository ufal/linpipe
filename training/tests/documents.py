# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
"""Shared helpers of the tests, creating small LinPipe documents and corpora."""

from collections.abc import Sequence

import linpipe


def make_document(tokens: list[str], tags: list[str] | None = None, spans: Sequence[tuple[int, int, str]] = (),
                  prefix: str = "", *, ner: list[str] | None = None, ner_encoding: str = "BIO",
                  tagset: str = "conll") -> linpipe.Document:
    """Create a document with the given tokens, their tags, and labeled spans `(start, end, label)`.

    The layers are named `text`, `words`, `tags`, `entities`, and `entity_types`,
    with the latter three prefixed by `prefix`. When `ner` labels are given, a
    `ner` layer (also prefixed) of labeled tokens with the `ner_encoding` span
    encoding is added, as read from a CoNLL-like file. The `entity_types` and
    `ner` layers use the given `tagset`.
    """
    document = linpipe.Document()
    text = linpipe.PlainTextLayer("text")
    text.set_text(" ".join(tokens))
    text = document.add_layer(text)

    words = linpipe.TokensLayer("words", text.create_view("plain_text"))
    for token in tokens:
        words.add_token(token)
    words = document.add_layer(words)

    if tags is not None:
        tags_layer = linpipe.LabeledTokensLayer(prefix + "tags", words.create_view("tokens"), "upos")
        for tag in tags:
            tags_layer.add_label(tag)
        document.add_layer(tags_layer)

    if ner is not None:
        ner_layer = linpipe.LabeledTokensLayer(prefix + "ner", words.create_view("tokens"), tagset, ner_encoding)
        for label in ner:
            ner_layer.add_label(label)
        document.add_layer(ner_layer)

    spans = sorted(spans, key=lambda span: (span[0], -span[1]))
    entities = linpipe.TokenSpansLayer(prefix + "entities", words.create_view("tokens"))
    for start, end, _ in spans:
        entities.add_span(linpipe.Range(start, end))
    entities = document.add_layer(entities)

    entity_types = linpipe.LabeledTokenSpansLayer(prefix + "entity_types", entities.create_view("token_spans"), tagset)
    for _, _, label in spans:
        entity_types.add_label(label)
    document.add_layer(entity_types)
    return document


def make_corpus(*documents: linpipe.Document) -> linpipe.Corpus:
    """Create a corpus by moving the given documents into it."""
    corpus = linpipe.Corpus()
    for document in documents:
        corpus.documents().push_back(document)
    return corpus
