// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Template instantiation (capability hefesto-onboarding-and-help, "Template
// format and limits"; Q-TAPEOUT-148; design D12): the placeholders `{name}`,
// `{pdk}` and `{pdk_version}` are replaced in every destination, in the top
// cell and in the files marked `substitute`, in one left-to-right pass (a
// value is never scanned again). The path rules are checked again on every
// destination after the replacement, and every component of every target
// path is checked with lstat while the files are written.
//
// Owner: PROJECT.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/ops/templates/registry.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::templates {

struct Substitution {
  std::string name;         // the project name (also the default top cell)
  std::string pdk;          // the PDK variant, e.g. "sky130A"
  std::string pdk_version;  // the full 40-hex version

  friend bool operator==(const Substitution&, const Substitution&) = default;
};

/// `text` with the three placeholders replaced (one pass).
[[nodiscard]] std::string substitute(std::string_view text, const Substitution& values);

struct PlannedFile {
  std::string dest;   // relative to the project folder, placeholders replaced
  std::string bytes;

  friend bool operator==(const PlannedFile&, const PlannedFile&) = default;
};

/// Reads the template's files and replaces the placeholders, in manifest
/// order; nothing is written. OPS-TEMPLATE-005 when a destination breaks a
/// path rule after the replacement, OPS-TEMPLATE-008 when two coincide.
[[nodiscard]] diag::Outcome<std::vector<PlannedFile>> plan_files(const LoadedTemplate& loaded,
                                                                 const Substitution& values,
                                                                 const TemplateLimits& limits = {});

/// Writes planned files below `folder` (which must exist), creating the
/// subfolders they need. Every component below `folder`, and `folder`
/// itself, is checked with lstat before a file is written (OPS-TEMPLATE-006
/// for a symbolic link).
[[nodiscard]] diag::Status write_files(const std::vector<PlannedFile>& files, platform::FileSystem& fs,
                                       const platform::Path& folder);

}  // namespace hefesto::ops::templates
