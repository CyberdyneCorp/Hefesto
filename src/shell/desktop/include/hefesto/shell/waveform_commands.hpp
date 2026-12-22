// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waveform viewer's commands (M9 R11, task 17.2; capability
// simulation-command "Subcommand table", simulation-ui-and-crossprobe
// "Viewer input on every platform": every viewer action that changes saved
// state goes through the command API). The desktop window attaches them to
// `sim view`, `sim cursor` and `sim probe -selection` through
// sim::Session::viewer (viewer_hook); a session without a window keeps
// `sim <option>: requires a layout or waveform window`.
//
//   view panel add <k>        inserts an empty panel at k (1 .. panels + 1);
//                             returns the panel count
//   view panel remove <k>     removes panel k and its traces (not the last
//                             panel); returns the panel count
//   view trace add <job> <plot> <vector> [-panel <k>] [-mode <m>]
//                             adds the vector of the job's plot to panel k
//                             (default 1) in display mode m (db, mag, phase,
//                             phase-unwrap, re, im; complex vectors only);
//                             returns the trace's legend
//   view trace remove <job> <plot> <vector>
//                             returns the trace count
//   view axis x|y lin|log     returns the mode
//   view fit                  fit all; returns the x range (two numbers)
//   cursor a|b [<x>]          sets cursor a or b at x, or returns its
//                             position (an empty list when not placed)
//
// Numbers are returned with %.17g. Errors carry SIM-CMD codes: SIM-CMD-001
// (usage), SIM-CMD-004 (a bad number), SIM-CMD-006 (no such job, plot or
// vector, or a refused trace).
//
// Toolkit-free and unit-tested (tests/unit/shell/waveform_commands_test.cpp).
//
// Owner: SHELL (M9 R11, VIEWS).

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/shell/waveform_model.hpp"
#include "hefesto/sim/session.hpp"

namespace hefesto::shell {

/// The jobs the viewer can show: a job's vectors (the job manager's record,
/// else its stored raw file; nullptr when there is no such job) and its
/// corner label.
struct ViewerJobs {
  std::function<const std::vector<sim::Vector>*(const std::string& job)> vectors;
  std::function<std::string(const std::string& job)> corner;
};

using ViewerAnswer = diag::Outcome<std::vector<std::string>>;

/// `sim view <args>` (see the file comment).
[[nodiscard]] ViewerAnswer view_command(WaveformViewer& viewer, const ViewerJobs& jobs,
                                        const std::vector<std::string>& args);

/// `sim cursor a|b [<x>]`.
[[nodiscard]] ViewerAnswer cursor_command(WaveformViewer& viewer, const std::vector<std::string>& args);

/// The jobs of `session`: the job manager's records, else the stored raw
/// files (`sim/<job>/result.raw`), read once and kept in `cache`.
[[nodiscard]] ViewerJobs session_viewer_jobs(const sim::Session& session,
                                             std::shared_ptr<std::map<std::string, std::vector<sim::Vector>>> cache);

/// What the desktop window passes to viewer_hook.
struct ViewerHookParts {
  WaveformViewer* viewer = nullptr;
  ViewerJobs jobs;
  /// `probe -selection`: the window's Probe (the paint under the box, or the
  /// schematic selection); returns the vector names added.
  std::function<ViewerAnswer()> probe_selection;
  /// Called after a command changed the viewer (the window repaints).
  std::function<void()> changed;
};

/// The sim::ViewerHook of a window: `view`, `cursor` and `probe
/// -selection` over `parts`.
[[nodiscard]] sim::ViewerHook viewer_hook(ViewerHookParts parts);

}  // namespace hefesto::shell
