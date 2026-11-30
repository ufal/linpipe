// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "lib/doctest/doctest.h"
#include "operations/operation_help.h"

namespace linpipe {

namespace {

using enum Argument::Type;

const std::vector<OperationDescription>& test_operations() {
  static const std::vector<OperationDescription> operations{
    {
      .name = "load",
      .help = "Load documents from the given files, or from the standard input if no files are given.",
      .options = {{.name = "format", .type = STRING, .default_value = "lif", .help = "Format."}},
      .positional = PositionalDescription{.type = PATH_LIST, .help = "Files."},
    },
    {
      .name = "tokenize",
      .help = "Tokenize the documents, splitting both sentences and words.\n"
              "\n"
              "The second paragraph is not shown in the overview.",
      .options = {
        {.name = "sentences", .type = BOOL, .default_value = "true", .help = "Split sentences."},
        {.name = "batch_size", .type = INT, .help = "Number of documents processed at once, which can be\nquite large."},
        {.name = "exceptions", .type = STRING_LIST, .default_value = "", .help = "Words that are never split."},
      },
    },
  };
  return operations;
}

} // namespace

TEST_CASE("OperationHelp::overview") {
  std::string_view operations =
      "Operations:\n"
      "  -load      Load documents from the given files, or from the standard input if\n"
      "             no files are given.\n"
      "  -tokenize  Tokenize the documents, splitting both sentences and words.\n"
      "\n";
  CHECK(OperationHelp::overview(test_operations()).find(operations) != std::string::npos);
}

TEST_CASE("OperationHelp::operation") {
  CHECK(OperationHelp::operation(test_operations()[0]) ==
        "Usage: linpipe -load [options] [PATH...]\n"
        "\n"
        "Load documents from the given files, or from the standard input if no files are\n"
        "given.\n"
        "\n"
        "Options:\n"
        "  --format=STRING (default: lif)\n"
        "      Format.\n"
        "\n"
        "Positional arguments:\n"
        "  PATH...\n"
        "      Files.\n");

  CHECK(OperationHelp::operation(test_operations()[1]) ==
        "Usage: linpipe -tokenize [options]\n"
        "\n"
        "Tokenize the documents, splitting both sentences and words.\n"
        "\n"
        "The second paragraph is not shown in the overview.\n"
        "\n"
        "Options:\n"
        "  --[no_]sentences (default: true)\n"
        "      Split sentences.\n"
        "  --batch_size=INT\n"
        "      Number of documents processed at once, which can be quite large.\n"
        "  --exceptions STRING... (default: \"\")\n"
        "      Words that are never split.\n");
}

TEST_CASE("OperationHelp reflows paragraphs and items") {
  CHECK(OperationHelp::operation({
          .name = "x",
          .help = "A paragraph long enough to be wrapped to two lines, because it has more than eighty characters.\n"
                  "\n"
                  "Items:\n"
                  "- the first item, again long enough to be wrapped to two lines, having over eighty characters;\n"
                  "- the second\n"
                  "  item.",
          .options = {},
        }) ==
        "Usage: linpipe -x\n"
        "\n"
        "A paragraph long enough to be wrapped to two lines, because it has more than\n"
        "eighty characters.\n"
        "\n"
        "Items:\n"
        "- the first item, again long enough to be wrapped to two lines, having over\n"
        "  eighty characters;\n"
        "- the second item.\n");
}

} // namespace linpipe
