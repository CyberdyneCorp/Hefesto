// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The readiness summary (capability tapeout-shuttle-packages "Submission
// readiness summary", "Program sources and verification", "Shuttle export
// command"; design D8): `ready` needs a clean validation, a ready sign-off
// and no draft; unverified profile facts are listed but never block
// (Q-TAPEOUT-15). The exit status is 0 (written and ready), 1 (written, not
// ready) or 2 (nothing written).
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/package/validate/validate.hpp"
#include "hefesto/tapeout/shuttle/ports/signoff_port.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

inline constexpr int kExitReady = 0;
inline constexpr int kExitNotReady = 1;
inline constexpr int kExitNothingWritten = 2;

struct Readiness {
  bool ready = false;
  std::vector<std::string> blocking;  // program names of the blocking items, and other blocking reasons
  std::vector<UnverifiedFact> unverified;
  std::vector<std::string> external_steps;
  std::string verified_on;  // Verification::last_confirmed
  int exit_status = kExitNothingWritten;
};

/// The readiness of a package that was `written` (or not) with `profile`.
[[nodiscard]] diag::Outcome<Readiness> build_readiness(const ProgramProfile& profile,
                                                       const ValidationReport& validation,
                                                       const SignoffSummary& signoff, bool draft, bool written);

}  // namespace hefesto::tapeout::shuttle
