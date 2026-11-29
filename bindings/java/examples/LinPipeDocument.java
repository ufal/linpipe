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
import cz.cuni.mff.ufal.linpipe.Layers;
import cz.cuni.mff.ufal.linpipe.LinPipeError;
import cz.cuni.mff.ufal.linpipe.PlainTextLayer;
import cz.cuni.mff.ufal.linpipe.PlainTextView;

class LinPipeDocument {
  public static void main(String[] args) {
    Document document = new Document();
    PlainTextLayer layer = new PlainTextLayer();
    layer.setText(args.length > 0 ? String.join(" ", args) : "Hello, world!");
    PlainTextLayer added = (PlainTextLayer) document.add_layer(layer);
    System.out.println("Added layer text: " + added.getText() + " - the original layer was reset: " + layer.getText().isEmpty());
    document.add_layer(new PlainTextLayer());
    Layers layers = document.layers();
    StringBuilder names = new StringBuilder();
    for (int i = 0; i < layers.size(); i++)
      names.append(i > 0 ? ", " : "").append(layers.get(i).getName());
    System.out.println("Layer names: " + names);

    PlainTextLayer text = (PlainTextLayer) document.get_layer("name=plain_text");
    System.out.println("Text of the first layer: " + text.getText());
    System.out.println("Latest layer name: " + document.get_layer().getName());
    PlainTextView view = (PlainTextView) document.create_view("plain_text:layer_name=plain_text");
    System.out.println("Text from a view of the first layer: " + view.text());
    System.out.println("Removed layer name: " + document.del_layer("name=plain_text_2").getName());

    document.set_metadata_key("title", "Hello");
    document.set_metadata_key_json("authors", "[\"Alice\", \"Bob\"]");
    System.out.println("Title: " + document.get_metadata_key("title"));
    System.out.println("Authors: " + document.get_metadata_key("authors"));
    System.out.println("Metadata as JSON: " + document.metadata_json());
    document.set_metadata_json("{\"source\": \"example\"}");
    System.out.println("Has title after replacing metadata: " + document.has_metadata_key("title"));

    Corpus corpus = new Corpus();
    corpus.getDocuments().push_back(document);
    System.out.println("Corpus documents: " + corpus.getDocuments().size() + " with layers: " + corpus.getDocuments().get(0).layers().size());

    try {
      corpus.getDocuments().get(0).get_layer("unknown_type");
    } catch (LinPipeError e) {
      System.out.println("Caught LinPipeError: " + e.getMessage());
    }
  }
}
