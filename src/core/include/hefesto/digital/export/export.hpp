// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Exporting a layout cell as a LibreLane macro package (capability
// digital-flow-mixed-signal "Export for top-level digital flows", "Verilog
// black-box module", "Pre-export pin checks", "Platform availability";
// design D12; Q-DIGITAL-5, -18). The pre-export checks run first (errors
// stop the export, DIGITAL-EXPORT-002; warnings are listed,
// DIGITAL-EXPORT-004); a block without a GDS view inside the cell refuses
// it (DIGITAL-EXPORT-001), as does a cell without non-supply ports
// (DIGITAL-EXPORT-003) or an existing output folder (DIGITAL-EXPORT-005).
// The package `<cell>/` holds gds/<cell>.gds (gds write), lef/<cell>.lef
// (lef write, `-hide` by default, full or `-pinonly` on request),
// vh/<cell>.vh (the exact text of the spec), spice/<cell>.spice when asked
// (written by the caller's extraction, given as text) and macro.json (four
// spaces, one LF). Everything is written into a temporary folder renamed
// at the end, so nothing is left on error. Desktop only.
//
// Owner: MIXED.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/platform.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::digital::macro {

/// The exported `.vh` holds at most this many ports (Q-DIGITAL-18).
inline constexpr std::size_t kMaxVerilogPorts = 100'000;

struct ExportOptions {
  bool full_lef = false;                  // no -hide (MAGIC_WRITE_FULL_LEF)
  bool pin_only = false;                  // -pinonly (MAGIC_WRITE_LEF_PINONLY)
  std::optional<std::string> spice;       // the extracted SPICE text to include, when the user includes it
  std::vector<std::string> supply_nets;   // nets the user selected as supply pins
  std::string hefesto_version;            // empty: the build's version
  HostPlatform platform = HostPlatform::desktop;
};

/// One port of a cell (its labels with the same port index merged).
struct Port {
  std::string name;
  std::uint32_t index = 0;
  db::PortClass port_class = db::PortClass::default_class;
  db::PortUse use = db::PortUse::default_use;
  db::Rect rect;
  tech::TileType type = tech::kSpace;
  friend bool operator==(const Port&, const Port&) = default;
};

/// The ports of `cell` in port index order.
[[nodiscard]] std::vector<Port> cell_ports(const db::CellDef& cell);

/// The `.vh` black-box module (spec "Verilog black-box module");
/// DIGITAL-EXPORT-003 without non-supply ports, DIGITAL-RESULT-018-style
/// refusal (DIGITAL-EXPORT-002) beyond kMaxVerilogPorts.
[[nodiscard]] diag::Outcome<std::string> verilog_blackbox(const std::vector<Port>& ports, std::string_view cell,
                                                          std::string_view hefesto_version);
[[nodiscard]] diag::Outcome<std::string> verilog_blackbox(const db::CellDef& cell, std::string_view hefesto_version);

/// The pre-export findings: errors (DIGITAL-EXPORT-002) and warnings
/// (DIGITAL-EXPORT-004), each naming the port and the problem.
[[nodiscard]] std::vector<diag::Diagnostic> pre_export_checks(editor::EditorState& editor, const db::CellDef& cell,
                                                              const ExportOptions& options);

/// The macro.json text.
[[nodiscard]] std::string macro_json(std::string_view cell, bool with_spice);

struct MacroPackage {
  std::string cell;
  ExportOptions options;
  std::string vh;    // the .vh text
  std::string json;  // macro.json
  std::vector<diag::Diagnostic> warnings;
  /// Package-relative paths in write order (gds, lef, vh, spice, macro.json).
  [[nodiscard]] std::vector<std::string> paths() const;
};

/// Checks and plans the export (writes nothing).
[[nodiscard]] diag::Outcome<MacroPackage> plan_macro_export(editor::EditorState& editor, const db::CellDef& cell,
                                                            const ExportOptions& options);

/// Writes `<parent>/<cell>/` atomically (temporary folder, then rename);
/// DIGITAL-EXPORT-005 when it exists. Nothing is left behind on error.
[[nodiscard]] diag::Status write_macro_package(editor::EditorState& editor, platform::FileSystem& files,
                                               const MacroPackage& package, const platform::Path& parent);

}  // namespace hefesto::digital::macro
