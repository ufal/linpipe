// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#ifndef _MSC_VER
#include <cxxabi.h>
#endif

#include "utils/demangled_class_name.h"

namespace linpipe {

std::string demangled_class_name(const std::type_info& type) {
#ifdef _MSC_VER
  // MSVC names are already readable, only prefixed by "class " or "struct ".
  std::string_view name = type.name();
  for (std::string_view prefix : {"class ", "struct "})
    if (name.starts_with(prefix)) name.remove_prefix(prefix.size());
  return std::string(name);
#else
  int status = 0;
  std::unique_ptr<char, decltype(&std::free)> name(abi::__cxa_demangle(type.name(), nullptr, nullptr, &status), &std::free);
  return status == 0 && name ? std::string(name.get()) : std::string(type.name());
#endif
}

} // namespace linpipe
