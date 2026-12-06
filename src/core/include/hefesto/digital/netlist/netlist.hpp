// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// LVS of layouts with black-boxed blocks (capability
// digital-flow-mixed-signal "LVS with black-boxed blocks", "Platform
// availability"; design D12). The schematic side of each block is an empty
// subcircuit whose ports come, in this order of preference, from the
// block's `spice` or `cdl` view (the top `.subckt`), its `pnl` view (the
// module ports, buses expanded msb first), or its LEF pins in index order;
// with only an `nl` view the supply pins come from the LEF and
// DIGITAL-BLOCK-007 warns that the netlist has no supply pins. The stubs
// are put before the user's schematic netlist and the M9 `lvs` command is
// run with `-blackbox` through the command API (no lvs/ code is edited or
// called directly). The sign-off evidence line reads the block's `metrics`
// attachment. Only stored block views are read, so this works on every
// platform (iPadOS included).
//
// Owner: MIXED.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital {
class BlockStore;
struct BlockRecord;
}  // namespace hefesto::digital

namespace hefesto::digital::netlist {

enum class PortSource : std::uint8_t { spice, cdl, pnl, nl_and_lef, lef };

[[nodiscard]] std::string_view port_source_name(PortSource source) noexcept;

struct BlackBox {
  std::string block;
  std::vector<std::string> ports;
  PortSource source = PortSource::lef;
  std::vector<diag::Diagnostic> warnings;  // DIGITAL-BLOCK-007 for nl-only
};

/// The ports of the first `.subckt <name>` of a SPICE/CDL text (continuation
/// lines joined, parameters after the ports dropped); the name matches
/// case-insensitively. nullopt when there is no such subcircuit.
[[nodiscard]] std::optional<std::vector<std::string>> subckt_ports(std::string_view spice, std::string_view name);

/// The ports of Verilog module `name` (ANSI or not; buses expanded msb
/// first as `name[i]`, escaped identifiers unescaped). nullopt when absent.
[[nodiscard]] std::optional<std::vector<std::string>> verilog_module_ports(std::string_view verilog,
                                                                           std::string_view name);

/// The schematic-side port list of a stored block (spec order of preference).
[[nodiscard]] diag::Outcome<BlackBox> blackbox_ports(BlockStore& store, const BlockRecord& record);

/// ".subckt <block> <ports>\n.ends\n".
[[nodiscard]] std::string blackbox_subckt(const BlackBox& box);

/// The black boxes of the blocks instantiated anywhere under `top` (block
/// name order), as one SPICE text.
[[nodiscard]] diag::Outcome<std::string> blackbox_subckts(editor::EditorState& editor, const db::CellDef& top);

/// `schematic` with an empty subcircuit put before it for each block of `top`
/// that it does not already define (the netlist given to `lvs -blackbox`).
[[nodiscard]] diag::Outcome<std::string> schematic_with_blackboxes(editor::EditorState& editor,
                                                                   const db::CellDef& top,
                                                                   std::string_view schematic);

/// A block's own sign-off evidence, shown next to the LVS result.
struct Evidence {
  std::string block;
  bool available = false;  // false: "no sign-off evidence"
  std::optional<std::string> lvs_errors;          // design__lvs_error__count
  std::optional<std::string> magic_drc_errors;    // magic__drc_error__count
  std::optional<std::string> klayout_drc_errors;  // klayout__drc_error__count

  /// "spm: design__lvs_error__count 0, magic__drc_error__count 0, ..." or
  /// "spm: no sign-off evidence".
  [[nodiscard]] std::string line() const;
};

[[nodiscard]] Evidence signoff_evidence(BlockStore& store, const BlockRecord& record);

/// The evidence lines of the blocks under `top` (block name order).
[[nodiscard]] std::vector<Evidence> signoff_evidence(editor::EditorState& editor, const db::CellDef& top);

/// Hierarchical LVS of a block on request: the netlist view its full
/// representation is compared against (`spice`, then `cdl`, then `pnl`),
/// as a path; DIGITAL-BLOCK-001-style refusal (DIGITAL-BLOCK-004) when the
/// block has no GDS view or no such netlist.
[[nodiscard]] diag::Outcome<platform::Path> hierarchical_reference(BlockStore& store, const BlockRecord& record);

}  // namespace hefesto::digital::netlist
