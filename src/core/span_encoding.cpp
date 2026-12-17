// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "core/span_encoding.h"
#include "utils/str_icase.h"

namespace linpipe {

SpanEncoding SpanEncoding::from_name(std::string_view name) {
  if (str_ascii_icase_eq(name, "NONE")) return SpanEncoding::NONE;
  if (str_ascii_icase_eq(name, "IOB")) return SpanEncoding::IOB;
  if (str_ascii_icase_eq(name, "BIO")) return SpanEncoding::BIO;
  if (str_ascii_icase_eq(name, "nested_BIO")) return SpanEncoding::NESTED_BIO;
  throw LinPipeError("Unsupported span encoding '{}'", name);
}

std::string_view SpanEncoding::name() const {
  switch (value_) {
    case SpanEncoding::NONE:
      return "NONE";
    case SpanEncoding::IOB:
      return "IOB";
    case SpanEncoding::BIO:
      return "BIO";
    case SpanEncoding::NESTED_BIO:
      return "nested_BIO";
  }
  throw LinPipeError("Unsupported span encoding value '{}'", static_cast<int>(value_));
}

} // namespace linpipe
