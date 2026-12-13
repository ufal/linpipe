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


def live_objects():
    return {cls.__name__: cls.live_objects() for cls in (linpipe.Corpus, linpipe.Document, linpipe.Layer, linpipe.View)}


# Documents, layers, and views are shared: adding a layer to a document keeps
# using the same layer, and every returned object refers to the original one.
document = linpipe.Document()
text = linpipe.PlainTextLayer("text")
text.set_text(" ".join(sys.argv[1:]) or "Hello world")
added = document.add_layer(text)
assert added == text and added.same_as(text) and hash(added) == hash(text) and added is not text
print("The added layer is the given one:", added == text, "and it is the latest layer:", document.get_layer() == text)

tokens = linpipe.TokensLayer("words", text.create_view("plain_text"))
for word in text.text().split():
    tokens.add_token(word)
document.add_layer(tokens)
print("The tokens layer references the text layer:", tokens.references()[0] == text)

# The layers of a document are a read-only vector, which reflects the changes of the document.
layers = document.layers()
print("Document layers:", [layer.name() for layer in layers], "contain the text layer:", text in layers)
try:
    layers.push_back(linpipe.PlainTextLayer())
except linpipe.LinPipeError as error:
    print("Caught LinPipeError:", str(error).split(" at ")[0])
del layers

# A layer in a document cannot be modified.
try:
    text.set_text("Changed")
except linpipe.LinPipeError as error:
    print("Caught LinPipeError:", str(error).split(" at ")[0])

# A layer can be in at most one document.
try:
    linpipe.Document().add_layer(text)
except linpipe.LinPipeError as error:
    print("Caught LinPipeError:", str(error).split(" at ")[0])

# A corpus keeps its documents alive.
corpus = linpipe.Corpus()
corpus.documents().push_back(document)
print("Corpus documents:", len(corpus.documents()), "the first is our document:", corpus.documents()[0] == document)
print("Live objects:", live_objects())

# The layers of a document keep the document alive, and a view keeps its layer
# alive, which keeps alive the layers it references.
layers = document.layers()
view = document.create_view("tokens")
del corpus, document, text, added, tokens
print("Live objects with the document layers and a tokens view:", live_objects())
print("Layers of the document:", [layer.name() for layer in layers])
del layers
print("Live objects with only a tokens view:", live_objects())
print("Tokens of the view:", [view.token(i) for i in range(view.num_tokens())], "of the text:", view.plain_text_view().text())

del view
assert not any(live_objects().values()), "all objects must have been freed"
print("Live objects after deleting the view:", live_objects())
