// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `block place | halo | supply | check | pdn` (digital-flow-mixed-signal
// "Placing block instances", "Placement halo and keep-out", "Supply hookup";
// Q-DIGITAL-11). Scaffold: every subcommand answers CORE-NOTIMPL-012
// (tasks.md 5.1-5.5 replace them).
//
// Owner: PLACE.

#include "digital/cmd/subcommands.hpp"

namespace hefesto::digital::detail {

std::vector<Subcommand> block_place_subcommands() {
  return {
      {"place", "<name> <x> <y> [<orientation>] [-name <instance>]", not_implemented_handler("block", "place")},
      {"halo", "<name> [<microns>]", not_implemented_handler("block", "halo")},
      {"supply", "map|check|strap ...", not_implemented_handler("block", "supply")},
      {"check", "[<cell>]", not_implemented_handler("block", "check")},
      {"pdn", "[<cell>]", not_implemented_handler("block", "pdn")},
  };
}

}  // namespace hefesto::digital::detail
