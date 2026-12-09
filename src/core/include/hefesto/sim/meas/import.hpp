// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Import of ngspice measure statements (capability simulation-measurements-
// and-statistics "Import of ngspice measure statements"): `.meas`/`.measure`
// at top level of a deck and `meas`/`measure` commands inside `.control`
// blocks become Hefesto measurements marked `imported`. The statements stay
// in the deck, so ngspice prints its own values in the job log (the
// debug-build cross-check reads them, Q-SIMADV-10).
//
// Owner: SIMMEAS (M9 R10, task 15.4).

#pragma once

#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/sim/meas/meas.hpp"

namespace hefesto::sim {

struct MeasImport {
  std::vector<Measurement> measurements;
  /// SIM-MEAS-005 `Measure <name>: form not supported; computed by ngspice
  /// only`, one per statement Hefesto does not map; SIM-MEAS-010 once when
  /// the deck holds more than kMaxImportedStatements statements.
  std::vector<diag::Diagnostic> warnings;
};

/// The measurements of the deck's statements, in deck order (`+`
/// continuation lines joined; a later statement with the same name,
/// case-insensitively, replaces the earlier one, as in ngspice).
[[nodiscard]] MeasImport import_measure_statements(const std::vector<std::string>& deck_lines);

/// The testbench's measurement list after a deck regeneration: the
/// user's measurements, then the newly imported ones whose names the user
/// does not use (the imported ones are always replaced).
[[nodiscard]] std::vector<Measurement> merge_imported(const std::vector<Measurement>& current,
                                                      const std::vector<Measurement>& imported);

}  // namespace hefesto::sim
