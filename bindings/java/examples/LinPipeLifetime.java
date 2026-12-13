// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

import cz.cuni.mff.ufal.linpipe.Corpus;
import cz.cuni.mff.ufal.linpipe.Document;
import cz.cuni.mff.ufal.linpipe.Documents;
import cz.cuni.mff.ufal.linpipe.Layer;
import cz.cuni.mff.ufal.linpipe.Layers;
import cz.cuni.mff.ufal.linpipe.LinPipeError;
import cz.cuni.mff.ufal.linpipe.PlainTextLayer;
import cz.cuni.mff.ufal.linpipe.PlainTextView;
import cz.cuni.mff.ufal.linpipe.TokensLayer;
import cz.cuni.mff.ufal.linpipe.TokensView;
import cz.cuni.mff.ufal.linpipe.View;

// Every Java object refers to a LinPipe object, which is freed when no Java or
// LinPipe object refers to it; the delete() method releases the reference
// immediately, instead of waiting for the garbage collector.
class LinPipeLifetime {
  static String liveObjects() {
    return "Corpus=" + Corpus.live_objects() + " Document=" + Document.live_objects() + " Layer=" + Layer.live_objects()
        + " View=" + View.live_objects();
  }

  static void check(boolean condition, String message) {
    if (!condition) throw new RuntimeException("Check failed: " + message);
  }

  public static void main(String[] args) {
    // Documents, layers, and views are shared: adding a layer to a document keeps
    // using the same layer, and every returned object refers to the original one.
    Document document = new Document();
    PlainTextLayer text = new PlainTextLayer("text");
    text.set_text(args.length > 0 ? String.join(" ", args) : "Hello world");
    Layer added = document.add_layer(text);
    check(added.same_as(text) && added != text, "the added layer is the given one");
    System.out.println("The added layer is the given one: " + added.same_as(text));
    added.delete();

    PlainTextView textView = (PlainTextView) text.create_view("plain_text");
    TokensLayer tokens = new TokensLayer("words", textView);
    textView.delete();
    for (String word : text.text().trim().split("\\s+")) tokens.add_token(word);
    document.add_layer(tokens).delete();

    // The layers of a document are a read-only vector, which reflects the changes of the document.
    Layers layers = document.layers();
    Layer first = layers.get(0);
    System.out.println("Document has " + layers.size() + " layers, the first is the text layer: " + first.same_as(text));
    first.delete();
    PlainTextLayer other = new PlainTextLayer();
    try {
      layers.push_back(other);
    } catch (LinPipeError e) {
      System.out.println("Caught LinPipeError: " + e.getMessage().split(" at ")[0]);
    }
    layers.delete();

    // A layer in a document cannot be modified.
    try {
      text.set_text("Changed");
    } catch (LinPipeError e) {
      System.out.println("Caught LinPipeError: " + e.getMessage().split(" at ")[0]);
    }

    // A layer can be in at most one document.
    Document otherDocument = new Document();
    try {
      otherDocument.add_layer(other).delete();
      otherDocument.add_layer(text).delete();
    } catch (LinPipeError e) {
      System.out.println("Caught LinPipeError: " + e.getMessage().split(" at ")[0]);
    }
    other.delete();
    otherDocument.delete();

    // A corpus keeps its documents alive.
    Corpus corpus = new Corpus();
    Documents documents = corpus.getDocuments();
    documents.push_back(document);
    Document firstDocument = documents.get(0);
    System.out.println("Corpus documents: " + documents.size() + " the first is our document: " + firstDocument.same_as(document));
    firstDocument.delete();
    documents.delete();
    System.out.println("Live objects: " + liveObjects());

    // The layers of a document keep the document alive, and a view keeps its layer
    // alive, which keeps alive the layers it references.
    layers = document.layers();
    TokensView view = (TokensView) document.create_view("tokens");
    corpus.delete();
    document.delete();
    text.delete();
    tokens.delete();
    System.out.println("Live objects with the document layers and a tokens view: " + liveObjects());
    Layer last = layers.back();
    System.out.println("The last layer of the document is " + last.name());
    last.delete();
    layers.delete();
    System.out.println("Live objects with only a tokens view: " + liveObjects());
    PlainTextView viewText = view.plain_text_view();
    System.out.println("The view has " + view.num_tokens() + " tokens of the text: " + viewText.text());
    viewText.delete();

    view.delete();
    check(Corpus.live_objects() + Document.live_objects() + Layer.live_objects() + View.live_objects() == 0, "all objects freed");
    System.out.println("Live objects after deleting the view: " + liveObjects());
  }
}
