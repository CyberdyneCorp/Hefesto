// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Viewer options of `sim` (probe, view, cursor, annotate) and the options
// whose behaviour other workstreams own (meas, spec, stats: SIMMEAS task
// 15.4; opt: simulation-optimization-hooks, M11).
//
// "Headless and batch use": in a session without a display, `probe
// -selection`, `probe -device`, `view`, `cursor` and `annotate` fail with
// `sim <option>: requires a layout or waveform window`. `probe <net>`
// works headless and returns the net's voltage vector name. The waveform
// viewer itself is the desktop shell's (SHELL, task 17.2): until it
// attaches, a session with a display answers the same error, because no
// waveform window is open.
//
// Owner: SIMCMD.

#include <string>

#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/not_implemented.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

Result viewer_cmd(Call& call) {
  const bool net_probe = call.option == "probe" && call.args.size() == 1 && !call.args[0].starts_with("-");
  if (net_probe) {
    return Result::success(list_value({"v(" + ascii_lower(call.args[0]) + ")"}));
  }
  if (call.option == "probe" && call.args.size() > 1) {
    return call.usage();
  }
  return Call::fail(cmd_codes::kNeedsWindow, "sim " + call.option + ": requires a layout or waveform window");
}

Result delegated_cmd(Call& call) {
  const std::string owner = call.option == "opt" ? "simulation-optimization-hooks, M11"
                                                 : "simulation-measurements-and-statistics, SIMMEAS task 15.4";
  return Call::fail(not_implemented("sim " + call.option + " (" + owner + ")"));
}

}  // namespace hefesto::sim::cmdimpl
