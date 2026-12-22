// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Viewer state persistence (M9 R11, task 17.2; capability
// simulation-ui-and-crossprobe "Viewer state persistence"): the waveform
// viewer's configuration of a testbench is stored in the project as
// `simulations/<testbench>/views.json` and restored when the testbench is
// reopened: panels, traces (job id, plot name, vector name, panel, display
// mode), axis modes, the x range and the cursor positions. A trace whose job
// or vector no longer exists is restored as a placeholder labeled
// `missing: <vector> [<job>]`.
//
//   {"version": 1, "panels": 2,
//    "axes": {"x": "lin", "y": "log", "range": [0, 2e-08]},
//    "cursors": {"a": 2e-09, "b": null},
//    "traces": [{"job": "j1", "plot": "tran1", "vector": "v(out)",
//                "panel": 1, "mode": "db"}]}
//
// Crafted-input limits (both modes, proposed row R11-SHELL-1): a views.json
// is read up to kMaxViewsBytes; more than kMaxViewPanels panels or
// kMaxViewTraces traces, a malformed document or a field of the wrong type
// refuses the whole file (SIM-CMD-014), and the viewer keeps its traces.
//
// Toolkit-free and unit-tested (tests/unit/shell/waveform_views_test.cpp).
//
// Owner: SHELL (M9 R11, VIEWS).

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/shell/waveform_commands.hpp"
#include "hefesto/shell/waveform_model.hpp"

namespace hefesto::shell {

inline constexpr std::size_t kMaxViewsBytes = std::size_t{1} << 20;
inline constexpr std::size_t kMaxViewPanels = 64;
inline constexpr std::size_t kMaxViewTraces = 1024;

struct ViewTraceState {
  std::string job;
  std::string plot;
  std::string vector;
  std::size_t panel = 0;  // 0-based
  std::string mode = "db";  // complex display mode; `phase-unwrap` for unwrapped phase
  friend bool operator==(const ViewTraceState&, const ViewTraceState&) = default;
};

struct ViewState {
  std::size_t panels = 1;
  std::vector<ViewTraceState> traces;
  bool x_log = false;
  bool y_log = false;
  std::optional<std::pair<double, double>> x_range;
  std::optional<double> cursor_a;
  std::optional<double> cursor_b;
  friend bool operator==(const ViewState&, const ViewState&) = default;
};

/// The state of `viewer` (placeholders keep their job, plot and vector).
[[nodiscard]] ViewState capture_view_state(const WaveformViewer& viewer);

[[nodiscard]] std::string view_state_json(const ViewState& state);
[[nodiscard]] diag::Outcome<ViewState> parse_view_state(std::string_view text);

/// `simulations/<testbench>/views.json` (relative to the project).
[[nodiscard]] platform::Path views_path(std::string_view testbench);

[[nodiscard]] diag::Status save_view_state(platform::FileSystem& files, std::string_view testbench,
                                           const ViewState& state);
/// nullopt when the testbench has no views.json.
[[nodiscard]] diag::Outcome<std::optional<ViewState>> load_view_state(platform::FileSystem& files,
                                                                      std::string_view testbench);

/// Replaces the viewer's contents with `state`: each trace from its job's
/// vectors, or a placeholder when the job, its plot or the vector is gone.
/// Returns the number of placeholders.
std::size_t restore_view_state(WaveformViewer& viewer, const ViewState& state, const ViewerJobs& jobs);

}  // namespace hefesto::shell
