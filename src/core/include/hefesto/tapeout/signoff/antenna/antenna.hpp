// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The antenna item (capability tapeout-signoff-checklist "Antenna check
// item"; openspec/changes/m13-tapeout-signoff/design.md D7). Area contract
// published by the round-1 scaffold; run_antenna answers not-run with
// CORE-NOTIMPL-011 until ENGINE (round 2).
//
// Owner: ENGINE (scaffold stub: SCAFFOLD).

#pragma once

#include <atomic>

#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"

namespace hefesto::tapeout::signoff {

class SignoffSession;  // session/session.hpp

[[nodiscard]] ProviderOutcome run_antenna(SignoffSession& session, const ItemSpec& spec,
                                          const std::atomic<bool>& cancel);

}  // namespace hefesto::tapeout::signoff
