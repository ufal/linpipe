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
import cz.cuni.mff.ufal.linpipe.LabeledTokensLayer;
import cz.cuni.mff.ufal.linpipe.Layer;
import cz.cuni.mff.ufal.linpipe.LayerReferences;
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

class LinPipeLayers {
  static String format(Range range) {
    return range == null ? "null" : "[" + range.getStart() + ", " + range.getEnd() + ")";
  }

  public static void main(String[] args) {
    PlainTextLayer layer = new PlainTextLayer();
    layer.setText(args.length > 0 ? String.join(" ", args) : "Hello, world!");
    layer.setModel("manual");
    layer.setLicense("CC0");
    layer.setTimestamp("2026-01-01T12:00:00Z");
    System.out.println("Layer as JSON: " + layer.to_json(2));

    PlainTextView view = (PlainTextView) layer.create_view("plain_text");
    System.out.println("Text from a view of type " + view.type() + ": " + view.text());

    Layer copy = Layer.create_from_json(layer.to_json());
    System.out.println("Layer recreated from JSON has class " + copy.getClass().getSimpleName() + " and model " + copy.getModel()
                       + " and license " + copy.getLicense() + " and timestamp " + copy.getTimestamp());

    // Layers referring to other layers must be added to a document first, so that their views stay valid.
    Document document = new Document();
    PlainTextLayer text = (PlainTextLayer) document.add_layer(layer);
    TokensLayer tokens = new TokensLayer("words", (PlainTextView) text.create_view("plain_text"));
    int start = 0;
    for (String word : text.getText().trim().split("\\s+")) {
      start = text.getText().indexOf(word, start);
      tokens.add_token(word, new Range(start, start + word.length()));
      start += word.length();
    }
    tokens.add_token("<end>"); // A token without a range.
    tokens = (TokensLayer) document.add_layer(tokens);
    List<String> words = new ArrayList<>();
    for (long i = 0; i < tokens.num_tokens(); i++) words.add(tokens.token(i));
    System.out.println("Tokens: " + words + " with the last range " + format(tokens.token_range(-1)));

    LabeledTokensLayer cases = new LabeledTokensLayer("case", (TokensView) tokens.create_view("tokens"), "case");
    for (long i = 0; i < tokens.num_tokens() - 1; i++) // The last token stays unlabeled, i.e., with an empty label.
      cases.add_label(Character.isUpperCase(tokens.token(i).charAt(0)) ? "UPPER" : "LOWER");
    cases = (LabeledTokensLayer) document.add_layer(cases);
    List<String> caseLabels = new ArrayList<>();
    for (long i = 0; i < cases.num_tokens(); i++) caseLabels.add(cases.label(i));
    System.out.println("Case labels: " + caseLabels + " of tagset " + cases.tagset() + " and span encoding " + cases.span_encoding());

    TokenSpansLayer spans = new TokenSpansLayer("chunks", (TokensView) tokens.create_view("tokens"));
    spans.add_span(new Range(0, tokens.num_tokens() - 1));
    spans.add_span(new Range(0, 1));
    spans = (TokenSpansLayer) document.add_layer(spans);
    List<String> spanList = new ArrayList<>();
    for (long i = 0; i < spans.num_spans(); i++) spanList.add(format(spans.span(i)));
    System.out.println("Spans: " + spanList);

    LabeledTokenSpansLayer labels = new LabeledTokenSpansLayer("chunk_labels", (TokenSpansView) spans.create_view("token_spans"));
    labels.add_label("SENTENCE");
    labels = (LabeledTokenSpansLayer) document.add_layer(labels);
    List<String> spanLabels = new ArrayList<>();
    for (long i = 0; i < labels.num_spans(); i++) spanLabels.add(labels.label(i));
    System.out.println("Span labels: " + spanLabels);

    LayerReferences references = labels.references();
    List<String> referenceNames = new ArrayList<>();
    for (long i = 0; i < references.size(); i++) referenceNames.add(references.get(i).getName());
    System.out.println("Layers referenced by the span labels: " + referenceNames);
    System.out.println("Span labels match 'ref=layer_name=chunks': " + labels.matches("ref=layer_name=chunks"));
    LabeledTokenSpansLayer loaded = (LabeledTokenSpansLayer) Layer.create_from_json(labels.to_json(), document);
    System.out.println("Span labels recreated from JSON refer to: " + loaded.token_spans_view().layer().getName());

    try {
      tokens.token(42);
    } catch (LinPipeError e) {
      System.out.println("Caught LinPipeError: " + e.getMessage());
    }

    try {
      Layer.create("unknown_type");
    } catch (LinPipeError e) {
      System.out.println("Caught LinPipeError: " + e.getMessage());
    }
  }
}
