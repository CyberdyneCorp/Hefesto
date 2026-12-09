// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Package validation (capability tapeout-shuttle-packages "Reproduced
// program prechecks", "Shuttle export command"; design D8): the structural
// rules a program's precheck would reject before any geometry check, on the
// files as written:
// - every required file present (TAPEOUT-SHUTTLE-320);
// - the top name follows the profile's top rule (-311);
// - the layout file's only top structure and its stem equal the top (-321);
// - the database unit is 0.001 um when the profile requires it (-323);
// - no forbidden layer/datatype in the GDS (-322; layers named without a
//   GDS number are the checklist's Layer check);
// - each identification cell referenced exactly once (-313);
// - the metadata file valid (Tiny Tapeout info.yaml, IHP doc/info.json);
// - the gate-level netlist has the power pins (-318/-319).
// Geometry, DRC, density, antenna and LVS are the checklist's.
//
// Owner: PACKAGE.

#pragma once

#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

struct ValidationReport {
  std::vector<diag::Diagnostic> messages;
  std::string top;                 // the top name validated against
  std::vector<std::string> files;  // the package paths checked, in profile order

  /// True when no message is an error.
  [[nodiscard]] bool clean() const noexcept {
    return std::none_of(messages.begin(), messages.end(),
                        [](const diag::Diagnostic& d) { return d.severity == diag::Severity::error; });
  }
};

/// What the export knows; empty members are inferred from the folder.
struct ValidateOptions {
  std::string top;
  std::string slot;
  std::string option;      // identification option ("cob"); empty = none selected
  std::string repository;  // IHP repository name; empty = IHP__<doc/info.json name>
  std::map<std::string, std::string, std::less<>> extra;  // {version}, {trl_kind}, {netlist_ext}
  std::optional<std::string> layout_format;
};

/// Validates the package in `folder` against `profile`, without writing.
[[nodiscard]] ValidationReport validate_package(const ProgramProfile& profile, const std::filesystem::path& folder);

/// validate_package with what the export knows.
[[nodiscard]] ValidationReport validate_package(const ProgramProfile& profile, const std::filesystem::path& folder,
                                                const ValidateOptions& options);

/// nullopt when `top` follows the profile's top rule, else the
/// TAPEOUT-SHUTTLE-311 error; `metadata_top` is the value of a `from_field`
/// rule's field (empty: not checked).
[[nodiscard]] std::optional<diag::Diagnostic> check_top_rule(const ProgramProfile& profile, const std::string& top,
                                                             const std::string& metadata_top = {});

}  // namespace hefesto::tapeout::shuttle
