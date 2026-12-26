// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The explicit LVS console mode (capability lvs-command "netgen command
// namespace"; design D-34): a headless session that runs a netgen script
// as netgen's own shell does (`hefesto-cli --netgen <script>`). Core only:
// the front end prints the banner, routes each line of the run to stdout or
// stderr with console_stream() and accepts `exit <n>` as the end of the
// script with that status.
//
// netgen-compat ON copies netgen 1.5.327's console (the golden captures of
// tests/golden/LVS: the `Netgen 1.5.327 compiled on <date>` banner and the
// two `Warning: netgen command ...` lines for the netgen commands that a
// Tcl builtin of the same name keeps qualified). OFF prints one banner line
// naming Hefesto's console and no warnings: the commands that stay
// qualified are documented, not announced (decision row R9-CMD-1).
//
// Added in M9 R9. Owner: LVSCMD.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/sink.hpp"

namespace hefesto::platform {
class FileSystem;
}

namespace hefesto::lvs {

struct Session;

/// The netgen release whose console the mode copies.
inline constexpr std::string_view kNetgenConsoleVersion = "1.5.327";

/// The netgen commands that a Tcl builtin of the same name keeps qualified
/// in the console (`::netgen::format`, `::netgen::global`).
[[nodiscard]] std::vector<std::string> qualified_only_commands();

/// The console's first lines, each without its line end. `build_date` is
/// the build's date text (`Fri Nov 27 19:10:16 UTC 2026`; the golden
/// comparison masks it).
[[nodiscard]] std::vector<std::string> console_banner(bool netgen_compat, std::string_view build_date,
                                                      std::string_view hefesto_version);

enum class ConsoleStream : std::uint8_t { out, err };

/// Where the console prints `diagnostic`: the run's own output (LVS-CMD-001
/// lines and every info or debug diagnostic) on stdout, warnings and errors
/// on stderr, as netgen's Printf and Fprintf(stderr). With netgen-compat ON
/// the reader's undefined-cell warnings (LVS-READ-016, `Call to undefined
/// subcircuit <c>` and `Creating placeholder cell definition.`) go to stdout
/// as netgen prints them (golden captures NG-PROP-02, NG-PDK-01, ...;
/// decision row R9-CMD-3); OFF they are warnings on stderr. M9 R10: the
/// same holds for the case-sensitivity notes of LVS-READ-018 (NG-NAME-02,
/// NG-READ-01; proposed row R10-LVS-2).
[[nodiscard]] ConsoleStream console_stream(const diag::Diagnostic& diagnostic, bool netgen_compat = false) noexcept;

/// R14-LVS-6 (netgen-compat ON): `text` as netgen's console channels write
/// it, in Latin-1 (NG-NAME-04: the UTF-8 name `ééx` prints as the bytes
/// E9 E9 78). Each well-formed UTF-8 sequence of a code point up to U+00FF
/// becomes that one byte, one above U+00FF becomes `?`; every other byte is
/// written as it is. ASCII text is unchanged.
[[nodiscard]] std::string latin1_channel_text(std::string_view text);

/// The text the console prints for `diagnostic`: the message alone, without
/// a code or a severity prefix.
[[nodiscard]] std::string console_line(const diag::Diagnostic& diagnostic);

// ---- M9 R11: the netgen commands at the console's top level (D-34) --------

/// What a top-level netgen command of the console works on: the session's
/// netlist database (Session::loaded, Session::next_file and the console's
/// setup state), the file service, the project's netgen-compat setting,
/// and the sink that prints the command's lines (LVS-CMD-001 on stdout,
/// netgen's stderr lines as warnings).
struct ConsoleEnvironment {
  Session& session;
  platform::FileSystem& files;
  bool netgen_compat = true;
  diag::DiagnosticSink& sink;
};

/// The netgen commands the console imports at its top level besides `lvs`
/// (lvs-command "netgen command namespace": `readnet`, `readlib`, `cells`,
/// `ports`, `property`, `permute`, `equate`, `ignore`, `model`, `global`,
/// `convert`, `flatten`, `format`, `log` and the diagnostic commands). The
/// front end defines each as `::netgen::<name>` and, except the names of
/// qualified_only_commands(), unqualified.
[[nodiscard]] std::vector<std::string> console_command_names();

/// Runs the top-level netgen command `name` with `args` in `environment`
/// and prints its lines; the result is the command's Tcl result.
[[nodiscard]] cmd::CommandResult run_console_command(ConsoleEnvironment& environment, std::string_view name,
                                                     const std::vector<std::string>& args);

}  // namespace hefesto::lvs
