// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Density reports: JSON (schema hefesto.density/1), the table and the
// reference text (capability tapeout-fill-and-density "Density report";
// Q-TAPEOUT-50; design D11 and "Area contracts" REPORT). write_reports() is
// declared in fill/api.hpp and defined here: <dir>/<top>.json, <top>.txt
// and, for check-density rule sets, <top>.check_density.log, each written
// atomically (TAPEOUT-DENSITY-010 when one cannot be).
//
// Owner: REPORT.

#pragma once

#include <string>
#include <string_view>

#include "hefesto/tapeout/fill/api.hpp"

namespace hefesto::tapeout::fill {

/// The JSON schema id.
inline constexpr std::string_view kDensitySchema = "hefesto.density/1";

/// The JSON report: fixed key order (schema, pdk, version, rule_set,
/// rule_set_origin, boundary_source, boundary [µm], pass, notes, rules);
/// per rule id, layer, scope, min, max, label ("exact" or "native (not
/// sign-off)"), exclusive (only when true), checked, blocking,
/// value/value_raw, true_window, unmerged, pass (for a rule that is not
/// checked `result: "not measured"` instead, never a pass), stopped, windows (origin and size in µm, value, reference,
/// true_window, differs, pass), windows y then x. Values print with three
/// decimals; `<key>_raw` holds the shortest exact decimal of the double.
[[nodiscard]] std::string to_json(const DensityReport& report);
/// A plain-text table: one line per rule, then the notes and the verdict.
[[nodiscard]] std::string to_table(const DensityReport& report);
/// check_density.py's text, for check_density rule sets (empty otherwise):
/// the data lines and the report part exactly; Magic's console lines are
/// not reproduced (Q-TAPEOUT-78).
[[nodiscard]] std::string to_reference_text(const DensityReport& report);

/// The ids of the rules with no verdict (`checked` false), joined with ", ";
/// empty when every rule was measured.
[[nodiscard]] std::string unmeasured_rules(const DensityReport& report);

/// `s` as a JSON string literal (quotes and control characters escaped).
[[nodiscard]] std::string json_quote(std::string_view s);

/// A double as Python's repr() prints it (shortest round trip, `.0` for
/// integral values, exponent form below 1e-4 or from 1e16).
[[nodiscard]] std::string python_repr(double v);

}  // namespace hefesto::tapeout::fill
