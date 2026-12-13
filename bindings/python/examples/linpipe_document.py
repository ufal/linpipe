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
layer = linpipe.PlainTextLayer()
layer.set_text(" ".join(sys.argv[1:]) or "Hello, world!")
added = document.add_layer(layer)
print("Added layer text:", added.text(), "- the added layer is the given one:", added == layer)
document.add_layer(linpipe.PlainTextLayer())
print("Layer names:", [item.name() for item in document.layers()])

text = document.get_layer("name=plain_text")
assert isinstance(text, linpipe.PlainTextLayer)
print("Text of the first layer:", text.text())
print("Latest layer name:", document.get_layer().name())
view = document.create_view("plain_text:layer_name=plain_text")
assert isinstance(view, linpipe.PlainTextView)
print("Text from a view of the first layer:", view.text())
print("Removed layer name:", document.del_layer("name=plain_text_2").name())

document.set_metadata_key("title", "Hello")
document.set_metadata_key_json("authors", '["Alice", "Bob"]')
print("Title:", document.get_metadata_key("title"))
print("Authors:", document.get_metadata_key("authors"))
print("Metadata as JSON:", document.metadata_json())
document.set_metadata_json('{"source": "example"}')
print("Has title after replacing metadata:", document.has_metadata_key("title"))

corpus = linpipe.Corpus()
corpus.documents().push_back(document)
print("Corpus documents:", len(corpus.documents()), "with layers:", len(corpus.documents()[0].layers()))

try:
    corpus.documents()[0].get_layer("unknown_type")
except linpipe.LinPipeError as error:
    print("Caught LinPipeError:", error)
