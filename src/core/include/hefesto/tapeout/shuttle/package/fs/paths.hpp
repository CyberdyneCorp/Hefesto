// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Package path templates (capability tapeout-shuttle-packages "Package
// layout templates", "Package input limits"; design D9, D12; Q-TAPEOUT-24):
// a profile's `package` entries with `{top}`, `{pdk}` and `{slot}` expanded
// and checked against the path rules.
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

/// The values of the path placeholders.
struct Placeholders {
  std::string top;
  std::string pdk;
  std::string slot;
};

/// One package file to write, its path expanded and checked.
struct PlannedFile {
  std::string path;  // relative, '/'-separated
  Generator generator = Generator::copy;
  bool required = true;
  std::optional<std::string> source;

  friend bool operator==(const PlannedFile&, const PlannedFile&) = default;
};

/// Expands every `package` entry of `profile`; an error names the first
/// path that breaks a rule of Q-TAPEOUT-24.
[[nodiscard]] diag::Outcome<std::vector<PlannedFile>> expand_paths(const ProgramProfile& profile,
                                                                   const Placeholders& values);

}  // namespace hefesto::tapeout::shuttle
