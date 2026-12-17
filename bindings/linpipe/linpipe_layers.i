// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

%{
#include "core/document.h"
#include "core/layer.h"
#include "core/selector.h"
#include "layers/labeled_token_spans_layer.h"
#include "layers/labeled_tokens_layer.h"
#include "layers/plain_text_layer.h"
#include "layers/token_segments_layer.h"
#include "layers/token_spans_layer.h"
#include "layers/tokens_layer.h"
#include "lib/json/json.h"
%}

class Document;
%typemap(pytyping) const Document* document "Document | None";
/**
 A base class of all LinPipe layers.

 A layer can reference earlier layers of the same document, through views of
 these layers, which keep them alive. A layer can be added to at most one
 document, and once added, it cannot be modified, because other layers and views
 may depend on it: all methods modifying it raise a [linpipe.LinPipeError][]
 until it is removed from the document by [linpipe.Document.del_layer][].

 Several objects can refer to the same layer; whether two objects refer to the
 same layer can be checked by [linpipe.Layer.same_as][], or in Python also by `==`.*/
class Layer {
 public:
  LINPIPE_PYI_SIGNATURE(Layer.create(type: "str", name: "str"=""))
  %extend {
    /**
     Create a new layer of the given type.

     Args:
       type: the type of the layer to create, e.g., `plain_text`.
       name: the name of the layer; the layer type is used when empty.

     Returns:
       a new layer of the given type.*/
    static Ref<Layer> create(LINPIPE_STRING_VIEW type, LINPIPE_STRING_VIEW name = "") { return Layer::create(type, name); }
  }

  %extend {
    /**
     Create a new layer from its JSON representation.

     The references to other layers and their views are stored in the JSON using
     layer names, which are resolved to the layers of the given document. The
     created layer is not added to the document.

     Args:
       json: the JSON representation of the layer, as produced by [linpipe.Layer.to_json][].
       document: the document whose layers are referenced by the created layer; required
         only when the JSON contains any references.

     Returns:
       a new layer described by the given JSON.

     Raises:
       LinPipeError: if the JSON is invalid, or if a reference cannot be resolved.*/
    static Ref<Layer> create_from_json(LINPIPE_STRING_VIEW json, const Document* document = nullptr) {
      Json parsed = Json::parse(json);
      return Layer::create_from_json(parsed, document);
    }
  }

  %extend {
    /**
     Create a view of the layer matching the given selectors.

     The views of a layer are ordered from the most preferred one, and the first
     view matching the selectors that can be created is returned. A view may accept
     any value of some selector keys (e.g., `ref`) and interpret it itself. The view
     keeps the layer alive.

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`.

     Returns:
       the first view of the layer matching all the selectors.

     Raises:
       LinPipeError: if no view matches the selectors, or if the selectors are invalid.*/
    Ref<const View> create_view(LINPIPE_STRING_VIEW selectors) const { return $self->create_view(parse_selectors(selectors)); }
  }

  /**
   Return the type of the layer.

   Returns:
     the layer type, e.g., `plain_text`.*/
  virtual LINPIPE_STRING_VIEW type() const = 0;

  /**
   Return the name of the layer.

   Returns:
     the name of the layer.*/
  const std::string& name() const;

  /**
   Set the name of the layer.

   Args:
     name: the new name of the layer.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void set_name(LINPIPE_STRING_VIEW name);

  /**
   Return the model which created the layer, empty if unknown.

   Returns:
     the model which created the layer, empty if unknown.*/
  const std::string& model() const;

  /**
   Set the model which created the layer, empty if unknown.

   Args:
     model: the new model which created the layer, empty if unknown.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void set_model(LINPIPE_STRING_VIEW model);

  /**
   Return the license of the layer data, empty if unknown.

   Returns:
     the license of the layer data, empty if unknown.*/
  const std::string& license() const;

  /**
   Set the license of the layer data, empty if unknown.

   Args:
     license: the new license of the layer data, empty if unknown.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void set_license(LINPIPE_STRING_VIEW license);

  /**
   Return the creation time of the layer as an ISO 8601 date-time in UTC (e.g., 2026-01-01T12:00:00Z), empty if unknown.

   The timestamp is set to the current time when the layer is created, unless it is loaded from JSON.

   Returns:
     the creation time of the layer as an ISO 8601 date-time in UTC (e.g., 2026-01-01T12:00:00Z), empty if unknown.*/
  const std::string& timestamp() const;

  /**
   Set the creation time of the layer as an ISO 8601 date-time in UTC (e.g., 2026-01-01T12:00:00Z), empty if unknown.

   Args:
     timestamp: the new creation time of the layer as an ISO 8601 date-time in UTC (e.g., 2026-01-01T12:00:00Z), empty if unknown.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void set_timestamp(LINPIPE_STRING_VIEW timestamp);

  %extend {
    /**
     Return the layers referenced directly by this layer.

     The referenced layers are earlier layers of the same document. The layers
     referenced by these layers are not included; they cannot be deleted from the
     document anyway, because the layers referencing them directly must be deleted
     first.

     Returns:
       a new vector of the referenced layers.*/
    RefVectorHandle<Layer, Document> references() const { return linpipe_layer_references($self->references()); }
  }

  %extend {
    /**
     Check whether the layer matches the given selectors.

     All layers support the `type` (also used when the key is missing), `name`,
     and `model` selectors; specific layers may support additional ones, e.g.,
     the `ref` selectors of [linpipe.TokensLayer][] or the `tagset` selector of
     [linpipe.LabeledTokensLayer][].

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`.

     Returns:
       whether the layer matches all the selectors.*/
    bool matches(LINPIPE_STRING_VIEW selectors) const { return $self->matches(parse_selectors(selectors)); }
  }

  %extend {
    /**
     Format the layer as JSON.

     Args:
       indent: the number of spaces to indent the JSON with; a compact single-line JSON is produced when negative.

     Returns:
       the JSON representation of the layer.*/
    std::string to_json(int indent = -1) const { return $self->to_json().dump(indent); }
  }

  /**
   Format the layer as HTML.

   Returns:
     an HTML representation of the layer.*/
  virtual std::string to_html() const = 0;
};

/**
 A layer containing a plain text.*/
class PlainTextLayer : public Layer {
 public:
  LINPIPE_PYI_SIGNATURE(PlainTextLayer.__init__(name: "str"=""))
  %extend {
    /**
     Create an empty plain text layer.

     Args:
       name: the name of the layer; the layer type is used when empty.*/
    PlainTextLayer(LINPIPE_STRING_VIEW name = "") { return make_ref<PlainTextLayer>(name).release(); }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the text of the layer.

   Returns:
     the text of the layer.*/
  const std::string& text() const;

  /**
   Set the text of the layer.

   Args:
     text: the new text of the layer.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void set_text(LINPIPE_STRING_VIEW text);
};

/**
 A layer containing tokens, optionally referencing the plain text view they
 come from.

 Every token can have a range of byte offsets in the UTF-8 plain text; a token
 equal to the plain text in its range is not stored separately.

 The tokens layer provides a `tokens` view, which accepts the `ref` selectors
 described in [linpipe.TokensView][]; for example, `tokens:ref=layer_name=text`
 selects tokens of the plain text of the layer named `text`. The layer itself
 also matches these `ref` selectors (see [linpipe.Layer.matches][]).*/
class TokensLayer : public Layer {
 public:
  LINPIPE_PYI_SIGNATURE(TokensLayer.__init__(name: "str"="", plain_text_view: "PlainTextView | None"=None))
  %extend {
    /**
     Create an empty tokens layer.

     Args:
       name: the name of the layer; the layer type is used when empty.
       plain_text_view: the plain text view the tokens come from, if any; it must be
         a view of a layer of the same document, which the layer keeps alive.
         It can be set only in the constructor.*/
    TokensLayer(LINPIPE_STRING_VIEW name = "", const PlainTextView* plain_text_view = nullptr) {
      return make_ref<TokensLayer>(name, Ref(plain_text_view)).release();
    }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the plain text view the tokens come from.

   Returns:
     the plain text view the tokens come from, or `None`.*/
  const PlainTextView* plain_text_view() const;

  /**
   Return the number of tokens.

   Returns:
     the number of tokens.*/
  size_t num_tokens() const;

  /**
   Return the token at the given index.

   Negative indices count from the end.

   Args:
     index: the index of the token.

   Returns:
     the token at the given index.

   Raises:
     LinPipeError: if the index is out of range.*/
  LINPIPE_STRING_VIEW token(ptrdiff_t index) const;

  %newobject token_range;
  %extend {
    /**
     Return the range of the token at the given index.

     Negative indices count from the end.

     Args:
       index: the index of the token.

     Returns:
       the range of the token as byte offsets in the UTF-8 plain text, or `None` if
       the token has no range.

     Raises:
       LinPipeError: if the index is out of range.*/
    Range* token_range(ptrdiff_t index) const {
      auto range = $self->token_range(index);
      return range ? new Range(*range) : nullptr;
    }

    /**
     Append a token.

     Args:
       token: the token to append.
       range: the range of the token as byte offsets in the UTF-8 plain text, if any.

     Raises:
       LinPipeError: if the range is invalid or exceeds the plain text, or if
         the layer is in a document.*/
    void add_token(LINPIPE_STRING_VIEW token, const Range* range = nullptr) {
      $self->add_token(token, range ? std::optional<Range>(*range) : std::nullopt);
    }
  }

  /**
   Remove all tokens.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void clear();
};

/**
 A layer containing labels of tokens of a tokens view.

 Every token of the tokens view has a label, which is an empty string for tokens
 without a label. The labels can come from a tagset and can encode spans using
 a span encoding, one of `NONE`, `IOB`, `BIO`, and `NESTED_BIO`, see
 [linpipe.LabeledTokensView.span_encoding][].

 The labeled tokens layer provides a `labeled_tokens` view, which accepts the
 `ref`, `tagset`, and `span_encoding` selectors described in
 [linpipe.LabeledTokensView][]; for example, `labeled_tokens:tagset=upos` selects
 labels of the `upos` tagset. The layer itself also matches these selectors (see
 [linpipe.Layer.matches][]).*/
class LabeledTokensLayer : public Layer {
 public:
  LINPIPE_PYI_SIGNATURE(LabeledTokensLayer.__init__(name: "str", tokens_view: "TokensView", tagset: "str"="", span_encoding: "str"="NONE"))
  %extend {
    /**
     Create a labeled tokens layer without labels.

     The tokens view, the tagset, and the span encoding can be set only in the constructor.

     Args:
       name: the name of the layer; the layer type is used when empty.
       tokens_view: the tokens view the labels belong to; it must be a view of
         a layer of the same document, which the layer keeps alive.
       tagset: the tagset of the labels, empty when unknown.
       span_encoding: the span encoding of the labels, one of `NONE`, `IOB`,
         `BIO`, and `NESTED_BIO`, matched case-insensitively.

     Raises:
       LinPipeError: if the span encoding is not supported.*/
    LabeledTokensLayer(LINPIPE_STRING_VIEW name, const TokensView& tokens_view, LINPIPE_STRING_VIEW tagset = "",
                       LINPIPE_STRING_VIEW span_encoding = "NONE") {
      return make_ref<LabeledTokensLayer>(name, Ref(&tokens_view), tagset,
                                          SpanEncoding::from_name(span_encoding)).release();
    }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the tokens view the labels belong to.

   Returns:
     the tokens view the labels belong to.

   Raises:
     LinPipeError: if the layer has no tokens view, which happens only for
       an empty layer created by [linpipe.Layer.create][].*/
  const TokensView& tokens_view() const;

  /**
   Return the tagset of the labels.

   Returns:
     the tagset of the labels, or an empty string when unknown.*/
  LINPIPE_STRING_VIEW tagset() const;

  %extend {
    /**
     Return the span encoding of the labels.

     Returns:
       the span encoding of the labels, one of `NONE`, `IOB`, `BIO`, and
       `NESTED_BIO`.*/
    LINPIPE_STRING_VIEW span_encoding() const { return LINPIPE_STRING_VIEW($self->span_encoding().name()); }
  }

  /**
   Return the number of tokens.

   Returns:
     the number of tokens of the tokens view.*/
  size_t num_tokens() const;

  /**
   Return the label of the token at the given index.

   Negative indices count from the end.

   Args:
     index: the index of the token.

   Returns:
     the label of the token at the given index, or an empty string if the token has no label.

   Raises:
     LinPipeError: if the index is out of range.*/
  LINPIPE_STRING_VIEW label(ptrdiff_t index) const;

  /**
   Append a label of the next token.

   Args:
     label: the label of the next token, or an empty string if it has no label.

   Raises:
     LinPipeError: if all tokens of the tokens view already have a label, or if
       the layer is in a document.*/
  void add_label(LINPIPE_STRING_VIEW label);

  /**
   Remove all labels.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void clear();
};

/**
 A layer containing segments of tokens of a tokens view, e.g., sentences or paragraphs.

 The segments are non-empty half-open ranges of token indices, which follow
 each other without gaps starting at the first token, so they are added just
 by their ends; the tokens after the end of the last segment belong to no
 segment. Because the segments are ranges of token indices, the tokens and
 the labels of any layer indexed by the same tokens view (e.g.,
 [linpipe.LabeledTokensLayer][]) can be accessed directly by the token indices
 of a segment. The kind of the segments (e.g., `sentences` or `paragraphs`)
 distinguishes different segmentations of the same tokens.

 The token segments layer provides a `token_segments` view, which accepts the
 `ref` and `kind` selectors described in [linpipe.TokenSegmentsView][]; for
 example, `token_segments:kind=sentences` selects sentences, and
 `token_segments:ref=layer_name=words` selects segments of the tokens of the
 layer named `words`. The layer itself also matches these selectors (see
 [linpipe.Layer.matches][]).*/
class TokenSegmentsLayer : public Layer {
 public:
  LINPIPE_PYI_SIGNATURE(TokenSegmentsLayer.__init__(name: "str", tokens_view: "TokensView", kind: "str"=""))
  %extend {
    /**
     Create a token segments layer without segments.

     The tokens view and the kind can be set only in the constructor.

     Args:
       name: the name of the layer; the layer type is used when empty.
       tokens_view: the tokens view the segments consist of; it must be a view of
         a layer of the same document, which the layer keeps alive.
       kind: the kind of the segments (e.g., `sentences` or `paragraphs`), empty when unknown.*/
    TokenSegmentsLayer(LINPIPE_STRING_VIEW name, const TokensView& tokens_view, LINPIPE_STRING_VIEW kind = "") {
      return make_ref<TokenSegmentsLayer>(name, Ref(&tokens_view), kind).release();
    }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the tokens view the segments consist of.

   Returns:
     the tokens view the segments consist of.

   Raises:
     LinPipeError: if the layer has no tokens view, which happens only for
       an empty layer created by [linpipe.Layer.create][].*/
  const TokensView& tokens_view() const;

  /**
   Return the kind of the segments.

   Returns:
     the kind of the segments (e.g., `sentences` or `paragraphs`), or an empty string when unknown.*/
  LINPIPE_STRING_VIEW kind() const;

  /**
   Return the number of segments.

   Returns:
     the number of segments.*/
  size_t num_segments() const;

  /**
   Return the segment at the given index.

   Negative indices count from the end.

   Args:
     index: the index of the segment.

   Returns:
     the segment at the given index, as a half-open range of token indices.

   Raises:
     LinPipeError: if the index is out of range.*/
  Range segment(ptrdiff_t index) const;

  /**
   Return the index of the segment containing the given token.

   Negative indices count from the end of the tokens.

   Args:
     token: the index of the token.

   Returns:
     the index of the segment containing the token.

   Raises:
     LinPipeError: if the token index is out of range, or if the token belongs
       to no segment.*/
  size_t token_to_segment(ptrdiff_t token) const;

  /**
   Append a segment, starting at the end of the last segment (or at the first
   token) and ending before the given token.

   Args:
     end: the token index the segment ends before.

   Raises:
     LinPipeError: if the end does not follow the end of the last segment, or
       exceeds the number of tokens of the tokens view, or if the layer is in
       a document.*/
  void add_segment(size_t end);

  /**
   Remove all segments.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void clear();
};

/**
 A layer containing spans of tokens of a tokens view.

 The spans are half-open ranges of token indices, sorted by their start ascending
 and then by their end descending, so every span precedes the spans nested in it
 (from the outermost to the innermost); empty spans are allowed. Spans may nest
 and overlap; identical spans are allowed and kept in insertion order.

 The token spans layer provides a `token_spans` view, which accepts the `ref`
 selectors described in [linpipe.TokenSpansView][]; for example,
 `token_spans:ref=layer_name=words` selects spans of the tokens of the layer
 named `words`. The layer itself also matches these selectors (see
 [linpipe.Layer.matches][]).*/
class TokenSpansLayer : public Layer {
 public:
  LINPIPE_PYI_SIGNATURE(TokenSpansLayer.__init__(name: "str", tokens_view: "TokensView"))
  %extend {
    /**
     Create a token spans layer without spans.

     The tokens view can be set only in the constructor.

     Args:
       name: the name of the layer; the layer type is used when empty.
       tokens_view: the tokens view the spans belong to; it must be a view of
         a layer of the same document, which the layer keeps alive.*/
    TokenSpansLayer(LINPIPE_STRING_VIEW name, const TokensView& tokens_view) {
      return make_ref<TokenSpansLayer>(name, Ref(&tokens_view)).release();
    }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the tokens view the spans belong to.

   Returns:
     the tokens view the spans belong to.

   Raises:
     LinPipeError: if the layer has no tokens view, which happens only for
       an empty layer created by [linpipe.Layer.create][].*/
  const TokensView& tokens_view() const;

  /**
   Return the number of spans.

   Returns:
     the number of spans.*/
  size_t num_spans() const;

  /**
   Return the span at the given index.

   Negative indices count from the end.

   Args:
     index: the index of the span.

   Returns:
     the span at the given index, as a half-open range of token indices.

   Raises:
     LinPipeError: if the index is out of range.*/
  Range span(ptrdiff_t index) const;

  /**
   Append a span.

   A span identical to the last one is allowed and is placed after it.

   Args:
     span: the span to append, as a half-open range of token indices.

   Raises:
     LinPipeError: if the span is invalid, exceeds the tokens of the tokens view,
       or precedes the last span in the sort order, i.e., it starts before it, or
       starts at the same token and ends after it, or if the layer is in a document.*/
  void add_span(const Range& span);

  /**
   Remove all spans.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void clear();
};

/**
 A layer containing labels of token spans of a token spans view.

 Every span of the token spans view has a label, which is an empty string for
 spans without a label. The labels can come from a tagset. Multiple labelings
 (e.g., named entity types and Wikidata identifiers) can share the same token
 spans.

 The labeled token spans layer provides a `labeled_token_spans` view, which
 accepts the `ref` and `tagset` selectors described in
 [linpipe.LabeledTokenSpansView][]; for example,
 `labeled_token_spans:tagset=conll` selects labels of the `conll` tagset. The
 layer itself also matches these selectors (see [linpipe.Layer.matches][]).*/
class LabeledTokenSpansLayer : public Layer {
 public:
  LINPIPE_PYI_SIGNATURE(LabeledTokenSpansLayer.__init__(name: "str", token_spans_view: "TokenSpansView", tagset: "str"=""))
  %extend {
    /**
     Create a labeled token spans layer without labels.

     The token spans view and the tagset can be set only in the constructor.

     Args:
       name: the name of the layer; the layer type is used when empty.
       token_spans_view: the token spans view the labels belong to; it must be
         a view of a layer of the same document, which the layer keeps alive.
       tagset: the tagset of the labels, empty when unknown.*/
    LabeledTokenSpansLayer(LINPIPE_STRING_VIEW name, const TokenSpansView& token_spans_view, LINPIPE_STRING_VIEW tagset = "") {
      return make_ref<LabeledTokenSpansLayer>(name, Ref(&token_spans_view), tagset).release();
    }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the token spans view the labels belong to.

   Returns:
     the token spans view the labels belong to.

   Raises:
     LinPipeError: if the layer has no token spans view, which happens only for
       an empty layer created by [linpipe.Layer.create][].*/
  const TokenSpansView& token_spans_view() const;

  /**
   Return the tagset of the labels.

   Returns:
     the tagset of the labels, or an empty string when unknown.*/
  LINPIPE_STRING_VIEW tagset() const;

  /**
   Return the number of spans.

   Returns:
     the number of spans of the token spans view.*/
  size_t num_spans() const;

  /**
   Return the label of the span at the given index.

   Negative indices count from the end.

   Args:
     index: the index of the span.

   Returns:
     the label of the span at the given index, or an empty string if the span has no label.

   Raises:
     LinPipeError: if the index is out of range.*/
  LINPIPE_STRING_VIEW label(ptrdiff_t index) const;

  /**
   Append a label of the next span.

   Args:
     label: the label of the next span, or an empty string if it has no label.

   Raises:
     LinPipeError: if all spans of the token spans view already have a label, or
       if the layer is in a document.*/
  void add_label(LINPIPE_STRING_VIEW label);

  /**
   Remove all labels.

   Raises:
     LinPipeError: if the layer is in a document.*/
  void clear();
};
