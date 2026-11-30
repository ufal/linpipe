// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.
#include "operations/main.h"
#include "operations/operation_help.h"
#include "operations/operation_registry.h"
#include "operations/pipeline_arguments.h"
#include "utils/demangled_class_name.h"
#include "version/version.h"

namespace linpipe {

namespace {

std::string version_and_copyright() {
  return fmt::format(
      "LinPipe version {}.\n"
      "Copyright (C) 2022-2026 Institute of Formal and Applied Linguistics, Faculty\n"
      "of Mathematics and Physics, Charles University in Prague, Czech Republic.\n",
      Version::current().as_string());
}

} // namespace

int main(std::span<const std::string_view> args) {
  try {
    auto operations = OperationRegistry::operations();

    std::vector<OperationArguments> pipeline;
    try {
      if (args.empty() || args[0] == "--help") {
        if (args.size() > 2)
          throw LinPipeError("The --help option accepts at most one operation name, but found '{}'", args[2]);
        if (args.size() == 2) {
          std::string_view name = args[1].starts_with('-') ? args[1].substr(1) : args[1];
          std::cout << OperationHelp::operation(PipelineArguments::find_operation(operations, name));
        } else {
          std::cout << version_and_copyright() << '\n'
                    << OperationHelp::overview(operations);
        }
        return 0;
      }

      if (args[0] == "--version") {
        if (args.size() > 1)
          throw LinPipeError("The --version option cannot be combined with other arguments, but found '{}'", args[1]);
        std::cout << version_and_copyright();
        return 0;
      }

      pipeline = PipelineArguments::parse(args, operations);
    } catch (const LinPipeError& error) {
      std::cerr << error.what() << '\n';
      return 2;
    }

    LOG(INFO, "LinPipe {} is up and running", Version::current().as_string());
    LOG(INFO, "Parsed a pipeline of {} operations", pipeline.size());
  } catch (const LinPipeError& error) {
    LOG(FATAL, "An unhandled exception occured, terminating: {} at {}:{} in {}",
        error.what(), error.location().file_name(), error.location().line(), error.location().function_name());
    return 1;
  } catch (const std::exception& error) {
    LOG(FATAL, "An unhandled exception occured, terminating: {}: {}", demangled_class_name(typeid(error)), error.what());
    return 1;
  } catch (...) {
    LOG(FATAL, "An unhandled exception occured, terminating.");
    return 1;
  }

  return 0;
}

} // namespace linpipe
