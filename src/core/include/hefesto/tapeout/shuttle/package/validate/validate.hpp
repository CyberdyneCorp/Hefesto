// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Package validation (capability tapeout-shuttle-packages "Reproduced
// program prechecks", "Shuttle export command"; design D8): the structural
// rules a program's precheck would reject before any geometry check
// (required files, file stems and top names, metadata, die area and origin,
// forbidden layers in the written GDS, pin layers, identification cells).
// Geometry, DRC, density, antenna and LVS are the checklist's.
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

#pragma once

#include <algorithm>
#include <filesystem>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

struct ValidationReport {
  std::vector<diag::Diagnostic> messages;

  /// True when no message is an error.
  [[nodiscard]] bool clean() const noexcept {
    return std::none_of(messages.begin(), messages.end(),
                        [](const diag::Diagnostic& d) { return d.severity == diag::Severity::error; });
  }
};

/// Validates the package in `folder` against `profile`, without writing.
[[nodiscard]] ValidationReport validate_package(const ProgramProfile& profile, const std::filesystem::path& folder);

}  // namespace hefesto::tapeout::shuttle
