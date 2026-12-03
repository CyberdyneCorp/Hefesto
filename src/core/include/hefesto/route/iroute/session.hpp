// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `iroute` session state (capability router-maze-iroute "iroute
// availability and dispatch"; openspec/changes/m10-plot-route/design.md D4,
// D12, "Area contracts" IROUTE): the styles after derive_after_load, the
// session copy of the `irouter` style that `iroute` subcommands change
// (with its verbosity) and the `wizard window` setting. Held by
// EditorState::iroute.
//
// refresh_session_styles is Magic's MZAfterTech + IRAfterTech: the session
// calls it after every technology load (tech::load_session_technology) and
// after every rescale that runs DRCTechScale (`scalegrid`, a finer-grid
// `.mag` read, and a CIF or GDS read that redefines the grid), so tech/
// never learns about the router's state. Magic frees each style's explicit
// `spacing` list after the first MZAfterTech, so with magic-compat ON a
// rescale derives the spacings from the DRC rules alone. With it OFF the
// explicit `spacing` and `width` values follow the grid as the DRC
// distances do (multiplied by d/n and rounded up) and are applied again
// (Q-LEGACY-106).
//
// Owner: IROUTE (refresh_session_styles calls MZTECH's derive_after_load).

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "hefesto/diag/sink.hpp"
#include "hefesto/route/maze/types.hpp"
#include "hefesto/route/tech/styles.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::route {

struct IrouteSession {
  /// Every style of the technology after derive_after_load.
  MazeStyles styles;
  /// The session copy of the `irouter` style (or of the derived one), with
  /// the `iroute verbosity` and wizard settings (Magic's irMazeParms);
  /// nullopt when the technology has neither (`iroute` then reports
  /// Magic's missing-style error).
  std::optional<MazeStyle> irouter;
  /// `iroute wizard window`: the reference window id; nullopt = the window
  /// under the pointer (Magic's irRouteWid = -1).
  std::optional<int> wizard_window;
  /// The derived-style notice is printed once per session (D13).
  bool derived_notice_shown = false;

  /// `*iroute debug` flags (Magic's irDebugID: endpts, noclean) and
  /// `*mzroute debug` flags (mzDebugID: steppath, maze). Kept across
  /// technology loads, as Magic's debug module keeps them.
  struct IrouteDebug {
    bool end_points = false;
    bool no_clean = false;
  };
  struct MazeDebug {
    bool step_path = false;
    bool maze = false;
  };
  IrouteDebug iroute_debug;
  MazeDebug maze_debug;
  /// A route has run since the last technology load: Magic's MZInitRoute
  /// points mzRouteLayers at the irouter copy, which `*mzroute parms` then
  /// prints (before that, the last style the section defined).
  bool routed = false;
  /// The estimate plane of the last route, kept only when `*iroute debug
  /// noclean` was set for it (Magic skips MZClean then); `*mzroute
  /// dumpEstimates` prints it. nullopt: Magic's "No estimate plane!".
  std::optional<std::vector<maze::EstimateTile>> estimates;
  /// Routes stopped by the session's interrupt key (not by `-timeout` or
  /// the search-memory limit), whether or not a best path was painted.
  /// `mazeroute` with magic-compat OFF ends its netlist file when a route
  /// raises it (Q-SCRIPT-61), as `iroute` clears the flag itself after a
  /// best-before-interrupt path.
  std::uint64_t user_interrupts = 0;

  /// Replaces `styles` and re-copies `irouter` from them; a derived
  /// `irouter` copy gets its window scaled by derived_window_scale.
  void reset_from(MazeStyles derived);
};

/// The smallest active pitch (width + own spacing) of scmos's `irouter`
/// style, whose costs the derived style copies: metal1, 3 + 3.
inline constexpr int kScmosIrouterPitch = 6;

/// Q-LEGACY-147 (the derived style exists with magic-compat OFF only): the
/// factor applied to the derived `irouter` style's window rate and width,
/// the smallest positive pitch of its active layers over
/// kScmosIrouterPitch, rounded, at least 1. Magic's default window (rate
/// 500, width 10000) suits scmos's pitch; at sky130A's (56 units: factor 9)
/// it sweeps the window a tenth of a pitch per bloom.
[[nodiscard]] int derived_window_scale(const MazeStyle& style);

/// A rescale as DRCTechScale(n, d) applies it: distances become value * d / n.
struct StyleRescale {
  std::int64_t n = 1;
  std::int64_t d = 1;
};

/// MZAfterTech + IRAfterTech for `editor` after a technology load (see the
/// file comment): the technology's written styles, derived once.
void refresh_session_styles(editor::EditorState& editor, diag::DiagnosticSink& sink);

/// MZAfterTech + IRAfterTech for `editor` after the rescale `scale`, once
/// the DRC rules and the LEF table are rescaled (see the file comment).
void refresh_session_styles(editor::EditorState& editor, diag::DiagnosticSink& sink, StyleRescale scale);

}  // namespace hefesto::route
