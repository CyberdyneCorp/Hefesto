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

#include "hefesto/platform/file_system.hpp"

#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"

namespace hefesto::tapeout::signoff {

class SignoffSession;  // session/session.hpp

[[nodiscard]] ProviderOutcome run_antenna(SignoffSession& session, const ItemSpec& spec,
                                          const std::atomic<bool>& cancel);
/// run_antenna with the extracted `.ext` files written to `extract_dir`
/// (`extract path`); empty: the session's default.
[[nodiscard]] ProviderOutcome run_antenna(SignoffSession& session, const ItemSpec& spec,
                                          const std::atomic<bool>& cancel, const platform::Path& extract_dir);

}  // namespace hefesto::tapeout::signoff
