// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: the per-area diagnostic code tables merged by diag/codes.cpp.
// Each function is defined in src/core/src/<area>/codes.cpp and owned by the
// area's workstream (openspec/changes/m1-core-viewer/design.md, D2/D3;
// m2-interactive-editing/design.md D1/D2 for the M2 areas). The
// returned span must refer to storage with static duration (a namespace-scope
// constexpr std::array), sorted by code, and every code must start with the
// area prefix declared in diag/codes.cpp (TECH-, DB-, CELL-, DISPLAY-, VIEW-,
// PDK-, APP-, UNDO-, SELECT-, CONNECT-, UI-, WIRE-, DRC-, HINTS-, SCRIPT-,
// PCELL-, TOOLS-, GUI-, MASK-, GDS-, CIF-, LEF-, DEF-, OASIS-, EXTFLAT-,
// EXTRACT-, SCHEM-, VIEW3D-, NETLIST-, EXTRESIST-, ANTENNA-, LVS-, SIM-). The drc area's table is assembled by
// src/core/src/drc/codes.cpp from one fragment per workstream
// (drc/<sub>/codes.inc; openspec/changes/m3-drc design.md D1); the script and
// pcell tables likewise from script/<sub>/codes.inc and pcell/<sub>/codes.inc
// (openspec/changes/m4-scripting/design.md D1), and the mask, gds and cif
// tables from <area>/<sub>/codes.inc (openspec/changes/archive/2026-11-24-m5-mask-gds-cif
// design.md D1), the lef, def, oasis and extract tables likewise and the
// extflat table from extflat/codes.inc (openspec/changes/archive/2026-11-22-m6-lef-def-oasis
// design.md D1), the schem table from schem/<sub>/codes.inc
// (openspec/changes/m8-schematic design.md D3), and the view3d table from
// view3d/<sub>/codes.inc (openspec/changes/m10-3d-view/design.md D2), the
// netlist and extresist tables from <area>/<sub>/codes.inc and the antenna
// table from antenna/codes.inc (openspec/changes/m7-extraction/design.md
// D2), sorted
// at compile time by diag/sorted_codes.hpp.

#pragma once

#include <span>

#include "hefesto/diag/codes.hpp"

namespace hefesto::diag::area_codes {

[[nodiscard]] std::span<const CodeInfo> tech() noexcept;
[[nodiscard]] std::span<const CodeInfo> db() noexcept;
[[nodiscard]] std::span<const CodeInfo> cell() noexcept;
[[nodiscard]] std::span<const CodeInfo> display() noexcept;
[[nodiscard]] std::span<const CodeInfo> view() noexcept;
[[nodiscard]] std::span<const CodeInfo> pdk() noexcept;
[[nodiscard]] std::span<const CodeInfo> app() noexcept;
// M2 areas (openspec/changes/m2-interactive-editing/design.md D1).
[[nodiscard]] std::span<const CodeInfo> undo() noexcept;
[[nodiscard]] std::span<const CodeInfo> select() noexcept;
[[nodiscard]] std::span<const CodeInfo> connect() noexcept;
[[nodiscard]] std::span<const CodeInfo> ui() noexcept;
[[nodiscard]] std::span<const CodeInfo> wiring() noexcept;
// M3 areas (openspec/changes/m3-drc/design.md D1).
[[nodiscard]] std::span<const CodeInfo> drc() noexcept;
[[nodiscard]] std::span<const CodeInfo> hints() noexcept;
// M4 areas (openspec/changes/m4-scripting/design.md D1).
[[nodiscard]] std::span<const CodeInfo> script() noexcept;
[[nodiscard]] std::span<const CodeInfo> pcell() noexcept;
[[nodiscard]] std::span<const CodeInfo> tools() noexcept;
[[nodiscard]] std::span<const CodeInfo> gui() noexcept;
// M5 areas (openspec/changes/archive/2026-11-24-m5-mask-gds-cif/design.md D1).
[[nodiscard]] std::span<const CodeInfo> mask() noexcept;
[[nodiscard]] std::span<const CodeInfo> gds() noexcept;
[[nodiscard]] std::span<const CodeInfo> cif() noexcept;
// M6 areas (openspec/changes/archive/2026-11-22-m6-lef-def-oasis/design.md D1).
[[nodiscard]] std::span<const CodeInfo> lef() noexcept;
[[nodiscard]] std::span<const CodeInfo> def() noexcept;
[[nodiscard]] std::span<const CodeInfo> oasis() noexcept;
[[nodiscard]] std::span<const CodeInfo> extflat() noexcept;
[[nodiscard]] std::span<const CodeInfo> extract() noexcept;
// M8 area (openspec/changes/m8-schematic/design.md D3).
[[nodiscard]] std::span<const CodeInfo> schem() noexcept;
// M10 area (openspec/changes/m10-3d-view/design.md D2).
[[nodiscard]] std::span<const CodeInfo> view3d() noexcept;
// M7 areas (openspec/changes/m7-extraction/design.md D2).
[[nodiscard]] std::span<const CodeInfo> netlist() noexcept;
[[nodiscard]] std::span<const CodeInfo> extresist() noexcept;
[[nodiscard]] std::span<const CodeInfo> antenna() noexcept;
// M9 areas (openspec/changes/m9-lvs-simulation/design.md D3).
[[nodiscard]] std::span<const CodeInfo> lvs() noexcept;
[[nodiscard]] std::span<const CodeInfo> sim() noexcept;
// M10 plot/route areas (openspec/changes/m10-plot-route/design.md D3).
[[nodiscard]] std::span<const CodeInfo> plot() noexcept;
[[nodiscard]] std::span<const CodeInfo> route() noexcept;
// M13 tapeout area, shared by the four tapeout changes
// (openspec/changes/m13-tapeout-shuttle/design.md D3).
[[nodiscard]] std::span<const CodeInfo> tapeout() noexcept;
// M10 digital flow (openspec/changes/m10-digital-flow/design.md D3).
[[nodiscard]] std::span<const CodeInfo> digital() noexcept;
// M11 MCP server area (openspec/changes/m11-agent-mcp-server/design.md D3).
[[nodiscard]] std::span<const CodeInfo> mcp() noexcept;
// M13 operations area (openspec/changes/m13-operations/design.md D3).
[[nodiscard]] std::span<const CodeInfo> ops() noexcept;
// M13 plugin area (openspec/changes/m13-plugins/design.md D3).
[[nodiscard]] std::span<const CodeInfo> plugin() noexcept;
// M10 reliability area (openspec/changes/m10-reliability/design.md D3, D17).
[[nodiscard]] std::span<const CodeInfo> reliability() noexcept;
// M12 plow area (openspec/changes/m12-plowing/design.md D3).
[[nodiscard]] std::span<const CodeInfo> plow() noexcept;
// M10 collaboration and diff area (openspec/changes/m10-diff-collab/design.md D3).
[[nodiscard]] std::span<const CodeInfo> collab() noexcept;

}  // namespace hefesto::diag::area_codes
