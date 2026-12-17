// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#pragma once

#include "common.h"

namespace linpipe {

// The encoding of spans in token labels.
class SpanEncoding {
 public:
  // An unscoped enum, so that the values are available as SpanEncoding::NONE etc.
  enum Value {  // NOLINT(cppcoreguidelines-use-enum-class)
    NONE,  // the labels do not encode spans
    IOB,   // the IOB1 scheme, a span starts with I- unless it directly follows a span of the same label, then with B-
    BIO,   // the IOB2 scheme, every span starts with B-
    NESTED_BIO,  // nested spans, every label is a "|"-separated list of BIO labels, from the outermost span to the innermost
  };

  constexpr SpanEncoding(Value value) : value_(value) {}
  constexpr operator Value() const { return value_; }

  // The names are matched ASCII case-insensitively.
  static SpanEncoding from_name(std::string_view name);
  std::string_view name() const;

 private:
  Value value_;
};

} // namespace linpipe
