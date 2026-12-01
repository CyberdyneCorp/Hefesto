// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Testbench composition" of a deck around DUT text, shared by the `spice`
// source (deck.cpp) and the `layout` source (layout_dut.cpp, M9 R5); private
// to sim/deck.
//
// Owner: SIMDECK.

#pragma once

#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/sim/deck/deck.hpp"

namespace hefesto::sim::deck {

/// The DUT text and the ports of its subcircuit, in port order.
struct DutText {
  std::vector<std::string> lines;
  /// The names bindings refer to.
  std::vector<std::string> ports;
  /// The port names as the deck writes them (after case-collision
  /// renames), for the `nc_<port>` nodes; empty: `ports`.
  std::vector<std::string> port_nodes;
};

/// Composes title, options, temperature, parameters, model lines, `dut`,
/// `Xdut ... <tb.subckt>`, stimuli, extra lines, `.save` and analyses, then
/// sanitises, validates and delivers the deck into `out`.
[[nodiscard]] diag::Outcome<PreparedDeck> compose_dut(const Testbench& tb, DutText dut, PreparedDeck out,
                                                      const DeckLimits& limits);

}  // namespace hefesto::sim::deck
