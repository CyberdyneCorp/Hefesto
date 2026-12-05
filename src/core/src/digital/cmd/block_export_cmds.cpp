// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `block symbol | export` (digital-flow-mixed-signal "Schematic symbols for
// blocks", "Export for top-level digital flows"; Q-DIGITAL-11). Scaffold:
// both answer CORE-NOTIMPL-012 until round 3 (tasks.md 12.7).
//
// Owner: MIXED.

#include "digital/cmd/subcommands.hpp"

namespace hefesto::digital::detail {

std::vector<Subcommand> block_export_subcommands() {
  return {
      {"symbol", "<name>", not_implemented_handler("block", "symbol")},
      {"export", "<cell> <folder> [options]", not_implemented_handler("block", "export")},
  };
}

}  // namespace hefesto::digital::detail
