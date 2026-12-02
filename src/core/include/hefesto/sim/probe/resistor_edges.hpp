// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The resistor edges of a layout DUT deck (openspec/changes/m9-lvs-
// simulation design.md D13 "3D feed"; capability simulation-ui-and-
// crossprobe "Data feed to 3D overlays"). Added in M9 R5.
//
// read_resistor_edges reads the deck the job runs, never the layout: the
// subcircuit the `Xdut` card instantiates (its last word without `=`) is the
// DUT, and every `R` card at the top level of that subcircuit's body whose
// two nodes are spice names of the net-name map (net or `extresist` rnode
// entries) is an edge. Continuation lines (`+`) join their card, `*`
// comments and `.control` blocks are skipped, and nested `.subckt`
// definitions are not the DUT's body. The value is the card's fourth word
// (or `r=`) as a SPICE number; a card whose value is not a plain number, or
// is zero or not finite, is left out. `w=` gives the segment width (metres,
// SPICE units) in µm. A deck without an `Xdut` card has no edges.
// Added in M9 R7 (SIMLAYOUT): a card without `w=` takes its width, and
// every card its thickness, from the map's ResistorSegment of its name (the
// layout DUT's extresist geometry; the netlist text stays Magic's).
//
// Owner: SIMPROBE.

#pragma once

#include <span>
#include <string>
#include <vector>

#include "hefesto/sim/engine/job.hpp"
#include "hefesto/sim/probe/net_name_map.hpp"

namespace hefesto::sim {

/// The resistor edges of `deck`'s DUT subcircuit between nodes of `names`,
/// in card order.
[[nodiscard]] std::vector<ResistorEdge> read_resistor_edges(std::span<const std::string> deck,
                                                            const NetNameMap& names);

}  // namespace hefesto::sim
