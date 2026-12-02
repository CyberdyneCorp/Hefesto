// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Pin and power-pin items (capability tapeout-signoff-checklist "Pin and
// power-pin checks", "Results from other capabilities"; openspec/changes/
// m13-tapeout-signoff/design.md D10, Q-TAPEOUT-69). Area contract
// published by the round-1 scaffold; both items answer not-run with
// CORE-NOTIMPL-011 until PINS (round 2).
//
// Owner: PINS (scaffold stubs: SCAFFOLD).

#pragma once

#include <optional>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"

namespace hefesto::tapeout::signoff {

class SignoffSession;  // session/session.hpp

/// The files the pin items read (Q-TAPEOUT-69).
struct PinInputs {
  std::optional<platform::Path> template_def;  // from the profile
  std::optional<platform::Path> lef;           // from the request
  std::optional<platform::Path> verilog;       // from the request
};

[[nodiscard]] ItemResult check_pins(SignoffSession& session, const ChecklistProfile& profile, const PinInputs& inputs);
[[nodiscard]] ItemResult check_power_pins(SignoffSession& session, const ChecklistProfile& profile,
                                          const PinInputs& inputs);

}  // namespace hefesto::tapeout::signoff
