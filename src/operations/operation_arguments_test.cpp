// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include <variant>

#include "lib/doctest/doctest.h"
#include "operations/operation_arguments.h"

namespace linpipe {

namespace {

using enum Argument::Type;
using Paths = std::vector<std::filesystem::path>;
using Strings = std::vector<std::string>;

const OperationDescription& load_operation() {
  static const OperationDescription operation{
    .name = "load",
    .help = "Load.",
    .options = {{.name = "format", .type = STRING, .default_value = "lif", .help = "Format."}},
    .positional = PositionalDescription{.type = PATH_LIST, .help = "Files."},
  };
  return operation;
}

const OperationDescription& tag_operation() {
  static const OperationDescription operation{
    .name = "tag",
    .help = "Tag.",
    .options = {
      {.name = "verbose", .type = BOOL, .default_value = "false", .help = "Verbose."},
      {.name = "lowercase", .type = BOOL, .help = "Lowercase."},
      {.name = "margin", .type = INT, .default_value = "0", .help = "Margin."},
      {.name = "threshold", .type = FLOAT, .help = "Threshold."},
      {.name = "name", .type = STRING, .help = "Name."},
      {.name = "model", .type = PATH, .default_value = "", .help = "Model."},
      {.name = "ids", .type = INT_LIST, .default_value = "", .help = "Ids."},
      {.name = "scales", .type = FLOAT_LIST, .help = "Scales."},
      {.name = "labels", .type = STRING_LIST, .default_value = "a 'b c'", .help = "Labels."},
      {.name = "models", .type = PATH_LIST, .help = "Models."},
    },
    .positional = PositionalDescription{.type = STRING_LIST, .help = "Strings."},
  };
  return operation;
}

const OperationDescription& noargs_operation() {
  static const OperationDescription operation{
    .name = "noargs",
    .help = "No arguments.",
    .options = {},
  };
  return operation;
}

// Parses all tokens, which must not contain another operation.
OperationArguments parse(const OperationDescription& operation, std::initializer_list<std::string_view> tokens) {
  size_t position = 0;
  auto result = OperationArguments::parse(operation, std::span<const std::string_view>(tokens.begin(), tokens.size()), position);
  REQUIRE(position == tokens.size());
  return result;
}

// Returns the position where the parsing stopped.
size_t parse_until(const OperationDescription& operation, std::initializer_list<std::string_view> tokens) {
  size_t position = 0;
  OperationArguments::parse(operation, std::span<const std::string_view>(tokens.begin(), tokens.size()), position);
  return position;
}

} // namespace

TEST_CASE("OperationArguments::parse") {
  SUBCASE("parses operation without arguments and fills defaults") {
    auto load = parse(load_operation(), {});
    CHECK(load.operation() == "load");
    CHECK(load.get<STRING>("format") == "lif");
    CHECK(load.positional<PATH_LIST>().empty());
  }

  SUBCASE("parses options and positional arguments") {
    auto load = parse(load_operation(), {"--format", "text", "test.in"});
    CHECK(load.get<STRING>("format") == "text");
    CHECK(load.positional<PATH_LIST>() == Paths{"test.in"});
  }

  SUBCASE("preserves order of interleaved positional arguments") {
    auto load = parse(load_operation(), {"first.in", "--format", "conll-2003", "second.in"});
    CHECK(load.get<STRING>("format") == "conll-2003");
    CHECK(load.positional<PATH_LIST>() == Paths{"first.in", "second.in"});
  }

  SUBCASE("stops at the next operation") {
    CHECK(parse_until(load_operation(), {"--format", "x", "a", "-save", "b"}) == 3);
    CHECK(parse_until(tag_operation(), {"--labels", "a", "-save"}) == 2);
    CHECK(parse_until(tag_operation(), {"--", "-save", "--", "-save"}) == 3);
    CHECK(parse_until(tag_operation(), {"--", "-save"}) == 2);
  }

  SUBCASE("later option wins") {
    CHECK(parse(load_operation(), {"--format", "text", "--format=lif"}).get<STRING>("format") == "lif");
    CHECK(parse(tag_operation(), {"--labels", "a", "b", "--labels", "c"}).get<STRING_LIST>("labels") == Strings{"c"});
  }

  SUBCASE("fills defaults only for options with a default value") {
    auto tag = parse(tag_operation(), {});
    CHECK(tag.get<BOOL>("verbose") == false);
    CHECK(!tag.has("lowercase"));
    CHECK(tag.get<INT>("margin") == 0);
    CHECK(!tag.has("threshold"));
    CHECK(!tag.has("name"));
    CHECK(tag.get<PATH>("model").empty());
    CHECK(tag.get<INT_LIST>("ids").empty());
    CHECK(!tag.has("scales"));
    CHECK(tag.get<STRING_LIST>("labels") == Strings{"a", "b c"});
    CHECK(!tag.has("models"));
    CHECK_THROWS_AS(tag.get<STRING>("name"), LinPipeError);
  }

  SUBCASE("throws on wrong type access") {
    CHECK_THROWS_AS(parse(load_operation(), {}).get<PATH>("format"), std::bad_variant_access);
    CHECK_THROWS_AS(parse(load_operation(), {}).positional<STRING_LIST>(), std::bad_variant_access);
    CHECK_THROWS_AS(parse(noargs_operation(), {}).positional<STRING_LIST>(), LinPipeError);
  }

  SUBCASE("parses bool options") {
    CHECK(parse(tag_operation(), {"--verbose"}).get<BOOL>("verbose") == true);
    CHECK(parse(tag_operation(), {"--verbose", "--no_verbose"}).get<BOOL>("verbose") == false);
    CHECK(parse(tag_operation(), {"--no_lowercase"}).get<BOOL>("lowercase") == false);
    CHECK(parse(tag_operation(), {"--verbose=true"}).get<BOOL>("verbose") == true);
    CHECK(parse(tag_operation(), {"--verbose=1"}).get<BOOL>("verbose") == true);
    CHECK(parse(tag_operation(), {"--verbose=false"}).get<BOOL>("verbose") == false);
    CHECK(parse(tag_operation(), {"--verbose=0"}).get<BOOL>("verbose") == false);
    CHECK(parse(tag_operation(), {"--verbose", "x"}).positional<STRING_LIST>() == Strings{"x"});
    CHECK_THROWS_AS(parse(tag_operation(), {"--verbose=yes"}), LinPipeError);
    CHECK_THROWS_AS(parse(tag_operation(), {"--verbose="}), LinPipeError);
    CHECK_THROWS_AS(parse(tag_operation(), {"--no_verbose=true"}), LinPipeError);
    CHECK_THROWS_AS(parse(tag_operation(), {"--no_margin"}), LinPipeError);
  }

  SUBCASE("parses int and float options") {
    auto tag = parse(tag_operation(), {"--margin", "-12", "--threshold", ".5"});
    CHECK(tag.get<INT>("margin") == -12);
    CHECK(tag.get<FLOAT>("threshold") == 0.5);
    CHECK(parse(tag_operation(), {"--margin=9223372036854775807"}).get<INT>("margin") == INT64_MAX);
    CHECK(parse(tag_operation(), {"--threshold=-1e3"}).get<FLOAT>("threshold") == -1000.0);
    for (std::string_view value : {"", "+1", "1.0", "1x", "x", "9223372036854775808"})
      CHECK_THROWS_AS(parse(tag_operation(), {"--margin", value}), LinPipeError);
    for (std::string_view value : {"", "+1", "1.0x", "x", "inf", "nan", "1e999"})
      CHECK_THROWS_AS(parse(tag_operation(), {"--threshold", value}), LinPipeError);
  }

  SUBCASE("parses list options") {
    auto tag = parse(tag_operation(), {"--ids", "1", "-2", "--scales", "-.5", "1", "--labels=x y", "--models", "a", "b", "--", "p"});
    CHECK(tag.get<INT_LIST>("ids") == std::vector<int64_t>{1, -2});
    CHECK(tag.get<FLOAT_LIST>("scales") == std::vector<double>{-0.5, 1.0});
    CHECK(tag.get<STRING_LIST>("labels") == Strings{"x y"});
    CHECK(tag.get<PATH_LIST>("models") == Paths{"a", "b"});
    CHECK(tag.positional<STRING_LIST>() == Strings{"p"});
  }

  SUBCASE("list values stop at an option or '--'") {
    auto tag = parse(tag_operation(), {"--labels", "--name", "n", "x", "--scales", "1", "--", "y"});
    CHECK(tag.get<STRING_LIST>("labels").empty());
    CHECK(tag.get<STRING>("name") == "n");
    CHECK(tag.get<FLOAT_LIST>("scales") == std::vector<double>{1.0});
    CHECK(tag.positional<STRING_LIST>() == Strings{"x", "y"});

    CHECK(parse(tag_operation(), {"--labels", "a", "-", "---", "--", "b"}).get<STRING_LIST>("labels") == Strings{"a", "-", "---"});
  }

  SUBCASE("an empty inline value is a single empty value") {
    CHECK(parse(tag_operation(), {"--labels="}).get<STRING_LIST>("labels") == Strings{""});
    CHECK_THROWS_AS(parse(tag_operation(), {"--ids="}), LinPipeError);
    CHECK_THROWS_AS(parse(tag_operation(), {"--scales="}), LinPipeError);
  }

  SUBCASE("accepts negative numbers as values and positional arguments") {
    auto tag = parse(tag_operation(), {"--threshold", "-.5", "--margin=-2", "-3", "--name", "---x"});
    CHECK(tag.get<FLOAT>("threshold") == -0.5);
    CHECK(tag.get<INT>("margin") == -2);
    CHECK(tag.get<STRING>("name") == "---x");
    CHECK(tag.positional<STRING_LIST>() == Strings{"-3"});
  }

  SUBCASE("accepts option-like values of scalar options, values starting with '--' only after '='") {
    auto tag = parse(tag_operation(), {"--name=-value", "--model=--value"});
    CHECK(tag.get<STRING>("name") == "-value");
    CHECK(tag.get<PATH>("model") == std::filesystem::path{"--value"});
    CHECK(parse(load_operation(), {"--format=--"}).get<STRING>("format") == "--");
  }

  SUBCASE("splits on the first '=' only and allows empty values") {
    CHECK(parse(load_operation(), {"--format=conll(1=name:type,4_encoding=bio)"}).get<STRING>("format") == "conll(1=name:type,4_encoding=bio)");
    CHECK(parse(tag_operation(), {"--name="}).get<STRING>("name").empty());
    CHECK(parse(tag_operation(), {"--name", "a=b"}).get<STRING>("name") == "a=b");
  }

  SUBCASE("treats '---...' and empty tokens as positional arguments") {
    CHECK(parse(tag_operation(), {"---", "---x", ""}).positional<STRING_LIST>() == Strings{"---", "---x", ""});
  }

  SUBCASE("accepts '-' (stdin) as positional argument and as value") {
    auto load = parse(load_operation(), {"-", "--format", "-"});
    CHECK(load.get<STRING>("format") == "-");
    CHECK(load.positional<PATH_LIST>() == Paths{"-"});
  }

  SUBCASE("treats tokens between '--' and '--' as positional arguments") {
    auto load = parse(load_operation(), {"--format", "text", "in.txt", "--", "-save", "--format=lif", "-", "-1", "--", "--format", "x"});
    CHECK(load.get<STRING>("format") == "x");
    CHECK(load.positional<PATH_LIST>() == Paths{"in.txt", "-save", "--format=lif", "-", "-1"});
    CHECK(parse(load_operation(), {"in.txt", "--"}).positional<PATH_LIST>() == Paths{"in.txt"});
  }

  SUBCASE("throws when a scalar option has no value") {
    CHECK_THROWS_AS(parse(load_operation(), {"--format"}), LinPipeError);
    CHECK_THROWS_AS(parse_until(load_operation(), {"--format", "-save"}), LinPipeError);
    CHECK_THROWS_AS(parse(load_operation(), {"--format", "--", "in.txt"}), LinPipeError);
    CHECK_THROWS_AS(parse(tag_operation(), {"--name", "--labels", "a"}), LinPipeError);
  }

  SUBCASE("throws on positional arguments of an operation without them") {
    CHECK_THROWS_AS(parse(noargs_operation(), {"x"}), LinPipeError);
    CHECK_THROWS_AS(parse(noargs_operation(), {"--", "x"}), LinPipeError);
    CHECK(parse(noargs_operation(), {"--", "--"}).operation() == "noargs");
  }

  SUBCASE("throws on unknown options with a suggestion") {
    CHECK_THROWS_WITH_AS(parse(load_operation(), {"--fromat=x"}), doctest::Contains("did you mean '--format'?"), LinPipeError);
    CHECK_THROWS_WITH_AS(parse(tag_operation(), {"--no_verbos"}), doctest::Contains("did you mean '--no_verbose'?"), LinPipeError);
    CHECK_THROWS_WITH_AS(parse(load_operation(), {"--xyz=x"}), "Unknown option '--xyz' in operation '-load'", LinPipeError);
    CHECK_THROWS_AS(parse(load_operation(), {"--=x"}), LinPipeError);
  }
}

} // namespace linpipe
