// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

import cz.cuni.mff.ufal.linpipe.Document;
import cz.cuni.mff.ufal.linpipe.LabeledTokenSpansLayer;
import cz.cuni.mff.ufal.linpipe.LabeledTokenSpansView;
import cz.cuni.mff.ufal.linpipe.LabeledTokensLayer;
import cz.cuni.mff.ufal.linpipe.LabeledTokensView;
import cz.cuni.mff.ufal.linpipe.Layer;
import cz.cuni.mff.ufal.linpipe.Layers;
import cz.cuni.mff.ufal.linpipe.LinPipeError;
import cz.cuni.mff.ufal.linpipe.PlainTextLayer;
import cz.cuni.mff.ufal.linpipe.PlainTextView;
import cz.cuni.mff.ufal.linpipe.Range;
import cz.cuni.mff.ufal.linpipe.TokenSpansLayer;
import cz.cuni.mff.ufal.linpipe.TokenSpansView;
import cz.cuni.mff.ufal.linpipe.TokensLayer;
import cz.cuni.mff.ufal.linpipe.TokensView;
import java.util.ArrayList;
import java.util.List;

class LinPipeViews {
  static String format(Range range) {
    return range == null ? "null" : "[" + range.getStart() + ", " + range.getEnd() + ")";
  }

  public static void main(String[] args) {
    Document document = new Document();
    PlainTextLayer text = new PlainTextLayer("text");
    text.setText(args.length > 0 ? String.join(" ", args) : "John Smith sleeps .");
    text = (PlainTextLayer) document.add_layer(text);

    TokensLayer tokens = new TokensLayer("words", (PlainTextView) text.create_view("plain_text"));
    for (String word : text.getText().trim().split("\\s+")) tokens.add_token(word);
    tokens = (TokensLayer) document.add_layer(tokens);

    LabeledTokensLayer ner = new LabeledTokensLayer("ner", (TokensView) tokens.create_view("tokens"), "conll", "BIO");
    ner.add_label("B-PER");
    document.add_layer(ner);

    TokenSpansLayer spans = new TokenSpansLayer("entities", (TokensView) tokens.create_view("tokens"));
    spans.add_span(new Range(0, Math.min(2, tokens.num_tokens())));
    spans = (TokenSpansLayer) document.add_layer(spans);

    LabeledTokenSpansLayer entities = new LabeledTokenSpansLayer("entity_types", (TokenSpansView) spans.create_view("token_spans"), "conll");
    entities.add_label("PER");
    document.add_layer(entities);

    // Views are created by selectors, either from a layer or from the latest matching layer of a document.
    PlainTextView textView = (PlainTextView) document.create_view("plain_text");
    System.out.println("Plain text view of layer " + textView.layer().getName() + " with selectors " + textView.selectors()
                       + " has text: " + textView.text());

    TokensView tokensView = (TokensView) document.create_view("tokens:ref=layer_name=text");
    List<String> words = new ArrayList<>();
    for (long i = 0; i < tokensView.num_tokens(); i++) words.add(tokensView.token(i));
    System.out.println("Tokens: " + words + " of the plain text " + tokensView.plain_text_view().layer().getName()
                       + " with the first range " + format(tokensView.token_range(0)));

    LabeledTokensView nerView = (LabeledTokensView) document.create_view("labeled_tokens:tagset=conll:span_encoding=BIO");
    List<String> labels = new ArrayList<>();
    for (long i = 0; i < nerView.num_tokens(); i++) labels.add(nerView.label(i));
    System.out.println("Labels of the " + nerView.tagset() + " tagset in the " + nerView.span_encoding() + " encoding: " + labels
                       + " with selectors " + nerView.selectors());

    TokenSpansView spansView = (TokenSpansView) document.create_view("token_spans");
    List<String> spanList = new ArrayList<>();
    for (long i = 0; i < spansView.num_spans(); i++) spanList.add(format(spansView.span(i)));
    System.out.println("Spans: " + spanList + " of tokens " + spansView.tokens_view().layer().getName());

    LabeledTokenSpansView entitiesView = (LabeledTokenSpansView) document.create_view("labeled_token_spans:ref=ref=layer_name=words");
    List<String> spanLabels = new ArrayList<>();
    for (long i = 0; i < entitiesView.num_spans(); i++) spanLabels.add(entitiesView.label(i));
    System.out.println("Span labels: " + spanLabels + " of spans " + entitiesView.token_spans_view().layer().getName()
                       + " of tokens " + entitiesView.token_spans_view().tokens_view().layer().getName());
    System.out.println("Span labels view matches 'tagset=conll': " + entitiesView.matches("tagset=conll")
                       + " and 'tagset=': " + entitiesView.matches("tagset="));

    // A view can be turned to new standalone layers, which refer to the same layers as the view;
    // the last one provides the view, the earlier ones (if any) the views it refers to.
    Layers copies = nerView.to_layer();
    LabeledTokensLayer copy = (LabeledTokensLayer) copies.back();
    List<String> copyLabels = new ArrayList<>();
    for (long i = 0; i < copy.num_tokens(); i++) copyLabels.add(copy.label(i));
    System.out.println("Layers created from a view: " + copies.size() + ", the last one has class " + copy.getClass().getSimpleName()
                       + " and name " + copy.getName() + " and its labels are " + copyLabels);
    copy.setName("ner_copy");
    document.add_layers(copies);
    Layers layers = document.layers();
    List<String> names = new ArrayList<>();
    for (int i = 0; i < layers.size(); i++) names.add(layers.get(i).getName());
    System.out.println("Document layers: " + names);

    try {
      document.create_view("tokens:ref=layer_name=unknown");
    } catch (LinPipeError e) {
      System.out.println("Caught LinPipeError: " + e.getMessage());
    }
  }
}
