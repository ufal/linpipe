// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

%{
#include "core/range.h"
%}

%typemap(pytyping) Range, const Range& "Range";
/**
 A half-open range [start, end) of indices.*/
struct Range {
  LINPIPE_PYI_SIGNATURE(Range.__init__(start: "int"=0, end: "int"=0))
  %extend {
    /**
     Create a range.

     Args:
       start: the start of the range.
       end: the end of the range, which is not included in the range.*/
    Range(size_t start = 0, size_t end = 0) { return new Range{start, end}; }

    /**
     Return the start of the range.

     Returns:
       the start of the range.*/
    size_t start() const { return $self->start; }

    /**
     Set the start of the range.

     Args:
       start: the new start of the range.*/
    void set_start(size_t start) { $self->start = start; }

    /**
     Return the end of the range.

     Returns:
       the end of the range, which is not included in the range.*/
    size_t end() const { return $self->end; }

    /**
     Set the end of the range.

     Args:
       end: the new end of the range, which is not included in the range.*/
    void set_end(size_t end) { $self->end = end; }
  }

  /**
   Return the length of the range.

   Returns:
     the number of elements in the range, i.e., `end - start`.*/
  size_t length() const;

#ifdef SWIGPYTHON
  %feature("kwargs", "0") __eq__;
  %feature("kwargs", "0") __ne__;
  %feature("python:compare", "Py_EQ") __eq__;
  %feature("python:compare", "Py_NE") __ne__;
  %feature("python:slot", "tp_repr", functype="reprfunc") __repr__;
  %extend {
    /**
     Check whether the range is equal to the given one.

     Args:
       other: the range to compare to.

     Returns:
       whether both ranges have the same start and end.*/
    bool __eq__(const Range& other) const { return *$self == other; }
    /**
     Check whether the range differs from the given one.

     Args:
       other: the range to compare to.

     Returns:
       whether the ranges differ in start or end.*/
    bool __ne__(const Range& other) const { return *$self != other; }
    /**
     Format the range as a string.

     Returns:
       the range formatted as `Range(start, end)`.*/
    std::string __repr__() const { return fmt::format("Range({}, {})", $self->start, $self->end); }
  }
#endif
};
