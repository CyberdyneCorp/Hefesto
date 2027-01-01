// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probe targets of the reliability views (capability
// reliability-visualization, "Cross-probing"; openspec/changes/
// m10-reliability design D12). Each function finds the target of an item or
// answers REL-VIS-004 `No <target> for <item>`, with the reason after a
// colon when there is one to give; none changes anything, the
// caller shows the target.
//
// Owner: VIS.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/ir/loads.hpp"
#include "hefesto/reliability/vis/browser.hpp"

namespace hefesto::reliability {

/// The card that a co-simulation deck holds for item `R<k>` of a net's
/// analysis network ("Preparing a co-simulation"): `Rgrid_<net>_<k>`.
[[nodiscard]] std::string grid_card_name(std::string_view net, std::string_view item);

struct TraceLine {
  std::string label;  // `avg`, `limit`, ...
  double value_a = 0.0;
};

/// "Show current": the item's branch current for the waveform viewer.
struct CurrentTrace {
  std::string job;    // empty: the currents came from no job (`estimate`, `table`)
  std::string name;   // `I(VDD/R17)`
  Waveform current;   // A, from the item's first to its second card node
  std::vector<TraceLine> lines;  // the value and the limit of the row's metric, of the whole item
  std::optional<double> t1;      // the run's window
  std::optional<double> t2;
};

/// The current of item `item` of `net` in the EM run `data`, from the first
/// of these that has it:
///  1. (V(a) - V(b)) / R from the co-simulation job the run used, R and the
///     nodes from the job's stored deck;
///  2. the run's own series (redistributed nets);
///  3. the series of the IR run its supply nets came from, or the constant
///     current of a static one; only while that run was made from the same
///     saved layout, extract style and job as the EM run.
/// The lines are those of the item's worst row, or of
/// `metric`; the per-cut values of a cut are multiplied by its cuts. A run
/// made before series were stored (Q-RELIABILITY-41) gives `No current trace
/// for VDD/R17: run <id> does not store it`.
[[nodiscard]] diag::Outcome<CurrentTrace> current_trace(platform::FileSystem& files, const platform::Path& project,
                                                        const RunData& data, std::string_view net,
                                                        std::string_view item, std::string_view metric = {});

/// How the caller finds schematic objects: through the net-name map and the
/// schematic associated with the cell. An empty function finds nothing.
struct SchematicLookup {
  std::function<std::optional<std::string>(std::string_view net)> net;
  std::function<std::optional<std::string>(std::string_view device)> instance;
};

struct SchematicTarget {
  bool instance = false;  // an instance to select, else a net to highlight
  std::string name;
};

/// "Show in schematic": the instance of a device row, else the row's net.
/// `No schematic instance for M1000` or `No schematic net for VDD`.
[[nodiscard]] diag::Outcome<SchematicTarget> schematic_target(const BrowserRow& row, const SchematicLookup& lookup);

/// What the user selected in the layout.
struct LayoutSelection {
  std::string net;
  std::string device;
};

/// "Layout to results": what the run holds for a selected net or device.
struct SelectionResults {
  BrowserFilter filter;              // shows its violations in the browser
  std::vector<EmRow> em;             // its EM rows (EM runs), in file order
  std::vector<DeviceRow> devices;    // its device drops (IR runs)
  std::optional<double> max_drop_mv;  // of the net's nodes, or of the device
};

/// `No reliability result for <item>` when the run holds nothing for it.
[[nodiscard]] diag::Outcome<SelectionResults> results_for(const RunData& data, const LayoutSelection& selection);

}  // namespace hefesto::reliability
