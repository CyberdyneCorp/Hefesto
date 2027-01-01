// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-cli command-line options.

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/format.hpp"
#include "hefesto/tapeout/shuttle/cmd/commands.hpp"
#include "hefesto/tapeout/fill/cmd/commands.hpp"
#include "hefesto/digital/cmd/commands.hpp"
#include "signoff_mode.hpp"
#include "hefesto/digital/run/cli.hpp"
#include "hefesto/digital/export/cli.hpp"
#include "hefesto/digital/results/cli.hpp"
#include "hefesto/ops/cmd/project.hpp"
#include "plugin_mode.hpp"

namespace hefesto::cli {

/// One script to run, in command-line order.
struct ScriptSource {
  enum class Kind { inline_text, file, standard_input };
  Kind kind = Kind::inline_text;
  std::string value;  // command text or file path

  friend bool operator==(const ScriptSource&, const ScriptSource&) = default;
};

/// `--netlist <file.sch> [-o <out>] [--lvs] [--pdk <name>]` (schematic-command
/// "Headless use"): netlist one schematic and exit.
struct NetlistRequest {
  std::string schematic;
  std::optional<std::string> output;  // -o <out>; without it the netlist goes to stdout
  bool lvs = false;                   // --lvs: options lvs_netlist and lvs_ignore
  std::optional<std::string> pdk;     // --pdk <name>

  friend bool operator==(const NetlistRequest&, const NetlistRequest&) = default;
};

struct Options {
  std::optional<std::string> tech;  // -T <tech>
  std::vector<ScriptSource> sources;
  /// Layout files named on the command line (`.mag`, `.lef`, `.def`, `.cif`,
  /// `.gds`), loaded at startup in command-line order (app-startup
  /// "Command-line file arguments"); other words are scripts.
  std::vector<std::string> files;
  /// --magic: the remaining words are Magic's command line (option letters,
  /// file arguments, `.tcl` script), parsed by app::parse_startup_options;
  /// commands are then read from standard input.
  bool magic_mode = false;
  /// --netgen (M9 R9; lvs-command "netgen command namespace"): the explicit
  /// LVS console. Script files run as `netgen -batch source` runs them (no
  /// result echo, `exit <n>` ends the run with status n), the console prints
  /// netgen's banner first (lvs::console_banner) and the diagnostics as
  /// bare console text (--diagnostics=magic routing).
  bool netgen_mode = false;
  /// --interactive: after the scripts, read commands line by line from
  /// standard input at a prompt, with the background DRC checker running
  /// while it waits (m3-drc design D8). Implied in --magic mode without
  /// -c or scripts when standard input is a terminal.
  bool interactive = false;
  std::vector<std::string> magic_args;
  std::optional<std::filesystem::path> project;   // --project=<dir> (default: . when it has hefesto.project)
  std::optional<std::filesystem::path> pdk_root;  // --pdk-root=<dir>
  std::vector<std::pair<std::string, std::string>> settings;  // --setting <name>=<value> (session layer)
  /// --trust-pdk <selector>: PDK scripts allowed to run in this batch session
  /// (script::BatchConsentHost; a family, variant, variant@hash or
  /// family/variant@version). Everything else is declined (design D7).
  std::vector<std::string> trust_pdk;
  /// --script-time-limit <seconds>: the wall time one Tcl evaluation may run
  /// before it is stopped with SCRIPT-TCL-003 (security finding S-14; 0, the
  /// default, means no limit, as in Magic).
  std::uint32_t script_time_limit = 0;
  /// --strip-reflibs <dir>: run the reference-library stripper on the `.mag`
  /// files of <dir> and exit (scripting-auxiliary-tools; tools::strip_reflibs).
  std::optional<std::filesystem::path> strip_reflibs;
  /// --netlist <file.sch>: netlist the schematic and exit (status 0, 10 for a
  /// failed netlist run, 1 for other errors). -o, --lvs and --pdk need it.
  std::optional<NetlistRequest> netlist;
  /// --shuttle <profile> -o <folder> [--top <cell>] [--slot <name>] [--zip
  /// <file>] [--draft]: export a shuttle package and exit 0 (written and
  /// ready), 1 (written, not ready) or 2 (nothing written)
  /// (tapeout-shuttle-packages "Shuttle export command"). --project is the
  /// global option.
  std::optional<tapeout::shuttle::CliShuttleOptions> shuttle;
  /// --block-import <source> [--name <n>]: import a hardened block into the
  /// project (--project or the current folder) and exit 0, or 1 on failure
  /// (digital-flow-block-import "Block commands", Q-DIGITAL-11).
  std::optional<digital::CliBlockImportOptions> block_import;
  /// --signoff <file> [--profile <id|file>] [--pdk <variant>] [--out <dir>]:
  /// run the sign-off checklist headless and exit 0 (ready), 1 (not ready), 2 (usage or input
  /// error) or 3 (incomplete) (tapeout-signoff-checklist "Sign-off command
  /// and headless mode", Q-TAPEOUT-67).
  std::optional<SignoffModeOptions> signoff;
  /// --density <layout> [--rules <id>] [-o <dir>]: run the PDK's density
  /// rules, write the reports and exit 0 (every blocking rule passes), 10 (a
  /// rule fails) or 1 (any other error); --fill <layout> [-keep]
  /// [-gds_layers x99|x28] [-o <dir>]: generate fill, the same statuses
  /// (tapeout-fill-and-density "Fill and density commands").
  std::optional<tapeout::fill::CliDensityOptions> density;
  std::optional<tapeout::fill::CliFillOptions> fill;
  /// --flow-run <design dir> --allow-external-flow [-tag <tag>] [-flow <name>]
  /// [-from <step>] [-to <step>] [-skip <step>]... [-only <step>] [-j <n>]
  /// [-pdk <variant>] [-scl <library>] [-install <name>] [-rerun <tag>] [-resume <tag>]: run
  /// the user's LibreLane installation headless and exit 0 (succeeded), 10
  /// (failed or completed with errors) or 1 (digital-flow-run "Flow commands").
  std::optional<digital::run::CliFlowRunOptions> flow_run;
  /// --flow-results <run dir> [--json]: print a LibreLane run's summary and
  /// sign-off table and exit 0, or 1 when the folder is not a readable run
  /// directory (digital-flow-results; m10-digital-flow task 11.9).
  std::optional<digital::results::CliFlowResultsOptions> flow_results;
  /// --macro-export <cell> <dir>: export <cell> as a LibreLane macro package
  /// <dir>/<cell>/ and exit 0, or 1 when refused (digital-flow-mixed-signal
  /// "Export for top-level digital flows"; m10-digital-flow task 12.7).
  std::optional<digital::macro::CliMacroExportOptions> macro_export;
  /// Plugin flags (--no-plugins, --plugin, --plugin-path, --developer-mode,
  /// --safe-mode, --yes-permissions; m13-plugins task 6.6, plugin_mode.hpp).
  PluginCliOptions plugins;
  diag::Format diagnostics = diag::Format::text;
  std::optional<std::filesystem::path> log_dir;
  bool no_log = false;
  bool show_help = false;
  bool show_version = false;
  bool show_codes = false;
  std::string codes_area = "core";  // --diagnostic-codes[=<area>]
  /// Operations flags (m13-operations design D3; hefesto/ops/cmd/cli.hpp):
  /// each takes no scripts or layout files, the words after it are its
  /// arguments, and only one may be given; --template and --pdk need
  /// --new-project (--pdk otherwise belongs to --netlist).
  std::optional<ops::cmd::CliNewProjectOptions> new_project;  // --new-project <folder>
  std::optional<std::vector<std::string>> crash_reports;      // --crash-reports <subcommand> [args]
  std::optional<std::vector<std::string>> telemetry;          // --telemetry <subcommand> [args]
  bool check_system = false;                                  // --check-system
  std::optional<std::vector<std::string>> check_updates;      // --check-updates [<manifest file>]
};

struct ParsedArgs {
  Options options;
  std::optional<std::string> error;  // usage error text
};

/// Parses argv[1..]. Never exits or prints.
[[nodiscard]] ParsedArgs parse_args(std::span<const std::string_view> args);

/// True for a word that names a layout file rather than a script.
[[nodiscard]] bool is_layout_file(std::string_view word);

/// True when the first word is `mcp`: the rest is `hefesto-cli mcp`'s own
/// command line (agent-mcp-server "Headless stdio server", hook H3).
[[nodiscard]] bool is_mcp_command(std::span<const std::string_view> args) noexcept;

/// The --help text.
[[nodiscard]] std::string usage_text();

}  // namespace hefesto::cli
