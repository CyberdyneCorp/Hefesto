// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Viewer options of `sim` (probe, view, cursor, annotate) and the option
// whose behaviour another milestone owns (opt: simulation-optimization-
// hooks, M11). meas, spec and stats are meas_cmds.cpp's (M9 R10).
//
// "Headless and batch use": in a session without a display, `probe
// -selection`, `probe -device`, `view`, `cursor` and `annotate` fail with
// `sim <option>: requires a layout or waveform window`. `probe <net>`
// works headless and returns the net's voltage vector name. The waveform
// viewer itself is the desktop shell's (SHELL, task 17.2): since M9 R11 a
// window attaches it as Session::viewer, which then answers `view`,
// `cursor` and `probe -selection`; without it (headless, or no window yet)
// they fail as above. `probe -device` and `annotate` keep that error.
//
// Owner: SIMCMD.

#include <string>

#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

namespace {

// M9 R11: the options an attached viewer answers.
bool viewer_answers(const Call& call) {
  if (call.option == "probe") {
    return call.args.size() == 1 && call.args[0] == "-selection";
  }
  return call.option == "view" || call.option == "cursor";
}

}  // namespace

Result viewer_cmd(Call& call) {
  const bool net_probe = call.option == "probe" && call.args.size() == 1 && !call.args[0].starts_with("-");
  if (net_probe) {
    return Result::success(list_value({"v(" + ascii_lower(call.args[0]) + ")"}));
  }
  if (call.option == "probe" && call.args.size() > 1) {
    return call.usage();
  }
  if (call.session.viewer && viewer_answers(call)) {
    const auto answer = call.session.viewer(call.option, call.args);
    if (!answer.ok()) {
      return Call::fail(answer.error());
    }
    return Result::success(list_value(answer.value()));
  }
  return Call::fail(cmd_codes::kNeedsWindow, "sim " + call.option + ": requires a layout or waveform window");
}

// M9 R11 (R11-DEC-2): `opt` answers SIM-CMD-016 until M11 lands the
// optimisation sessions; it was the last CORE-NOTIMPL-009 user.
Result delegated_cmd(Call& call) {
  return Call::fail(cmd_codes::kOptBeforeM11,
                    "sim " + call.option + ": not available before M11 (simulation-optimization-hooks)");
}

}  // namespace hefesto::sim::cmdimpl
