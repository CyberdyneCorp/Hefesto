// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The interactive comparison of the `--netgen` console (M9 R13; lvs-command
// "netgen command namespace", lvs-comparison-algorithm "verify command",
// "Forced equivalences", "Reset and stepping commands"; decision row
// R13-LVS-2): `compare <cell1> <cell2>` prepares and reduces the pair as
// the top pair of an `lvs` run without a queue and keeps its comparison,
// which `iterate`, `run`, `verify`, `restart` and `equate nodes|elements`
// then step through by hand.
//
// Owner: LVSHIER.

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/lvs/cmp/compare.hpp"
#include "hefesto/lvs/hier/run.hpp"
#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/report/model.hpp"

namespace hefesto::lvs {

/// What one interactive command printed (stdout text, then stderr lines)
/// and its Tcl result.
struct ConsoleOutput {
  std::vector<OutputText> output;
  std::vector<std::string> errors;
  std::string result;
};

/// The comparison of a console `compare`. The two databases must outlive
/// it and must not change while it exists (the console drops it before any
/// other command runs).
class ConsoleComparison {
 public:
  /// `compare`: flattens the unmatched subcells of both cells, reduces
  /// them, writes the contents blocks and the summary into `out`, and
  /// builds the comparison at its initial partition (no comparison when a
  /// circuit has no devices: `Circuit <c> contains no devices.`).
  static std::unique_ptr<ConsoleComparison> start(NetlistDb& db1, CellId cell1, NetlistDb& db2, CellId cell2,
                                                  const RunOptions& options, ConsoleOutput& out);

  /// `iterate`: one refinement round, `Please iterate again.` or, when it
  /// changed nothing, `No fractures made: we're done.`.
  [[nodiscard]] ConsoleOutput iterate();
  /// `run [converge|resolve]` (resolve when omitted).
  [[nodiscard]] ConsoleOutput run(std::string_view mode);
  /// `verify [option]`; the value of `equivalent` and `unique` is the result.
  [[nodiscard]] ConsoleOutput verify(VerifyOption option);
  /// `restart`: the summary of the initial partition (counts only).
  [[nodiscard]] ConsoleOutput restart();
  /// `equate nodes|elements <a> <b>`: the message on stdout when it
  /// succeeds, on stderr when it fails; the result is 1 or 0.
  [[nodiscard]] ConsoleOutput equate(bool nodes, std::string_view a, std::string_view b);
  /// `exhaustive [on|off]` (M9 R14, R14-LVS-1): sets the mode when given and
  /// prints `Exhaustive subdivision ENABLED.` or `... DISABLED.`.
  [[nodiscard]] ConsoleOutput exhaustive(std::optional<bool> on);
  /// `symmetries`: each class that still holds more than one vertex of
  /// each circuit (`Device Automorphism:` / `Net Automorphism:`, its
  /// vertices as `  Circuit 0|1: <name>`, then a divider).
  [[nodiscard]] ConsoleOutput symmetries() const;
  /// `matching node|element <name>`: the other circuit's last vertex of the
  /// class of node or element `name`, an element with its first pin
  /// (`nmos:7/drain`); nullopt when there is none.
  [[nodiscard]] std::optional<std::string> matching(bool nodes, std::string_view name) const;
  /// `print [-list] nodes|elements`: the net or device classes, or with
  /// `-list` each class as a Tcl list in the result.
  [[nodiscard]] ConsoleOutput print_classes(bool nets, bool list) const;

 private:
  ConsoleComparison(NetlistDb& db1, CellId cell1, NetlistDb& db2, CellId cell2, ColumnWidths widths)
      : db1_(db1), db2_(db2), cell1_(cell1), cell2_(cell2), widths_(widths) {}

  [[nodiscard]] ConsoleOutput uninitialized() const;
  [[nodiscard]] std::string first_pin(bool first, std::string_view instance) const;
  void reports(const VerifyOutput& verified, ConsoleOutput& out);

  NetlistDb& db1_;
  NetlistDb& db2_;
  CellId cell1_;
  CellId cell2_;
  ColumnWidths widths_;
  std::unique_ptr<Comparison> comparison_;
};

}  // namespace hefesto::lvs
