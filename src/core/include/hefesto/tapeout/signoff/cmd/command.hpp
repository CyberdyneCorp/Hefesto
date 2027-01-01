// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `signoff` command (capability tapeout-signoff-checklist "Sign-off
// command and headless mode"; openspec/changes/m13-tapeout-signoff/design.md
// D3 CMD, Q-TAPEOUT-67, -191, -197):
//   signoff run [-profile <id|file>] [-out <dir>] [-lef <f>] [-verilog <f>]
//               [-netlist <f>] [-pdk <variant>] [-slot <name>] <file>
//   signoff status [<run-id>] [-out <dir>]
//   signoff list [-out <dir>]
//   signoff report <run-id> [-out <dir>]
//   signoff waive <item> [-rule <r>] [-marker <n>] -reason <text> [-run <id>] [-out <dir>]
//   signoff unwaive <waiver-id> [-out <dir>]
//   signoff attach <item> <report.lyrdb> [-run <id>] [-out <dir>]
//   signoff delete <run-id> [-out <dir>]
//   signoff profiles
// Results are Tcl lists: `run` gives {<run-id> ready|not-ready|incomplete
// {<blocking ids>}}, `status` {ready|not-ready {<blocking ids>}}.
// `-out` defaults to `signoff` (the project's folder). The run folder also
// keeps the profile text it ran with (`profile.json`), so that `status`,
// `waive` and `attach` evaluate a run under its own profile.
//
// Arguments are parsed by parse_signoff_arguments (the fuzzed part):
// usage errors are CMD-USAGE-001 / TAPEOUT-SIGNOFF-601; every value is at
// most 4 096 bytes and at most 64 words are read (TAPEOUT-SIGNOFF-602).
//
// Owner: CMD.

#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tapeout/fill/cell/written.hpp"
#include "hefesto/tapeout/signoff/klayout/evaluator.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"

namespace hefesto::cmd {
class CommandRegistry;
}  // namespace hefesto::cmd

namespace hefesto::tapeout::signoff {

/// The subcommands of Q-TAPEOUT-67, in the spec's order.
inline constexpr std::array<std::string_view, 10> kSignoffSubcommands = {
    "run", "status", "list", "report", "waive", "unwaive", "attach", "delete", "profiles", "panel"};

/// Registers `signoff`; false when the name is already taken.
[[nodiscard]] bool register_signoff_command(cmd::CommandRegistry& registry);

/// The parsed words of one `signoff` call.
struct SignoffArguments {
  std::string subcommand;
  std::vector<std::string> positional;
  std::optional<std::string> profile;
  std::optional<std::string> out;
  std::optional<std::string> lef;
  std::optional<std::string> verilog;
  std::optional<std::string> netlist;
  std::optional<std::string> pdk;
  std::optional<std::string> slot;
  std::optional<std::string> rule;
  std::optional<std::string> marker;
  std::optional<std::string> reason;
  std::optional<std::string> run;
};

/// The longest value and the most words parse_signoff_arguments reads.
inline constexpr std::size_t kMaxArgumentBytes = 4096;
inline constexpr std::size_t kMaxArguments = 64;

[[nodiscard]] diag::Outcome<SignoffArguments> parse_signoff_arguments(const std::vector<std::string>& args);

/// What a host installs for the command (the CLI and the desktop at
/// start-up): the tool runner of KLayout decks, the KLayout settings, and
/// the caller's export facts (Q-TAPEOUT-59).
struct SignoffHost {
  ExternalToolRunner* tool_runner = nullptr;
  KlayoutSettings klayout;
  std::function<std::optional<ExportRecord>()> export_record;
  std::function<std::optional<std::vector<std::string>>()> dropped_types;
  /// `signoff panel` (Q-TAPEOUT-324): opens the desktop Sign-off panel;
  /// empty in hosts without one (hefesto-cli), where the subcommand fails.
  std::function<void()> open_panel;
};

/// The host of this process (not owned; nullptr restores the default:
/// no runner, default KLayout settings).
void set_signoff_host(const SignoffHost* host) noexcept;
[[nodiscard]] const SignoffHost& signoff_host() noexcept;

/// A resolved profile: the profile and the JSON text it was read from.
struct ResolvedProfile {
  ChecklistProfile profile;
  std::string json;
};

/// `-profile`: a generic profile id, else a JSON file; TAPEOUT-SIGNOFF-001
/// when neither. Without `-profile`: the generic profile of `family`.
[[nodiscard]] diag::Outcome<ResolvedProfile> resolve_profile(platform::FileSystem& files,
                                                             const std::optional<std::string>& profile,
                                                             std::string_view family);

/// The default evaluator table (every item kind) and the built-in providers.
void add_default_evaluators(RunContext& context, const KlayoutSettings& klayout = {});

/// One headless run, as `signoff run` and `hefesto-cli --signoff` do it.
struct RunOutcome {
  RunResult run;
  Readiness readiness;
  /// TAPEOUT-SIGNOFF-605: profile.json or the reports rewritten for the
  /// waivers could not be written (the run itself is complete).
  std::vector<diag::Diagnostic> warnings;
};

/// What a host that runs sign-off off its UI thread (the desktop panel,
/// round 3) observes and controls: per-item progress, and the run's cancel
/// flag, handed over when the run starts and taken back (nullptr) before
/// run_with_arguments returns, so a cancel never reaches a finished run.
struct RunControls {
  ProgressCallback progress;
  std::function<void(std::atomic<bool>* cancel)> cancel_flag;
  /// Added by m10-reliability (task 11.1): registers the providers that
  /// read the caller's session, after the built-in ones; may be empty.
  std::function<void(ProviderRegistry& providers)> providers = {};
  /// The session's `gds write` outputs with fill (EditorState::
  /// written_layouts, Q-TAPEOUT-344); nullptr: none known.
  std::shared_ptr<const fill::WrittenLayouts> written = nullptr;
};

/// Fails (no run folder) on an unknown profile or an unreadable input.
[[nodiscard]] diag::Outcome<RunOutcome> run_with_arguments(const SignoffArguments& args,
                                                           platform::PlatformServices services, bool magic_compat,
                                                           const RunControls& controls = {});

}  // namespace hefesto::tapeout::signoff
