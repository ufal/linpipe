// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

%{
#include "core/corpus.h"
%}

/**
 A corpus, i.e., a sequence of documents, which it keeps alive.*/
class Corpus {
 public:
  %extend {
    /// Create an empty corpus.
    Corpus() { return make_ref<Corpus>().release(); }

    /**
     Return the documents of the corpus.

     The returned vector is the vector of the corpus itself, so it reflects later
     changes of the corpus and its changes modify the corpus.

     Returns:
       the vector of the documents of the corpus.*/
    RefVectorHandle<Document, Corpus> documents() { return RefVectorHandle<Document, Corpus>::borrow(*$self, $self->documents, false); }
  }
};
