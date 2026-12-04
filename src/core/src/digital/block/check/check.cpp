// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the consistency checks (tasks.md 4.3, 4.7 replace them).
//
// Owner: IMPORT.

#include "hefesto/digital/block/check/check.hpp"

#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

const GdsStructure* GdsSummary::find(std::string_view name) const {
  for (const auto& s : structures) {
    if (s.name == name) {
      return &s;
    }
  }
  return nullptr;
}

bool GdsSummary::is_top(std::string_view /*name*/) const {
  return false;
}

std::optional<PicoRect> GdsSummary::bbox(std::string_view /*name*/) const {
  return std::nullopt;
}

std::vector<std::string> GdsSummary::hierarchy(std::string_view /*name*/) const {
  return {};
}

diag::Outcome<GdsSummary> scan_gds(gds::ByteSource& /*source*/) {
  return not_implemented("digital::scan_gds");
}

std::vector<CheckFinding> run_checks(const CheckInputs& /*inputs*/) {
  return {};
}

std::vector<diag::Diagnostic> check_diagnostics(const std::vector<CheckFinding>& /*findings*/) {
  return {not_implemented("digital::check_diagnostics")};
}

std::optional<std::string> declared_design(std::string_view /*view*/, std::string_view /*text*/) {
  return std::nullopt;
}

std::vector<std::string> netlist_ports(std::string_view /*view*/, std::string_view /*text*/,
                                       std::string_view /*name*/) {
  return {};
}

}  // namespace hefesto::digital
