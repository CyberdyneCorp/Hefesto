// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Target folder rules (capability tapeout-shuttle-packages "Package layout
// templates", "Package input limits"; design D9; Q-TAPEOUT-30): a target is
// accepted when it is empty (or missing), a clone of the program template
// (the profile's `template_marker`), or a previous Hefesto export (a
// Hefesto-written MANIFEST.sha256); anything else is refused.
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

#pragma once

#include <cstdint>
#include <filesystem>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

enum class TargetKind : std::uint8_t { empty, template_clone, previous_export };

/// The kind of `folder`; an error when it is refused (with the reason).
[[nodiscard]] diag::Outcome<TargetKind> inspect_target(const std::filesystem::path& folder,
                                                       const ProgramProfile& profile);

}  // namespace hefesto::tapeout::shuttle
