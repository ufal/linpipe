#!/usr/bin/env python3

# This file is part of LinPipe <http://github.com/ufal/linpipe/>.
#
# Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
# of Mathematics and Physics, Charles University in Prague, Czech Republic.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

import sys

import linpipe

document = linpipe.Document()
text = linpipe.PlainTextLayer("text")
text.text = " ".join(sys.argv[1:]) or "John Smith sleeps ."
text = document.add_layer(text)

tokens = linpipe.TokensLayer("words", text.create_view("plain_text"))
for word in text.text.split():
    tokens.add_token(word)
tokens = document.add_layer(tokens)

ner = linpipe.LabeledTokensLayer("ner", tokens.create_view("tokens"), "conll", "BIO")
ner.add_label("B-PER")
ner = document.add_layer(ner)

spans = linpipe.TokenSpansLayer("entities", tokens.create_view("tokens"))
spans.add_span(linpipe.Range(0, min(2, tokens.num_tokens())))
spans = document.add_layer(spans)

entities = linpipe.LabeledTokenSpansLayer("entity_types", spans.create_view("token_spans"), "conll")
entities.add_label("PER")
entities = document.add_layer(entities)

# Views are created by selectors, either from a layer or from the latest matching layer of a document.
text_view = document.create_view("plain_text")
assert isinstance(text_view, linpipe.PlainTextView)
print("Plain text view of layer", text_view.layer().name, "with selectors", text_view.selectors(), "has text:", text_view.text())

tokens_view = document.create_view("tokens:ref=layer_name=text")
assert isinstance(tokens_view, linpipe.TokensView)
print("Tokens:", [tokens_view.token(i) for i in range(tokens_view.num_tokens())],
      "of the plain text", tokens_view.plain_text_view().layer().name, "with the first range", tokens_view.token_range(0))

ner_view = document.create_view("labeled_tokens:tagset=conll:span_encoding=BIO")
assert isinstance(ner_view, linpipe.LabeledTokensView)
print(f"Labels of the {ner_view.tagset()} tagset in the {ner_view.span_encoding()} encoding:",
      [ner_view.label(i) for i in range(ner_view.num_tokens())], "with selectors", ner_view.selectors())

spans_view = document.create_view("token_spans")
assert isinstance(spans_view, linpipe.TokenSpansView)
print("Spans:", [spans_view.span(i) for i in range(spans_view.num_spans())], "of tokens", spans_view.tokens_view().layer().name)

entities_view = document.create_view("labeled_token_spans:ref=ref=layer_name=words")
assert isinstance(entities_view, linpipe.LabeledTokenSpansView)
print("Span labels:", [entities_view.label(i) for i in range(entities_view.num_spans())],
      "of spans", entities_view.token_spans_view().layer().name, "of tokens", entities_view.token_spans_view().tokens_view().layer().name)
print("Span labels view matches 'tagset=conll':", entities_view.matches("tagset=conll"),
      "and 'tagset=':", entities_view.matches("tagset="))

# A view can be turned to new standalone layers, which refer to the same layers as the view;
# the last one provides the view, the earlier ones (if any) the views it refers to.
layers = ner_view.to_layer()
copy = layers[-1]
assert isinstance(copy, linpipe.LabeledTokensLayer)
print("Layers created from a view:", len(layers), "the last one has class", type(copy).__name__, "and name", copy.name,
      "and its labels are", [copy.label(i) for i in range(copy.num_tokens())])
copy.name = "ner_copy"
document.add_layers(layers)
print("Document layers:", [layer.name for layer in document.layers()])

try:
    document.create_view("tokens:ref=layer_name=unknown")
except linpipe.LinPipeError as error:
    print("Caught LinPipeError:", error)
