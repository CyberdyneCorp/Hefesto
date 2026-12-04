// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Density reports: JSON (schema hefesto.density/1), the table and the
// reference text (capability tapeout-fill-and-density "Density report";
// Q-TAPEOUT-50; design D11 and "Area contracts" REPORT). write_reports() is
// declared in fill/api.hpp and defined here. Scaffold declarations; they
// answer CORE-NOTIMPL-011 (empty text) until REPORT lands.
//
// Owner: REPORT.

#pragma once

#include <string>

#include "hefesto/tapeout/fill/api.hpp"

namespace hefesto::tapeout::fill {

[[nodiscard]] std::string to_json(const DensityReport& report);
[[nodiscard]] std::string to_table(const DensityReport& report);
/// check_density.py's text, for check_density rule sets.
[[nodiscard]] std::string to_reference_text(const DensityReport& report);

}  // namespace hefesto::tapeout::fill
