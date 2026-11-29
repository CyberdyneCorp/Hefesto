// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `iroute` command and `iroute saveParameters` (capability
// router-maze-iroute; openspec/changes/m10-plot-route/design.md D12, D14,
// "Area contracts" IROUTE).
//
// Round 2 (tasks.md 11.1): dispatch, help and the parameter subcommands
// (`contacts`, `layers`, `search`, `spacings`, `verbosity`, `version`,
// `wizard`, `saveParameters`). `iroute route` and `iroute` with no argument
// still fail with CORE-NOTIMPL-010 until task 11.2.
// cmd::register_all_commands calls register_iroute_commands.
//
// Owner: IROUTE.

#pragma once

#include <ostream>
#include <string>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/route/iroute/session.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::route {

/// Adds `iroute`; false on a duplicate.
[[nodiscard]] bool register_iroute_commands(cmd::CommandRegistry& registry);

/// The text `iroute saveParameters` writes for `session` (Magic's exact
/// format, spacings per Q-LEGACY-43). ROUTE-IROUTE-002 when the session has
/// no irouter style.
[[nodiscard]] diag::Status save_parameters(const IrouteSession& session, const tech::Technology& tech,
                                           bool magic_compat, std::ostream& out);

namespace iroute {

/// One spacing value as saveParameters writes it (Q-LEGACY-43, branch point
/// of design D5): magic-compat ON the bare internal-unit integer, as Magic;
/// OFF with the `i` suffix, so `source` reads it back in internal units
/// under any `units` setting and after `scalegrid`.
[[nodiscard]] std::string format_saved_spacing(int value, bool magic_compat);

}  // namespace iroute

}  // namespace hefesto::route
