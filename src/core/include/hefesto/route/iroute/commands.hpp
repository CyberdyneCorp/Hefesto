// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `iroute` command and `iroute saveParameters` (capability
// router-maze-iroute; openspec/changes/m10-plot-route/design.md D12, D14,
// "Area contracts" IROUTE).
//
// Dispatch, help and the parameter subcommands (`contacts`, `layers`,
// `search`, `spacings`, `verbosity`, `version`, `wizard`,
// `saveParameters`; tasks.md 11.1), and `iroute route` and the bare
// `iroute` (tasks.md 11.2): options, endpoints, the prompt host, the
// `-timeout` deadline on the invocation's cancel token, the maze engine and
// the result handling. cmd::register_all_commands calls
// register_iroute_commands.
//
// Owner: IROUTE.

#pragma once

#include <optional>
#include <ostream>
#include <string>
#include <string_view>

#include "hefesto/cmd/coordinates.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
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

/// One `-sPoint` / `-dRect` coordinate (Q-LEGACY-45, branch point of design
/// D5). magic-compat ON as Magic: the word must pass StrIsNumeric (strtod
/// reads a number at its start, so `1um` and `inf` pass) and is then read
/// by cmdParseCoord, which takes a word it cannot parse as 0 with its
/// "cannot be parsed" warning to `sink`. OFF: the standard coordinate
/// parser must read the whole value (unit suffixes and expressions
/// included). nullopt when the word is rejected, or when its value lies
/// outside the usable plane in either setting (Q-LEGACY-122); the caller
/// reports "Nonnumeric coordinate". Both settings take the `-dRect` corners in
/// any order: Magic's GeoTransRect orders them (Q-LEGACY-123).
[[nodiscard]] std::optional<db::Coord> parse_route_coord(std::string_view word, const cmd::CoordinateUnits& units,
                                                         cmd::Axis axis, bool magic_compat,
                                                         diag::DiagnosticSink* sink);

/// What `iroute route` reports when the start already connects to the
/// destination (Q-LEGACY-42, branch point of design D5): magic-compat ON
/// Magic's error `Route Failed.`; OFF the information `Already routed.`.
/// The scripting result is `Route already routed` in both settings.
struct AlreadyRoutedReport {
  bool error = true;
  std::string text;
};
[[nodiscard]] AlreadyRoutedReport report_already_routed(bool magic_compat);

}  // namespace iroute

}  // namespace hefesto::route
