// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Preparing a co-simulation (capability reliability-ir-drop, "Load current
// sources": "Preparing a co-simulation"; Q-RELIABILITY-16;
// openspec/changes/m10-reliability design D10): the grid writer, which
// replaces the supply nets of a layout DUT by their analysis networks, and
// the submission of the prepared job. Internal to the reliability area.
//
// Owner: COSIM.

#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/sim/deck/deck.hpp"

namespace hefesto::cmd {
class CommandContext;
}

namespace hefesto::reliability::cosim {

/// A supply net's network and the nodes its port is tied to.
struct GridNet {
  AnalysisNetwork network;
  std::vector<std::pair<std::size_t, double>> sources;  // node, R_s (ohms)
};

/// The DUT text of cell `cell` with each net of `grids` replaced:
///  - the device terminals of the load points go to `<net>.g<k>`, k the
///    load node's canonical index;
///  - one card `Rgrid_<net>_<i> <net>.g<a> <net>.g<b> <ohms>` per resistor,
///    i its item index (a zero resistance is written as 1e-3 ohms, as
///    ngspice would take it);
///  - the port `<net>` reaches each source node through `Rsrc_<net>_<j>`,
///    or `Vsrc_<net>_<j>` with 0 V when R_s is 0;
/// and a net-name entry per node. REL-IR-006 when the DUT has no
/// subcircuit `cell` or no card for a load's device.
[[nodiscard]] diag::Outcome<sim::DutReplacement> write_grids(const std::vector<std::string>& dut_lines,
                                                             const std::string& cell,
                                                             const std::vector<GridNet>& grids, double um_per_unit);

/// `irdrop -source cosim -prepare`: re-prepares the deck of the base job's
/// (options.job, or the newest completed job) testbench with the grids of
/// the run's supplies, submits it through the session's job manager and
/// waits until it is stored; its id. `waiting` is called while the job runs
/// and cancels it by returning false (REL-CMD-004). REL-IR-006 when the base
/// job is not a transient or operating-point job of a layout DUT of the
/// analysed cell.
[[nodiscard]] diag::Outcome<std::string> prepare_job(cmd::CommandContext& ctx, editor::EditorState& editor,
                                                     const IrOptions& options, const std::function<bool()>& waiting);

}  // namespace hefesto::reliability::cosim
