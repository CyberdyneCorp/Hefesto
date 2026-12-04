// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `layout <cell>` circuit source (M9 R5, task 13.4; capability
// simulation-netlist-preparation "Layout DUT netlist generation",
// "Parasitic modes", "Net name map", "Case-collision handling", "sg13g2
// mismatch flag on extracted devices"; design D4, D11). Private to
// sim/deck.
//
// The layout is read through a LayoutBackend: layout_source.cpp holds the
// only calls of extract::ensure_extracted, extresist::run_cell,
// netlist::spice::render_with_map and sim::node_name. Everything else
// (settings, case-collision renames, the sg13g2 mismatch flag, the net-name
// map, composition) works on the backend's text and nets, so tests drive it
// with a hand-built netlist.
//
// Owner: SIMDECK.

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/netlist/spice/settings.hpp"
#include "hefesto/sim/deck/deck.hpp"
#include "hefesto/sim/probe/net_name_map.hpp"
#include "hefesto/sim/probe/probe.hpp"

namespace hefesto::sim {

/// `layout <cell>`: the deck of a layout DUT with the backend of
/// layout_source.cpp. SIM-DECK-013 without an editor or a file system.
[[nodiscard]] diag::Outcome<PreparedDeck> prepare_layout(const Testbench& testbench, const DeckContext& context);

}  // namespace hefesto::sim

namespace hefesto::sim::deck {

/// One net of the netlister's name map (netlist::NetEntry), as SIMDECK
/// reads it: one entry per subcircuit section, not per instance.
struct DutNet {
  /// The subcircuit whose section writes `name` (NetEntry::hier_path);
  /// empty: the top level, read as the DUT subcircuit.
  std::string section;
  std::string name;  // as written in the netlist
  /// A point on the node, its use path relative to the section's cell;
  /// nullopt when the map has none.
  std::optional<LayoutPoint> point;
  /// Added in M9 R7 (SIMLAYOUT): the tile type at `point` as the netlister's
  /// map gives it (the `.ext` node's layer); empty when unknown (an
  /// `extresist` rnode: the `.res.ext` file gives none).
  std::string type;
};

/// Added in M9 R7 (SIMLAYOUT): one explicit `.res.ext` resistor the
/// netlister wrote (netlist::ResistorEntry): its card name and its nodes'
/// names as written, in subcircuit `section` (as DutNet::section).
struct DutResistor {
  std::string section;
  std::string name;
  std::string node1;
  std::string node2;
};

/// What the backend gives back: the DUT text and its nets.
struct DutNetlist {
  std::string text;
  std::vector<DutNet> nets;
  std::vector<diag::Diagnostic> diagnostics;  // passed on to the job log
  std::vector<DutResistor> resistors;         // added in M9 R7: the overlay resistors
};

/// Added in M9 R7 (SIMLAYOUT): which paint at a point is the node
/// (sim::LayoutSelection::type and also_on).
struct NodeHint {
  std::string type;
  std::vector<LayoutPoint> also_on;
};

/// One layout netlisting.
struct LayoutRequest {
  std::string cell;
  netlist::spice::SpiceSettings settings;  // the simulation settings (by value)
  ParasiticMode mode = ParasiticMode::c;
  bool reuse = false;  // `extraction: reuse`: no re-extraction
  bool magic_compat = true;
};

struct LayoutBackend {
  /// Brings extraction (and, in mode rc, resistance extraction) up to date
  /// and netlists the cell.
  std::function<diag::Outcome<DutNetlist>(const LayoutRequest&)> netlist;
  /// simulation-ui-and-crossprobe "Hierarchical node names" of the node at `point` of
  /// `cell` (sim::node_name); `hint` picks the paint (M9 R7).
  std::function<diag::Outcome<std::string>(std::string_view cell, const LayoutPoint& point, const NodeHint& hint)>
      layout_name;
  /// Added in M9 R7 (SIMLAYOUT): the sizes of the segments of the node at
  /// `point` (sim::segment_sizes), in µm. Unset: no segment geometry.
  std::function<diag::Outcome<std::vector<SegmentSize>>(std::string_view cell, const LayoutPoint& point,
                                                        const NodeHint& hint, const std::vector<SegmentEnds>& ends)>
      segments;
};

/// The backend over `context.editor` and `context.files` (layout_source.cpp).
[[nodiscard]] LayoutBackend layout_backend(const DeckContext& context);

/// "Layout DUT netlist generation" and "Parasitic modes": `user` with the
/// simulation overrides; `cthresh` in fF (default 0) for modes c and rc.
[[nodiscard]] netlist::spice::SpiceSettings simulation_settings(netlist::spice::SpiceSettings user,
                                                                ParasiticMode mode,
                                                                std::optional<double> cthresh);

/// One case-collision rename (Q-SIM-6) in subcircuit `scope` (lower case;
/// empty: outside every subcircuit).
struct Rename {
  std::string scope;
  std::string from;
  std::string to;
  bool instance = false;  // an instance name rather than a node name
};

/// "Case-collision handling": renames, in each subcircuit, every node (and,
/// separately, every instance) name that equals an earlier distinct name
/// when lowercased to `<name>__c<k>` (k from 1 per group, skipping names
/// already in use), in `lines`. Rewritten cards lose their `+`
/// continuations (delivery splits long lines again).
[[nodiscard]] std::vector<Rename> rename_case_collisions(std::vector<std::string>& lines);

/// D-23 (a): appends ` mm_ok=1` to every sg13g2 MOS instance (an `M` or
/// `X` card whose model is `sg13_<lv|hv>_<n|p>mos`) without an `mm_ok`
/// parameter; returns how many were changed.
std::size_t add_mismatch_flag(std::vector<std::string>& lines);

/// The deck of a layout DUT with `backend`.
[[nodiscard]] diag::Outcome<PreparedDeck> prepare_layout(const Testbench& testbench, const DeckContext& context,
                                                         const LayoutBackend& backend);

}  // namespace hefesto::sim::deck
