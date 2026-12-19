// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Layout views of a package (capability tapeout-shuttle-packages "Final
// layout assembly", "Generated companion views"; design D7; Q-TAPEOUT-162):
// the GDS (`gds`, `gds.gz`) and OASIS of the assembled top through the
// gds-write and oasis-write writers, the LEF abstract with the profile's
// power pins marked `USE POWER` / `USE GROUND`, and the DEF and `.mag`
// copies. Every view is produced in memory (a MemoryFileSystem) and returned
// as bytes, so nothing reaches the package folder before the
// AtomicPackageWriter writes it. The GDS dates are the epoch in UTC in both
// `magic-compat` modes (Q-TAPEOUT-162), so two exports of one layout are
// byte-identical; the database unit is the technology's output style's
// (the profile's dbu rule is checked on the written file).
//
// Owner: PACKAGE.

#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/gds/write/subtree.hpp"
#include "hefesto/tapeout/shuttle/package/views/verilog.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::shuttle {

/// The bytes of one view and the writer's warnings.
struct ViewBytes {
  std::string bytes;
  std::vector<diag::Diagnostic> warnings;
};

/// The view of `generator` (gds, gds_gz, oas, lef, def, mag) of `cell`;
/// TAPEOUT-SHUTTLE-315 with the writer's diagnostic when it fails.
/// `subtree` reads unavailable subcells for the GDS, OASIS and LEF writers.
[[nodiscard]] diag::Outcome<ViewBytes> write_view(editor::EditorState& editor, db::CellDef& cell, Generator generator,
                                                  const ProgramProfile& profile, const gds::SubtreeLoader& subtree = {});

/// `lef` with the `USE` line of every PIN named in `pins` set to POWER or
/// GROUND, in place (after DIRECTION, as the LEF writer orders a pin), or
/// before the pin's first other statement when it has none.
[[nodiscard]] std::string mark_power_pins(std::string_view lef, std::span<const PowerPin> pins);

/// The port labels of `cell` as black-box ports: one per port name, the
/// direction from the label's port class, `power` for the profile's power
/// pins (and labels with use power or ground).
[[nodiscard]] std::vector<LayoutPort> layout_ports(const db::CellDef& cell, std::span<const PowerPin> pins);

}  // namespace hefesto::tapeout::shuttle
