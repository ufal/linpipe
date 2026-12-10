// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

%{
#include "core/view.h"
#include "views/labeled_token_spans_view.h"
#include "views/labeled_tokens_view.h"
#include "views/plain_text_view.h"
#include "views/token_spans_view.h"
#include "views/tokens_view.h"
%}

// Defined before the View and Layer classes, whose references and to_layer methods return them.
class Layer;
LINPIPE_PTR_VECTOR(LayerReferences, Layer, "A vector of references to layers.");
LINPIPE_UNIQUE_PTR_VECTOR(Layers, Layer, "A vector of layers.");

/**
 A base class of all LinPipe views.

 A view provides access to the data of the layer it was created from
 (see [linpipe.Layer.create_view][]); it refers to the layer, so the layer
 must outlive it.*/
class View {
 public:
  /**
   Return the type of the view.

   Returns:
     the view type, e.g., `plain_text`.*/
  virtual LINPIPE_STRING_VIEW type() const = 0;

  /**
   Return the layer the view was created from.

   Returns:
     a reference to the layer the view provides access to, which must not be modified.*/
  const Layer& layer() const;

  /**
   Return the layers the view refers to directly.

   The referenced layers are the layer of the view and any other layers the view
   depends on that are not referenced by its layer; the layers referenced by these
   layers are not included. They are layers of the same document, so the document
   must outlive them.

   Returns:
     the non-null referenced layers.*/
  virtual std::vector<const Layer*> references() const;

  %extend {
    /**
     Return the canonical selectors of the view.

     Returns:
       the selectors re-creating an equivalent view of [linpipe.View.layer][]
       by [linpipe.Layer.create_view][], in the syntax accepted by it.*/
    std::string selectors() const { return fmt::to_string($self->selectors()); }

    /**
     Check whether the view matches the given selectors.

     The selectors whose key starts with `layer_` must match the layer of the view
     (with the prefix removed, e.g., `layer_name=text`), every other selector must
     match one of the [linpipe.View.selectors][] with the same key, where a missing
     key means `type`; specific views may support additional selectors, e.g.,
     the `ref` selectors of [linpipe.TokensView][].

     Args:
       selectors: colon-separated `key=value` or `value` selectors, where a missing key means `type`;
         a literal colon is written as `::`.

     Returns:
       whether the view matches all the selectors.

     Raises:
       LinPipeError: if the selectors are invalid.*/
    bool matches(LINPIPE_STRING_VIEW selectors) const { return $self->matches(parse_selectors(selectors)); }
  }

  %newobject to_layer;
  %extend {
    /**
     Create new layers providing an equivalent view.

     The new layers are in topological order: the last one provides the equivalent view,
     and every layer may refer to the earlier ones, so they should be added to a document
     by [linpipe.Document.add_layers][]. All of them have the default name of their type
     (made unique by the document when added), and the model, license, and timestamp of
     [linpipe.View.layer][].

     The result is a shallow copy: the views this view refers to (e.g.,
     [linpipe.TokensView.plain_text_view][]) are re-created from the same layers, which
     are not copied, so their document must outlive the new layers. However, the referred
     views provided by [linpipe.View.layer][] itself (e.g., the token spans of labeled
     token spans provided by a labeled tokens layer) are converted to the earlier new
     layers, so the new layers do not depend on [linpipe.View.layer][]; the views
     referring to the earlier new layers then have their canonical selectors.

     Returns:
       the new standalone layers, the last of which provides a view equivalent to this view.*/
    std::vector<std::unique_ptr<Layer>>* to_layer() const { return new std::vector<std::unique_ptr<Layer>>($self->to_layer()); }
  }
};

/**
 A view providing a plain text.*/
class PlainTextView : public View {
 public:
  /**
   Return the plain text.

   Returns:
     the text of the underlying layer.*/
  virtual LINPIPE_STRING_VIEW text() const = 0;
};

%typemap(pytyping) const PlainTextView* plain_text_view "PlainTextView | None";
/**
 A view providing tokens.

 Additionally to its canonical selectors, the view matches any number of `ref`
 selectors, whose values are selectors its plain text view must match (see
 [linpipe.View.matches][]); for example, `ref=layer_name=text` matches tokens of
 the plain text of the layer named `text`, and a literal colon in the value is
 written as `::`, e.g., `ref=layer_name=text::plain_text`.*/
class TokensView : public View {
 public:
  /**
   Return the plain text view the tokens come from.

   Returns:
     the plain text view the tokens come from, which is valid as long as the layer
     of the view, or `None`.*/
  virtual const PlainTextView* plain_text_view() const = 0;

  /**
   Return the number of tokens.

   Returns:
     the number of tokens of the underlying layer.*/
  virtual size_t num_tokens() const = 0;

  /**
   Return the token at the given index.

   Negative indices count from the end.

   Args:
     index: the index of the token.

   Returns:
     the token at the given index.

   Raises:
     LinPipeError: if the index is out of range.*/
  virtual LINPIPE_STRING_VIEW token(ptrdiff_t index) const = 0;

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
  }
};

%typemap(pytyping) const TokensView& tokens_view "TokensView";
/**
 A view providing labels of tokens.

 The labels are indexed by the tokens of a tokens view; every token has
 a label, which is an empty string for tokens without a label. The labels can
 come from a tagset and can encode spans using a span encoding.

 Additionally to its canonical selectors, the view matches any number of `ref`
 selectors, whose values are selectors its tokens view must match (see
 [linpipe.View.matches][]); for example, `ref=layer_name=words` matches labels
 of the tokens of the layer named `words`, and a literal colon in the value is
 written as `::`, e.g., `ref=layer_name=words::tokens`. The canonical selectors
 contain the `tagset` when not empty and the `span_encoding` when not `NONE`
 (see [linpipe.LabeledTokensView.span_encoding][]), but the `tagset` and
 `span_encoding` selectors are matched against the properties of the view, so
 they match also these default values. For example, `labeled_tokens:tagset=upos`
 matches labels of the `upos` tagset, `labeled_tokens:tagset=` labels without
 a tagset, and `labeled_tokens:span_encoding=NONE` labels not encoding spans.*/
class LabeledTokensView : public View {
 public:
  /**
   Return the tokens view the labels belong to.

   Returns:
     the tokens view the labels belong to, which is valid as long as the layer
     of the view.

   Raises:
     LinPipeError: if the layer has no tokens view, which happens only for
       an empty layer created by [linpipe.Layer.create][].*/
  virtual const TokensView& tokens_view() const = 0;

  /**
   Return the tagset of the labels.

   Returns:
     the tagset of the labels, or an empty string when unknown.*/
  virtual LINPIPE_STRING_VIEW tagset() const = 0;

  %extend {
    /**
     Return the span encoding of the labels.

     The supported span encodings are `NONE` (the labels do not encode spans),
     `IOB` (the IOB1 scheme, where a span starts with `I-` unless it directly
     follows a span of the same label, then with `B-`), and `BIO` (the IOB2
     scheme, where every span starts with `B-`).

     Returns:
       the span encoding of the labels, one of `NONE`, `IOB`, and `BIO`.*/
    LINPIPE_STRING_VIEW span_encoding() const { return LINPIPE_STRING_VIEW($self->span_encoding().name()); }
  }

  /**
   Return the number of tokens.

   Returns:
     the number of tokens of the tokens view.*/
  virtual size_t num_tokens() const = 0;

  /**
   Return the label of the token at the given index.

   Negative indices count from the end.

   Args:
     index: the index of the token.

   Returns:
     the label of the token at the given index, or an empty string if the token has no label.

   Raises:
     LinPipeError: if the index is out of range.*/
  virtual LINPIPE_STRING_VIEW label(ptrdiff_t index) const = 0;
};

/**
 A view providing spans of tokens.

 The spans are half-open ranges of token indices of a tokens view, sorted by
 their start ascending and then by their end descending, so every span precedes
 the spans nested in it (from the outermost to the innermost); empty spans are
 allowed. Spans may nest and overlap; identical spans are allowed and kept in
 insertion order.

 Additionally to its canonical selectors, the view matches any number of `ref`
 selectors, whose values are selectors its tokens view must match (see
 [linpipe.View.matches][]); for example, `ref=layer_name=words` matches spans
 of the tokens of the layer named `words`, and a literal colon in the value is
 written as `::`, e.g., `ref=layer_name=words::tokens`.*/
class TokenSpansView : public View {
 public:
  /**
   Return the tokens view the spans belong to.

   Returns:
     the tokens view the spans belong to, which is valid as long as the layer
     of the view.

   Raises:
     LinPipeError: if the layer has no tokens view, which happens only for
       an empty layer created by [linpipe.Layer.create][].*/
  virtual const TokensView& tokens_view() const = 0;

  /**
   Return the number of spans.

   Returns:
     the number of spans.*/
  virtual size_t num_spans() const = 0;

  /**
   Return the span at the given index.

   Negative indices count from the end.

   Args:
     index: the index of the span.

   Returns:
     the span at the given index, as a half-open range of token indices.

   Raises:
     LinPipeError: if the index is out of range.*/
  virtual Range span(ptrdiff_t index) const = 0;
};

%typemap(pytyping) const TokenSpansView& token_spans_view "TokenSpansView";
/**
 A view providing labels of token spans.

 The labels are indexed by the spans of a token spans view; every span has
 a label, which is an empty string for spans without a label. The labels can
 come from a tagset. Multiple labelings (e.g., named entity types and Wikidata
 identifiers) can share the same token spans.

 Additionally to its canonical selectors, the view matches any number of `ref`
 selectors, whose values are selectors its token spans view must match (see
 [linpipe.View.matches][]); for example, `ref=layer_name=entities` matches labels
 of the spans of the layer named `entities`, and `ref=ref=layer_name=words`
 matches labels of the spans of the tokens of the layer named `words`. The
 canonical selectors contain the `tagset` when not empty, but the `tagset`
 selector is matched against the property of the view, so it matches also the
 empty tagset. For example, `labeled_token_spans:tagset=conll` matches labels of
 the `conll` tagset, and `labeled_token_spans:tagset=` labels without a tagset.*/
class LabeledTokenSpansView : public View {
 public:
  /**
   Return the token spans view the labels belong to.

   Returns:
     the token spans view the labels belong to, which is valid as long as the
     layer of the view.

   Raises:
     LinPipeError: if the layer has no token spans view, which happens only for
       an empty layer created by [linpipe.Layer.create][].*/
  virtual const TokenSpansView& token_spans_view() const = 0;

  /**
   Return the tagset of the labels.

   Returns:
     the tagset of the labels, or an empty string when unknown.*/
  virtual LINPIPE_STRING_VIEW tagset() const = 0;

  /**
   Return the number of spans.

   Returns:
     the number of spans of the token spans view.*/
  virtual size_t num_spans() const = 0;

  /**
   Return the label of the span at the given index.

   Negative indices count from the end.

   Args:
     index: the index of the span.

   Returns:
     the label of the span at the given index, or an empty string if the span has no label.

   Raises:
     LinPipeError: if the index is out of range.*/
  virtual LINPIPE_STRING_VIEW label(ptrdiff_t index) const = 0;
};
