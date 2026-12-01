// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `mazeroute <netfile>`: native port of the Tcl procedure of mazeroute.tcl
// (capability scripting-auxiliary-tools, "Netlist maze-routing script";
// openspec/changes/m10-plot-route/design.md D15; Q-SCRIPT-30 replicate).
//
// The file's first line is skipped; blank lines separate nets; the
// terminals of a net are routed as a chain, `iroute route -dlabel
// <previous> -slabel <current> -timeout 3` for each terminal after the
// first, every route issued through the command layer so the console and
// the Tcl results are Magic's. route_result_accepted() is `routenet`'s
// acceptance, kept for the maze helper (tasks.md 13.3).
//
// Branch points (docs/decisions/open-questions/SCRIPT.md):
//   - Q-SCRIPT-60 netlist lines: ON only an empty line separates nets (the
//     script); OFF a line of spaces and tabs also separates nets and a line
//     starting with `#` is a comment;
//   - Q-SCRIPT-61 interrupt: ON each route clears a pending interrupt as
//     Magic's Tcl dispatch does, so the file goes on; OFF a user interrupt
//     (pending, or counted by `iroute`) ends the file, a route's own
//     timeout does not;
//   - Q-SCRIPT-62 a netlist file over kMaxNetFileBytes is refused (both);
//   - Q-SCRIPT-63 the file is read whole and closed before the first route
//     (Magic leaves the channel open; both).
//
// Owner: MAZETOOL (openspec/changes/m10-plot-route/design.md, ownership table).

#pragma once

#include <cstddef>
#include <functional>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"

namespace hefesto::tools {

/// Q-SCRIPT-62: the largest netlist file `mazeroute` reads (64 MiB).
inline constexpr std::size_t kMaxNetFileBytes = std::size_t{64} << 20U;

/// Runs one command, given as its words, through the command layer.
class CommandRunner {
 public:
  CommandRunner() = default;
  CommandRunner(const CommandRunner&) = delete;
  CommandRunner& operator=(const CommandRunner&) = delete;
  virtual ~CommandRunner() = default;

  virtual cmd::CommandResult run(const std::vector<std::string>& words) = 0;
};

/// How the lines of the netlist file are read (Q-SCRIPT-60).
enum class NetLineRules : unsigned char {
  script,   // magic-compat ON: only an empty line separates nets
  netlist,  // OFF: also a line of blanks; a line starting with `#` is a comment
};

struct MazeRouteOptions {
  NetLineRules lines = NetLineRules::script;
  /// Called after each route with its result; true ends the file (the
  /// interrupt with magic-compat OFF, Q-SCRIPT-61). Empty: never.
  std::function<bool(const cmd::CommandResult&)> stop_after;
  /// A failed route ends the file as a Tcl error would end the procedure
  /// (strict mode: every failed command raises).
  bool strict = false;
};

struct MazeRouteSummary {
  std::size_t nets = 0;      // nets with at least one terminal
  std::size_t routes = 0;    // `iroute route` commands issued
  std::size_t accepted = 0;  // routes whose result route_result_accepted() takes
  bool stopped = false;      // ended by MazeRouteOptions::stop_after
  /// The route that raised a script error; it ended the file.
  std::optional<cmd::CommandResult> error;
};

/// `routenet`'s acceptance (mazeroute.tcl:507-516): `Route success`,
/// `Route best before interrupt` and `Route already routed`.
[[nodiscard]] bool route_result_accepted(std::string_view result) noexcept;

/// The words of the chain route from `destination` to `source`.
[[nodiscard]] std::vector<std::string> chain_route_words(const std::string& destination, const std::string& source);

/// Routes the nets of a netlist file read from `in` through `runner`
/// (mazeroute.tcl:11-34). Lines end at `\n`, `\r\n` or `\r` (Tcl's `gets`
/// in its default translation).
MazeRouteSummary route_net_file(std::istream& in, CommandRunner& runner, const MazeRouteOptions& options = {});

/// The `mazeroute` command: opens `netfile` (or `<netfile>.net`) relative
/// to the session's directory; `Can't read netlist file <netfile>`
/// (TOOLS-MAZE-002) and the result `1` when neither opens; the result is
/// empty otherwise, as the procedure's.
cmd::CommandResult mazeroute(cmd::CommandContext& ctx, std::string_view netfile, cmd::Origin origin);

}  // namespace hefesto::tools
