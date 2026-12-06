// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Target folder rules (capability tapeout-shuttle-packages "Package layout
// templates", "Package input limits"; design D9; Q-TAPEOUT-30): a target is
// accepted when it is empty (or missing), a clone of the program template
// (every path of the profile's `template_marker` exists), or a previous
// Hefesto export (a MANIFEST.sha256 whose first line is Hefesto's header,
// read within 1 MiB and 16 384 lines); anything else is refused. The target
// itself must not be a symbolic link; its ancestors are not checked
// (Q-TAPEOUT-161).
//
// Owner: PACKAGE.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

enum class TargetKind : std::uint8_t { empty, template_clone, previous_export };

/// "empty", "template clone" or "previous export" (summaries, the wizard).
[[nodiscard]] std::string_view target_kind_name(TargetKind kind) noexcept;

/// What inspect_target_info found.
struct TargetInfo {
  TargetKind kind = TargetKind::empty;
  /// previous_export: the files the earlier manifest lists, sorted.
  std::vector<std::string> previous_files;
};

/// The kind of `folder`; TAPEOUT-SHUTTLE-302 when it is refused (with the
/// reason), -303 when it is a symbolic link.
[[nodiscard]] diag::Outcome<TargetKind> inspect_target(const std::filesystem::path& folder,
                                                       const ProgramProfile& profile);

/// inspect_target with the earlier manifest's file list.
[[nodiscard]] diag::Outcome<TargetInfo> inspect_target_info(const std::filesystem::path& folder,
                                                            const ProgramProfile& profile);

}  // namespace hefesto::tapeout::shuttle
