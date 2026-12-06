// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probing between the waveform viewer, the layout and the schematic
// (capability simulation-ui-and-crossprobe "Probing a layout net",
// "Highlighting the layout net of a trace"; schematic-simulation-integration
// "Waveform cross-probing"; openspec/changes/m9-lvs-simulation tasks.md
// 16.2, 17.2):
//
//   - trace_layout_highlight: a selected trace's layout net
//     (sim::trace_highlight) as paint areas under the shown root, drawn by
//     the highlight client `sim-probe` on the M2 highlight layer (the same
//     connectivity search as the LVS probe, lvs_probe_areas). A window
//     rooted at another cell than the job's DUT highlights nothing; a trace
//     with no net gives `No layout net for <vector>` (SIM-PROBE-011);
//   - trace_schematic_lines: the `schematic hilight` lines of a trace's
//     schematic net in the shown document (schem::vector_net through the
//     document's level names);
//   - layout_probe_selection: the probe of the paint under the box centre:
//     its root, point and the selected paint's tile type at that point
//     (LayoutSelection::type, the round-7 open item: where several planes
//     have paint, the selected one names the node);
//   - schematic_probe_line: `schematic probe -selection`, whose result is
//     the vectors to add.
//
// Toolkit-free and unit-tested (tests/unit/shell/waveform_probe_test.cpp).
//
// Owner: SHELL (M9 R10, task 17.2).

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/sim/engine/job.hpp"
#include "hefesto/sim/probe/probe.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::schem {
struct Session;
struct Document;
}  // namespace hefesto::schem

namespace hefesto::shell {

/// The name of the waveform cross-probe's client on the highlight layer.
inline constexpr std::string_view kSimProbeClient = "sim-probe";
inline constexpr std::string_view kSchematicProbeLine = "schematic probe -selection";

struct TraceHighlight {
  std::vector<db::Rect> areas;  // root coordinates
  std::string message;          // shown in the status line (empty: none)
  bool warning = false;
};

/// The layout net of `vector` of `job` under `root` (the caller holds the
/// database lock).
[[nodiscard]] TraceHighlight trace_layout_highlight(const sim::Job& job, std::string_view vector,
                                                    const db::CellDef& root, const tech::Technology& tech,
                                                    bool magic_compat);

/// The `schematic hilight clear` and `schematic hilight net <name>` lines
/// of `vector`'s net when it is a net of the top level of `document`; empty
/// otherwise (a current, or a net of another level).
[[nodiscard]] std::vector<std::string> trace_schematic_lines(const schem::Session& session,
                                                             const schem::Document& document,
                                                             std::string_view vector);

/// The tile type name of the paint of `selection` at `point` (first plane
/// in plane order with paint there); empty when none.
[[nodiscard]] std::string selected_paint_type(const db::CellDef& selection, db::Point point,
                                              const tech::Technology& tech);

/// The probe target of the paint at the centre of `box` in `root`, named on
/// the paint type `type` (empty: the first plane's paint).
[[nodiscard]] sim::ProbeTarget layout_probe_target(const db::CellDef& root, const db::Rect& box, std::string type,
                                                   const sim::NodeNaming& naming);

}  // namespace hefesto::shell
