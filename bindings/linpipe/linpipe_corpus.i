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

%{
static RefVectorHandle<Document, Corpus>* Corpus_documents_get(Corpus* corpus) {
  return new RefVectorHandle<Document, Corpus>(RefVectorHandle<Document, Corpus>::borrow(*corpus, corpus->documents, false));
}
%}
%newobject Corpus::documents;

/**
 A corpus, i.e., a sequence of documents, which it keeps alive.*/
class Corpus {
 public:
  %extend {
    /// Create an empty corpus.
    Corpus() { return make_ref<Corpus>().release(); }

    %immutable documents;
    /**
     The documents of the corpus.

     It is the vector of the corpus itself, so it reflects later changes of the
     corpus and its changes modify the corpus.*/
    RefVectorHandle<Document, Corpus> documents;
  }
};
