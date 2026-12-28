// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The optional sign-off checklist item "Electromigration and IR drop"
// (capability reliability-em-check, "Sign-off checklist item"; design
// D14). Declared by the scaffold; answers CORE-NOTIMPL-016 until the SIGNOFF
// workstream lands it (round 3).
//
// Owner: SIGNOFF.

#pragma once

#include <string_view>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::reliability {

inline constexpr std::string_view kChecklistItemId = "electromigration-ir-drop";

/// Registers the item into tapeout/signoff's checklist registry.
[[nodiscard]] diag::Status register_signoff_item();

}  // namespace hefesto::reliability
