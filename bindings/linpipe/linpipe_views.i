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
#include "views/plain_text_view.h"
#include "views/tokens_view.h"
%}

// Defined before the View and Layer classes, whose references methods return it.
class Layer;
LINPIPE_PTR_VECTOR(LayerReferences, Layer, "A vector of references to layers.");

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
   Return the layers the view refers to.

   The referenced layers are the layer of the view and any other layers the view
   depends on, which are layers of the same document, so the document must outlive them.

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
       the range of the token in bytes of the plain text, or `None` if the token has no range.

     Raises:
       LinPipeError: if the index is out of range.*/
    Range* token_range(ptrdiff_t index) const {
      auto range = $self->token_range(index);
      return range ? new Range(*range) : nullptr;
    }
  }
};
