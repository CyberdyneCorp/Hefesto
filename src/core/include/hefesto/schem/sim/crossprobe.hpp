// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probing from and to the schematic (capability
// schematic-simulation-integration "Waveform cross-probing", "Schematic to
// layout cross-probing"; core view-model form: the waveform viewer, the
// highlight drawing and the result browser are the desktop's, task 17.2).
//
// Waveform cross-probing:
//   - schematic_net_vectors(): the vectors of a schematic net (its name of
//     "Simulator vector names") in a plot: `v(<name>)` or `<name>`,
//     case-insensitively, in plot order. The schematic branch of
//     sim::probe_vectors (SIMPROBE) calls it;
//   - device_current_vectors(): the current vectors of a device, by the
//     rule of hefesto/schem/sim/annotate.hpp;
//   - vector_net(): trace to schematic: the level and net a node vector
//     names. Its path components are matched to the instance names of each
//     level (a component equals the instance name, or `x` followed by it,
//     case-insensitively), its last component to the level's nets
//     case-insensitively (the net as the level names it; the lowercased
//     name when no net matches). A current vector names no net.
//
// Schematic to layout cross-probing (task 16.3, no netgen reader; read-only
// use of the public hefesto/lvs/cmd headers): a schematic object maps to
// its netlist name through the schematic side's NameMap (LVS netlist mode),
// to its partner in the other circuit through an LvsPartnerLookup, and to
// layout places through the layout side's NameMap; the way back is the
// same in reverse. The structured LVS result carries name pairs only for
// the pins of each compared pair (PairReport::pins, circuit 2's pins in
// circuit 1's order), so pin_partners() pairs port nets; matched internal
// nets and devices need the matching's name pairs in the result (open item
// for LVSCMD, M9 R7). Anything without a partner is `no layout
// counterpart` / `no schematic counterpart` (SCHEM-SIM-007).
//
// Added in M9 R7 (SCHEMSIM, tasks 16.2 and 16.3). Owner: SCHEMSIM.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/netlist/name_map.hpp"
#include "hefesto/schem/edit/edit_state.hpp"
#include "hefesto/schem/edit/hier_path.hpp"
#include "hefesto/sim/engine/engine.hpp"

namespace hefesto::schem {

struct Session;
struct Document;

// ---- Waveform cross-probing (task 16.2) -------------------------------------

/// The vectors of the schematic net whose vector name is `name`, in plot
/// order; empty when none was saved.
[[nodiscard]] std::vector<std::string> schematic_net_vectors(const std::vector<sim::Vector>& vectors,
                                                             std::string_view name);

/// The current vectors of device `device` (schem::device_vector_name()), in
/// the order of the rule of annotate.hpp; empty when none was saved.
[[nodiscard]] std::vector<std::string> device_current_vectors(const std::vector<sim::Vector>& vectors,
                                                              std::string_view device);

/// The instance and net names one level shows.
struct LevelNames {
  std::vector<std::string> instances;
  std::vector<std::string> nets;  // automatic names without their `#`
};

/// The names of the level at a hierarchy path; nullopt when the path names
/// no level.
using LevelNamesAt = std::function<std::optional<LevelNames>(const HierPath& path)>;

/// The level and net a trace names.
struct VectorNet {
  HierPath path;
  std::string net;

  friend bool operator==(const VectorNet&, const VectorNet&) = default;
};

/// The schematic net of node vector `vector` (`v(x1.net1)` or `x1.net1`);
/// nullopt for a current vector (`i(...)`, `@...`, `...#branch`) or a path
/// that names no level.
[[nodiscard]] std::optional<VectorNet> vector_net(std::string_view vector, const LevelNamesAt& levels);

/// The names of `document` as one level: its instance names and its nets.
[[nodiscard]] LevelNames level_names(const Session& session, const Document& document);

// ---- Schematic to layout cross-probing (task 16.3) --------------------------

/// A name in the other circuit of an LVS comparison: the cell (subcircuit)
/// of the pair and the netlist name in it.
struct LvsPartner {
  std::string cell;
  std::string name;

  friend bool operator==(const LvsPartner&, const LvsPartner&) = default;
};

/// The partner of `name` (a net or device of `cell` in circuit `circuit`,
/// 1 or 2) in the other circuit; nullopt when it has none.
using LvsPartnerLookup = std::function<std::optional<LvsPartner>(int circuit, lvs::ObjectRef::Kind kind,
                                                                 std::string_view cell, std::string_view name)>;

/// The partners `result` records: the pins of each compared pair.
[[nodiscard]] LvsPartnerLookup pin_partners(const lvs::LvsResult& result);

/// The two sides of a comparison and their name maps.
struct LvsSides {
  const netlist::NameMap* schematic = nullptr;
  const netlist::NameMap* layout = nullptr;
  int schematic_circuit = 2;   // the circuit the schematic was (1 or 2)
  std::string schematic_top;   // the cell compared for each side's top level
  std::string layout_top;      // (a NameMap's top-level entries have no hier_path)
};

/// A selected schematic object: the schematic file of its level, the
/// object, and for a wire or label its net (as the level names it).
struct SchematicObject {
  std::string schematic;
  ObjectRef object;
  std::string net;
};

/// "Show in layout": the layout places of the object's partner.
/// SCHEM-SIM-007 `no layout counterpart` when the object is not in the
/// schematic side's map, has no partner, or its partner has no layout point.
[[nodiscard]] diag::Outcome<std::vector<netlist::LayoutPoint>> schematic_to_layout(
    const LvsSides& sides, const LvsPartnerLookup& partner, const SchematicObject& object);

/// A layout net or device of the result browser: its kind, the layout
/// cell of its pair and its netlist name there.
struct LayoutObject {
  lvs::ObjectRef::Kind kind = lvs::ObjectRef::Kind::net;
  std::string cell;
  std::string name;
};

/// The schematic object matched to a layout net or device (the level's
/// schematic file and the wire or instance). SCHEM-SIM-007 `no schematic
/// counterpart` when it has none.
[[nodiscard]] diag::Outcome<netlist::SchematicRef> layout_to_schematic(const LvsSides& sides,
                                                                        const LvsPartnerLookup& partner,
                                                                        const LayoutObject& object);

}  // namespace hefesto::schem
