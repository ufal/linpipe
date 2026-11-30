// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "lib/doctest/doctest.h"
#include "operations/pipeline_arguments.h"

namespace linpipe {

namespace {

using enum Argument::Type;
using Paths = std::vector<std::filesystem::path>;

const std::vector<OperationDescription>& test_operations() {
  static const std::vector<OperationDescription> operations{
    {
      .name = "load",
      .help = "Load.",
      .options = {{.name = "format", .type = STRING, .default_value = "lif", .help = "Format."}},
      .positional = PositionalDescription{.type = PATH_LIST, .help = "Files."},
    },
    {
      .name = "save",
      .help = "Save.",
      .options = {{.name = "format", .type = STRING, .default_value = "lif", .help = "Format."}},
      .positional = PositionalDescription{.type = PATH_LIST, .help = "Files."},
    },
  };
  return operations;
}

std::vector<OperationArguments> parse(std::initializer_list<std::string_view> tokens) {
  return PipelineArguments::parse(std::span<const std::string_view>(tokens.begin(), tokens.size()), test_operations());
}

} // namespace

TEST_CASE("PipelineArguments::parse") {
  SUBCASE("parses empty token list") {
    CHECK(parse({}).empty());
  }

  SUBCASE("parses two operations") {
    auto result = parse({"-load", "--format", "text", "test.in", "-save", "--format=lif", "test.out"});
    REQUIRE(result.size() == 2);
    CHECK(result[0].operation() == "load");
    CHECK(result[0].get<STRING>("format") == "text");
    CHECK(result[0].positional<PATH_LIST>() == Paths{"test.in"});
    CHECK(result[1].operation() == "save");
    CHECK(result[1].get<STRING>("format") == "lif");
    CHECK(result[1].positional<PATH_LIST>() == Paths{"test.out"});
  }

  SUBCASE("does not split operations in the positional-only mode") {
    auto result = parse({"-load", "in.txt", "--", "-save", "--", "-save", "out.txt"});
    REQUIRE(result.size() == 2);
    CHECK(result[0].positional<PATH_LIST>() == Paths{"in.txt", "-save"});
    CHECK(result[1].positional<PATH_LIST>() == Paths{"out.txt"});
  }

  SUBCASE("splits operations after '--' as a value of a scalar option") {
    auto result = parse({"-load", "--format=--", "-save"});
    REQUIRE(result.size() == 2);
    CHECK(result[0].get<STRING>("format") == "--");
    CHECK(result[1].operation() == "save");
  }

  SUBCASE("throws when the pipeline does not start with an operation") {
    CHECK_THROWS_AS(parse({"test.in", "-load"}), LinPipeError);
    CHECK_THROWS_AS(parse({"--load"}), LinPipeError);
    CHECK_THROWS_AS(parse({"--format", "text", "-load"}), LinPipeError);
    CHECK_THROWS_AS(parse({"-1", "-load"}), LinPipeError);
    CHECK_THROWS_AS(parse({"-", "-load"}), LinPipeError);
    CHECK_THROWS_AS(parse({"--", "-load"}), LinPipeError);
    CHECK_THROWS_AS(parse({"-load=x"}), LinPipeError);
  }

  SUBCASE("throws on unknown operations with a suggestion") {
    CHECK_THROWS_WITH_AS(parse({"-lod"}), "Unknown operation '-lod'; did you mean '-load'?", LinPipeError);
    CHECK_THROWS_WITH_AS(parse({"-load", "-xyz"}), "Unknown operation '-xyz'", LinPipeError);
  }
}

TEST_CASE("PipelineArguments::find_operation") {
  CHECK(&PipelineArguments::find_operation(test_operations(), "save") == test_operations().data() + 1);
  CHECK_THROWS_WITH_AS(PipelineArguments::find_operation(test_operations(), "sav"), "Unknown operation '-sav'; did you mean '-save'?", LinPipeError);
}

TEST_CASE("PipelineArguments::tokenize") {
  using Tokens = std::vector<std::string>;

  SUBCASE("tokenizes empty and whitespace-only description") {
    CHECK(PipelineArguments::tokenize("").empty());
    CHECK(PipelineArguments::tokenize(" \t\n\r ").empty());
  }

  SUBCASE("splits on any whitespace") {
    CHECK(PipelineArguments::tokenize("  -load\t--format\ntext\r\ntest.in ") == Tokens{"-load", "--format", "text", "test.in"});
  }

  SUBCASE("groups quoted whitespace into one token") {
    CHECK(PipelineArguments::tokenize("-load \"/tmp/my file.txt\"") == Tokens{"-load", "/tmp/my file.txt"});
  }

  SUBCASE("handles quotes inside a token") {
    CHECK(PipelineArguments::tokenize("--title=\"a b\" a\"b c\"d") == Tokens{"--title=a b", "ab cd"});
  }

  SUBCASE("handles escapes inside and outside quotes") {
    auto description = R"("say \"hi\"" "a\\b" a\"b)"sv;  // factored-out to sidestep VC++ escaped-strings-in-stringize bug
    CHECK(PipelineArguments::tokenize(description) == Tokens{"say \"hi\"", "a\\b", "a\"b"});
  }

  SUBCASE("keeps other backslashes literal") {
    auto description = R"(C:\dir "C:\dir" C:\dir\)"sv;  // factored-out to sidestep VC++ escaped-strings-in-stringize bug
    CHECK(PipelineArguments::tokenize(description) == Tokens{"C:\\dir", "C:\\dir", "C:\\dir\\"});
  }

  SUBCASE("keeps empty quoted tokens") {
    CHECK(PipelineArguments::tokenize("\"\" a \"\"") == Tokens{"", "a", ""});
  }

  SUBCASE("groups single-quoted whitespace into one token") {
    CHECK(PipelineArguments::tokenize("-load '/tmp/my file.txt'") == Tokens{"-load", "/tmp/my file.txt"});
  }
}

TEST_CASE("PipelineArguments tokenize + parse") {
  auto tokens = PipelineArguments::tokenize(R"(-load "/tmp/my file.txt" --format "a -b" -save --format="c -d" out.txt)");
  std::vector<std::string_view> views(tokens.begin(), tokens.end());
  auto result = PipelineArguments::parse(views, test_operations());
  REQUIRE(result.size() == 2);
  CHECK(result[0].get<STRING>("format") == "a -b");
  CHECK(result[0].positional<PATH_LIST>() == Paths{"/tmp/my file.txt"});
  CHECK(result[1].get<STRING>("format") == "c -d");
  CHECK(result[1].positional<PATH_LIST>() == Paths{"out.txt"});
}

} // namespace linpipe
