// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-tapeout-fill tasks.md 2.2): empty
// text, and write_reports() answers CORE-NOTIMPL-011, until REPORT lands
// (tasks.md 6.6).
//
// Owner: REPORT.

#include "hefesto/tapeout/fill/report/report.hpp"

#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

std::string to_json(const DensityReport& /*report*/) {
  return {};
}

std::string to_table(const DensityReport& /*report*/) {
  return {};
}

std::string to_reference_text(const DensityReport& /*report*/) {
  return {};
}

diag::Status write_reports(const DensityReport& /*report*/, const ReportPaths& /*paths*/) {
  return not_implemented("density reports");
}

}  // namespace hefesto::tapeout::fill
