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

layer = linpipe.PlainTextLayer()
layer.set_text(" ".join(sys.argv[1:]) or "Hello, world!")
layer.set_model("manual")
layer.set_license("CC0")
layer.set_timestamp("2026-01-01T12:00:00Z")
print("Layer as JSON:", layer.to_json(indent=2))

view = layer.create_view("plain_text")
assert isinstance(view, linpipe.PlainTextView)
print(f"Text from a view of type {view.type()}: {view.text()}")

copy = linpipe.Layer.create_from_json(layer.to_json())
print("Layer recreated from JSON has class", type(copy).__name__, "and model", copy.model(),
      "and license", copy.license(), "and timestamp", copy.timestamp())

# Layers referring to other layers can be added only to the document of the referenced layers.
document = linpipe.Document()
text = document.add_layer(layer)
tokens = linpipe.TokensLayer("words", text.create_view("plain_text"))
start = 0
for word in text.text().split():
    start = text.text().index(word, start)
    tokens.add_token(word, linpipe.Range(start, start + len(word)))
    start += len(word)
tokens.add_token("<end>")  # A token without a range.
tokens = document.add_layer(tokens)
print("Tokens:", [tokens.token(i) for i in range(tokens.num_tokens())], "with the last range", tokens.token_range(-1))

case = linpipe.LabeledTokensLayer("case", tokens.create_view("tokens"), "case")
for i in range(tokens.num_tokens() - 1):  # The last token stays unlabeled, i.e., with an empty label.
    case.add_label("UPPER" if tokens.token(i)[0].isupper() else "LOWER")
case = document.add_layer(case)
print("Case labels:", [case.label(i) for i in range(case.num_tokens())], "of tagset", case.tagset(), "and span encoding", case.span_encoding())

spans = linpipe.TokenSpansLayer("chunks", tokens.create_view("tokens"))
spans.add_span(linpipe.Range(0, tokens.num_tokens() - 1))
spans.add_span(linpipe.Range(0, 1))
spans = document.add_layer(spans)
print("Spans:", [spans.span(i) for i in range(spans.num_spans())])

labels = linpipe.LabeledTokenSpansLayer("chunk_labels", spans.create_view("token_spans"))
labels.add_label("SENTENCE")
labels = document.add_layer(labels)
print("Span labels:", [labels.label(i) for i in range(labels.num_spans())])

print("Layers referenced by the span labels:", [reference.name() for reference in labels.references()])
print("Span labels match 'ref=layer_name=chunks':", labels.matches("ref=layer_name=chunks"))
loaded = linpipe.Layer.create_from_json(labels.to_json(), document)
print("Span labels recreated from JSON refer to:", loaded.token_spans_view().layer().name())

try:
    tokens.token(42)
except linpipe.LinPipeError as error:
    print("Caught LinPipeError:", error)

try:
    linpipe.Layer.create("unknown_type")
except linpipe.LinPipeError as error:
    print("Caught LinPipeError:", error)
