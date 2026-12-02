// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Schematic-driven LVS (capability schematic-simulation-integration
// "Schematic-driven LVS command", "Schematic to layout cross-probing";
// openspec/changes/m9-lvs-simulation task 16.3, design "As landed
// (SCHEMLVS, M9 R9)"). No netgen reader: every comparison goes through the
// public `lvs` command (hefesto/lvs/cmd), whose state (lvs::Session) this
// file only reads.
//
//   - schematic_lvs_words(): the words of the `lvs` call that
//     `schematic lvs` makes for the active document:
//     `lvs -layout <cell> <document.sch> [<setup> [<log>]] [options]`.
//   - schematic_lvs_view(): the cross-probe view of the last LVS run that
//     compared a schematic file: its two name maps, the cells of its top
//     pair, and the partner lookup of its result (lvs_partners()).
//   - lvs_partners(): the partners the structured result records (the
//     matched nets, devices and pins of each compared pair, through
//     lvs::find_partner; the pin tables otherwise).
//
// The desktop's schematic tab calls these (and the `schematic lvs` command
// for the run); drawing the highlights is the shell's.
//
// Added in M9 R9 (SCHEM workstream, M8 implementation team, xschem clean
// room, no netgen reader). Owner: SCHEM (M9 R9).

#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/lvs/hier/run.hpp"
#include "hefesto/lvs/session.hpp"
#include "hefesto/netlist/name_map.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/schem/sim/crossprobe.hpp"

namespace hefesto::schem {

/// `schematic lvs` run arguments (the words after `lvs`, without the
/// cross-probe forms).
struct SchematicLvsArguments {
  std::optional<std::string> layout;      // `-layout <cell>`
  std::vector<std::string> positional;    // [<setup> [<log>]]
  std::vector<std::string> options;       // -list, -json, -blackbox, -noflatten=<v>, in order
};

/// Parses the run form `[-layout <cell>] [<setup> [<log>]] [-list] [-json]
/// [-blackbox] [-noflatten=<file-or-list>]`. Options are matched exactly
/// (as `lvs` matches them) and may appear anywhere; nullopt on a usage
/// error (an unknown option, `-layout` without its cell or given twice,
/// more than two positional words).
[[nodiscard]] std::optional<SchematicLvsArguments> parse_schematic_lvs(std::span<const std::string> words);

/// The layout cell compared when `-layout` is not given: the cell named
/// like the schematic's top level, the file name without its `.sch`.
[[nodiscard]] std::string default_layout_cell(const platform::Path& schematic);

/// The words of the `lvs` call (without `lvs` itself): `-layout <cell>
/// <schematic> [<setup> [<log>]] [options]`. `default_setup` is used when
/// no setup is given and it is not empty (the active PDK's netgen setup
/// file, resolved by the caller); otherwise `lvs` uses its own default.
[[nodiscard]] std::vector<std::string> schematic_lvs_words(const SchematicLvsArguments& arguments,
                                                           const platform::Path& schematic,
                                                           std::string_view default_setup);

/// The name maps of the two circuits of a run and the cells of its top
/// pair (a map's top-level entries have no hier_path); nullptr for a
/// netlist file.
struct LvsNameMaps {
  std::shared_ptr<const netlist::NameMap> first;
  std::shared_ptr<const netlist::NameMap> second;
  std::string top1;
  std::string top2;
};

/// The partners the structured result records, through lvs::find_partner
/// (the matched nets, devices and pins of each compared pair; M9 R9), else
/// the pin tables (pin_partners()). Device names are translated between the
/// maps' netlist names (`M1`) and the result's (`<class>:<n>`) with `maps`.
[[nodiscard]] LvsPartnerLookup lvs_partners(const lvs::LvsResult& result, LvsNameMaps maps = {});

/// The cross-probe view of an LVS run of a schematic against a layout. The
/// maps are shared with lvs::Session; `sides` points into them.
struct SchematicLvsView {
  std::shared_ptr<const netlist::NameMap> schematic_names;
  std::shared_ptr<const netlist::NameMap> layout_names;
  std::string document;  // the run's key in lvs::Session::last_results
  LvsSides sides;
  LvsPartnerLookup partners;
};

/// The view of the last LVS run when it compared `schematic` (one side's
/// name map points at that file) against a layout (the other side has a
/// name map with layout points); nullopt otherwise (no run yet, a run of
/// another schematic, or two netlist files).
[[nodiscard]] std::optional<SchematicLvsView> schematic_lvs_view(const lvs::Session& session,
                                                                 const platform::Path& schematic);

/// "Show in layout" from the last run (schematic_to_layout() over
/// schematic_lvs_view()); SCHEM-SIM-007 `no layout counterpart` when the
/// last run did not compare the object's schematic or the object has no
/// partner.
[[nodiscard]] diag::Outcome<std::vector<netlist::LayoutPoint>> show_in_layout(const lvs::Session& session,
                                                                              const platform::Path& top,
                                                                              const SchematicObject& object);

/// The way back for a layout net or device of the result browser
/// (layout_to_schematic() over schematic_lvs_view()); SCHEM-SIM-007 `no
/// schematic counterpart` when it has none.
[[nodiscard]] diag::Outcome<netlist::SchematicRef> show_in_schematic(const lvs::Session& session,
                                                                     const platform::Path& top,
                                                                     const LayoutObject& object);

}  // namespace hefesto::schem
