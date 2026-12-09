// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of the command-help contract: no entries until round 2.
//
// Owner: HELP (stub by SCAFFOLD).

#include "hefesto/ops/help/help.hpp"

namespace hefesto::ops::help {

const CommandHelp* lookup(std::string_view /*name*/) {
  return nullptr;
}

std::string format_full(const CommandHelp& /*help*/) {
  return {};
}

std::vector<const CommandHelp*> search(std::string_view /*query*/) {
  return {};
}

}  // namespace hefesto::ops::help
