// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `lvs` command, the layout source and cross-probing
// (openspec/changes/m9-lvs-simulation design.md D4, D16, "Area contracts"
// LVSCMD; capability lvs-command). The layout side is read through M7's
// entry points only (`ensure_extracted`, then `render_with_map` with the
// `lvs` preset); the user's `ext2spice` settings are never changed.
//
// M9 R5 adds the layout source (layout_circuit through `files` and a base
// extraction request), the `.sch` source (schematic_circuit), the cells of
// a layout side (layout_tree_cells) and the reference resolver of the name
// maps (layout_references). INTEGRATION calls register_lvs_commands from
// cmd::register_all_commands.
//
// Owner: LVSCMD (implementation team of the LVS clean room, design D2).

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/extract/command/run.hpp"
#include "hefesto/lvs/hier/run.hpp"
#include "hefesto/lvs/net/circuit.hpp"
#include "hefesto/netlist/spice/settings.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/schem/cmd/session_environment.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::lvs {

/// An object of a structured result to cross-probe from.
struct ObjectRef {
  enum class Kind : std::uint8_t { net, device, pin };
  Kind kind = Kind::net;
  std::size_t pair = 0;  // index in LvsResult::pairs
  int circuit = 1;       // 1 or 2
  std::string name;
};

/// A place in the layout: the use path from the root cell and a point on
/// the object.
struct LayoutRef {
  std::vector<std::string> use_path;
  db::Point point;
};

/// Adds `lvs` to `registry`; false on a duplicate (CMD-REGISTRY-001).
[[nodiscard]] bool register_lvs_commands(cmd::CommandRegistry& registry);

/// The layout side of `cell`: the `lvs`-preset netlist text as an in-memory
/// Source plus the netlister's name map. Reads and writes the local disk.
[[nodiscard]] diag::Outcome<Circuit> layout_circuit(editor::EditorState& editor, std::string_view cell,
                                                    const netlist::spice::SpiceSettings& settings);

/// Added in M9 R5: layout_circuit() through `files` (the session's file
/// system) with `base`'s subtree loader, clock and variables:
/// extract::ensure_extracted, then netlist::spice::render_with_map with
/// SpiceSettings::lvs applied to `settings` (a copy; the caller's settings
/// are never changed). Fails with LVS-CMD-003 when the cell is not loaded or
/// cannot be extracted or netlisted.
[[nodiscard]] diag::Outcome<Circuit> layout_circuit(editor::EditorState& editor, platform::FileSystem& files,
                                                    std::string_view cell, netlist::spice::SpiceSettings settings,
                                                    extract::RunRequest base);

/// Added in M9 R5: a `.sch` side, netlisted in memory in LVS mode through
/// schem::netlist with the session's schematic search path; the circuit
/// keeps the netlister's name map. LVS-CMD-003 when the file cannot be read
/// or netlisted (a run that fails only its net driver check still gives a
/// netlist, Q-SCHEM-53).
/// Fix pass (review of PR #155): `environment`, when set, is the session's
/// netlist environment (schem::session_environment: Tcl bridge, PDK root,
/// Interrupt), so the side is the netlist `schematic netlist -lvs` gives;
/// empty, a bare environment.
[[nodiscard]] diag::Outcome<Circuit> schematic_circuit(editor::EditorState& editor, platform::FileSystem& files,
                                                       const platform::Path& path,
                                                       const compat::CompatSettings& compat,
                                                       const schem::EnvironmentScope& environment = {});

/// Added in M9 R5: `cell` and every cell it uses, by name (the run's
/// Session::layout_cells).
[[nodiscard]] std::vector<std::string> layout_tree_cells(const editor::EditorState& editor, std::string_view cell);

/// Added in M9 R5: the resolver that attaches the layout place of a net,
/// device or pin to the structured result from the name maps of the two
/// sides (design D16 "Layout references"); a side without a map, or whose
/// entry has no layout point, gets none.
[[nodiscard]] ReferenceResolver layout_references(std::shared_ptr<const netlist::NameMap> first,
                                                  std::shared_ptr<const netlist::NameMap> second);

/// The layout places of `object` (report -> layout cross-probing).
[[nodiscard]] diag::Outcome<std::vector<LayoutRef>> cross_probe(const LvsResult& result, const ObjectRef& object);

}  // namespace hefesto::lvs
