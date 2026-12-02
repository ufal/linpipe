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
%}

/**
 A base class of all LinPipe views.

 A view provides access to the data of a layer; it refers to the layer,
 so the layer must outlive it.*/
class View {
 public:
  /**
   Return the type of the view.

   Returns:
     the view type, e.g., `plain_text`.*/
  virtual LINPIPE_STRING_VIEW type() const = 0;

  /**
   Return the layer underlying the view.

   Returns:
     the layer the view provides access to, or `None` if the view is not backed by a single layer.*/
  const Layer* layer() const;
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
