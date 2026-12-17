// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "core/span_encoding.h"
#include "lib/doctest/doctest.h"

namespace linpipe {

TEST_CASE("SpanEncoding") {
  for (SpanEncoding span_encoding : {SpanEncoding::NONE, SpanEncoding::IOB, SpanEncoding::BIO, SpanEncoding::NESTED_BIO})
    CHECK(SpanEncoding::from_name(span_encoding.name()) == span_encoding);
  CHECK(SpanEncoding(SpanEncoding::BIO).name() == "BIO");
  CHECK(SpanEncoding::from_name("none") == SpanEncoding::NONE);
  CHECK(SpanEncoding::from_name("iob") == SpanEncoding::IOB);
  CHECK(SpanEncoding::from_name("Bio") == SpanEncoding::BIO);
  CHECK(SpanEncoding(SpanEncoding::NESTED_BIO).name() == "nested_BIO");
  CHECK(SpanEncoding::from_name("NESTED_bio") == SpanEncoding::NESTED_BIO);
  for (const auto* name : {"", "IOB1", "IOB2", "BILOU", "nested", "nested_IOB", "nestedBIO"})
    CHECK_THROWS_WITH_AS(SpanEncoding::from_name(name), doctest::Contains("Unsupported span encoding"), LinPipeError);
}

} // namespace linpipe
