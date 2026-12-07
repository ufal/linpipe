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
#include "layers/token_spans_layer.h"
#include "layers/tokens_layer.h"
#include "lib/json/json.h"
%}

class Document;
%typemap(pytyping) const Document* document "Document | None";
/**
 A base class of all LinPipe layers.

 A layer can reference earlier layers of the same document. The layer objects
 come in three kinds:

 - standalone layers, created by the constructors, [linpipe.Layer.create][],
   [linpipe.Layer.create_from_json][], or returned by [linpipe.Document.del_layer][],
   which are owned by the object itself and can be modified;
 - layers of a document, returned by [linpipe.Document.add_layer][],
   [linpipe.Document.get_layer][], and [linpipe.Document.layers][], which are owned
   by the document, so the document must outlive them, and must not be modified;
 - referenced layers, returned by [linpipe.Layer.references][], which are owned by
   the document of the referencing layer, so the document must outlive them, and
   must not be modified.*/
class Layer {
 public:
  LINPIPE_PYI_SIGNATURE(Layer.create(type: "str", name: "str"=""))
  %newobject create;
  %extend {
    /**
     Create a new layer of the given type.

     Args:
       type: the type of the layer to create, e.g., `plain_text`.
       name: the name of the layer; the layer type is used when empty.

     Returns:
       a new layer of the given type.*/
    static Layer* create(LINPIPE_STRING_VIEW type, LINPIPE_STRING_VIEW name = "") { return Layer::create(type, name).release(); }
  }

  %newobject create_from_json;
  %extend {
    /**
     Create a new layer from its JSON representation.

     The references to other layers and their views are stored in the JSON using
     layer names, which are resolved to the layers of the given document; the
     document must therefore outlive the created layer.

     Args:
       json: the JSON representation of the layer, as produced by [linpipe.Layer.to_json][].
       document: the document whose layers are referenced by the created layer; required
         only when the JSON contains any references.

     Returns:
       a new layer described by the given JSON.

     Raises:
       LinPipeError: if the JSON is invalid, or if a reference cannot be resolved.*/
    static Layer* create_from_json(LINPIPE_STRING_VIEW json, const Document* document = nullptr) {
      Json parsed = Json::parse(json);
      return Layer::create_from_json(parsed, document).release();
    }
  }

  %newobject create_view;
  %extend {
    /**
     Create a view of the layer matching the given selectors.

     The views of a layer are ordered from the most preferred one, and the first
     view matching the selectors that can be created is returned. A view may accept
     any value of some selector keys (e.g., `ref`) and interpret it itself, possibly
     using the given document. The view refers to the layer, so the layer must
     outlive it.

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`.
       document: the document of the layer, used by the views interpreting the selector values;
         required only by the views that need it.

     Returns:
       the first view of the layer matching all the selectors.

     Raises:
       LinPipeError: if no view matches the selectors, if the selectors are invalid, or if
         a view requires a document that is not given.*/
    View* create_view(LINPIPE_STRING_VIEW selectors, const Document* document = nullptr) const {
      return $self->create_view(parse_selectors(selectors), document).release();
    }
  }

  /**
   Return the type of the layer.

   Returns:
     the layer type, e.g., `plain_text`.*/
  virtual LINPIPE_STRING_VIEW type() const = 0;

  /// The name of the layer.
  std::string name;
  /// The model which created the layer, if any.
  std::string model;
  /// The license of the layer data, if any.
  std::string license;
  /// The creation time of the layer as an ISO 8601 date-time in UTC, e.g., 2026-01-01T12:00:00Z.
  std::string timestamp;

  /**
   Return the layers referenced directly by this layer.

   The referenced layers are earlier layers of the same document, so the
   document must outlive them. The layers referenced by these layers are not
   included; they cannot be deleted from the document anyway, because the
   layers referencing them directly must be deleted first.

   Returns:
     the non-null referenced layers.*/
  std::vector<const Layer*> references() const;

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
  /**
   Create an empty plain text layer.

   Args:
     name: the name of the layer; the layer type is used when empty.*/
  explicit PlainTextLayer(LINPIPE_STRING_VIEW name = "");

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /// The text of the layer.
  std::string text;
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
         a view of a layer of the same document. The layer keeps its own copy of
         the view, re-created from [linpipe.View.layer][] and [linpipe.View.selectors][].
         It can be set only in the constructor.*/
    TokensLayer(LINPIPE_STRING_VIEW name = "", const PlainTextView* plain_text_view = nullptr) {
      return new TokensLayer(name, plain_text_view ? plain_text_view->layer().create_view<PlainTextView>(plain_text_view->selectors()) : nullptr);
    }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the plain text view the tokens come from.

   Returns:
     the plain text view the tokens come from, which is owned by the layer, or `None`.*/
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
       LinPipeError: if the range is invalid or exceeds the plain text.*/
    void add_token(LINPIPE_STRING_VIEW token, const Range* range = nullptr) {
      $self->add_token(token, range ? std::optional<Range>(*range) : std::nullopt);
    }
  }

  /// Remove all tokens.
  void clear();
};

/**
 A layer containing labels of tokens of a tokens view.

 Every token of the tokens view has a label, which is an empty string for tokens
 without a label. The labels can come from a tagset and can encode spans using
 a span encoding, one of `NONE`, `IOB`, and `BIO`, see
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
         a layer of the same document. The layer keeps its own copy of the view,
         re-created from [linpipe.View.layer][] and [linpipe.View.selectors][].
       tagset: the tagset of the labels, empty when unknown.
       span_encoding: the span encoding of the labels, one of `NONE`, `IOB`,
         and `BIO`, matched case-insensitively.

     Raises:
       LinPipeError: if the span encoding is not supported.*/
    LabeledTokensLayer(LINPIPE_STRING_VIEW name, const TokensView& tokens_view, LINPIPE_STRING_VIEW tagset = "",
                       LINPIPE_STRING_VIEW span_encoding = "NONE") {
      return new LabeledTokensLayer(name, tokens_view.layer().create_view<TokensView>(tokens_view.selectors()), tagset,
                                    SpanEncoding::from_name(span_encoding));
    }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the tokens view the labels belong to.

   Returns:
     the tokens view the labels belong to, which is owned by the layer.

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
       the span encoding of the labels, one of `NONE`, `IOB`, and `BIO`.*/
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
     LinPipeError: if all tokens of the tokens view already have a label.*/
  void add_label(LINPIPE_STRING_VIEW label);

  /// Remove all labels.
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
         a layer of the same document. The layer keeps its own copy of the view,
         re-created from [linpipe.View.layer][] and [linpipe.View.selectors][].*/
    TokenSpansLayer(LINPIPE_STRING_VIEW name, const TokensView& tokens_view) {
      return new TokenSpansLayer(name, tokens_view.layer().create_view<TokensView>(tokens_view.selectors()));
    }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the tokens view the spans belong to.

   Returns:
     the tokens view the spans belong to, which is owned by the layer.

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
       starts at the same token and ends after it.*/
  void add_span(const Range& span);

  /// Remove all spans.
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
         a view of a layer of the same document. The layer keeps its own copy of
         the view, re-created from [linpipe.View.layer][] and [linpipe.View.selectors][].
       tagset: the tagset of the labels, empty when unknown.*/
    LabeledTokenSpansLayer(LINPIPE_STRING_VIEW name, const TokenSpansView& token_spans_view, LINPIPE_STRING_VIEW tagset = "") {
      return new LabeledTokenSpansLayer(name, token_spans_view.layer().create_view<TokenSpansView>(token_spans_view.selectors()), tagset);
    }
  }

  LINPIPE_STRING_VIEW type() const;
  std::string to_html() const;

  /**
   Return the token spans view the labels belong to.

   Returns:
     the token spans view the labels belong to, which is owned by the layer.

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
     LinPipeError: if all spans of the token spans view already have a label.*/
  void add_label(LINPIPE_STRING_VIEW label);

  /// Remove all labels.
  void clear();
};

LINPIPE_UNIQUE_PTR_VECTOR(Layers, Layer, "A vector of layers.");
