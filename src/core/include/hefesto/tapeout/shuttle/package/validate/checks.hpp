// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Mapping of a profile's checks to sign-off items (capability
// tapeout-shuttle-packages "Reproduced program prechecks"; design D4, D8):
// the summary shown is keyed by the program's own check names and in the
// program's order, whatever order the sign-off port answered in:
// - a check whose `pdk_variants` excludes the project's variant is left out
//   (ChipFoundry `pdnmulti` on sky130A);
// - a repository-policy check (`external`) is `external`, with the link to
//   the program's own precheck as its message;
// - a check the port did not report is `not-run`;
// - `ready` needs the port's `ready` and no blocking item: an `error`
//   severity item that is `fail` or `not-run`.
//
// Owner: PACKAGE.

#pragma once

#include <string_view>

#include "hefesto/tapeout/shuttle/ports/signoff_port.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

/// The profile's checks for `pdk_variant` (empty: every check) with the
/// port's results applied.
[[nodiscard]] SignoffSummary map_signoff(const ProgramProfile& profile, const SignoffSummary& from_port,
                                         std::string_view pdk_variant);

/// True when `item` keeps the package from being ready.
[[nodiscard]] bool blocks_ready(const SignoffItem& item) noexcept;

}  // namespace hefesto::tapeout::shuttle
