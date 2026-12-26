// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `--netgen` console's interactive comparison commands (M9 R13,
// decision row R13-LVS-2): `compare`, `iterate`, `run`, `verify`,
// `restart` and `equate nodes|elements` on a compared pair. The pair and its
// comparison live in Session::console_comparison (lvs/hier
// ConsoleComparison).
//
// Owner: LVSCMD.

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "console_internal.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/lvs_command.hpp"
#include "hefesto/lvs/hier/console_compare.hpp"
#include "hefesto/lvs/session.hpp"
#include "hefesto/lvs/setup/setup.hpp"

namespace hefesto::lvs::console_detail {

namespace {

constexpr std::array<std::string_view, 5> kComparisonCommands{"compare", "iterate", "run", "verify", "restart"};

cmd::CommandResult error(std::string text) {
  return cmd::CommandResult::failure(diag::make(cmd_codes::kOutput, std::move(text)));
}

/// Prints `out` (stdout text line by line, then the stderr lines) and
/// returns its result.
cmd::CommandResult finish(ConsoleEnvironment& environment, ConsoleOutput out) {
  for (const auto& text : out.output) {
    std::size_t start = 0;
    while (start < text.text.size()) {
      const auto end = text.text.find('\n', start);
      print(environment, text.text.substr(start, end == std::string::npos ? std::string::npos : end - start));
      if (end == std::string::npos) {
        break;
      }
      start = end + 1;
    }
  }
  for (auto& line : out.errors) {
    auto d = diag::make(cmd_codes::kOutput, std::move(line));
    d.severity = diag::Severity::warning;
    environment.sink.emit(d);
  }
  return cmd::CommandResult::success(std::move(out.result));
}

RunOptions console_run_options(const ConsoleEnvironment& environment) {
  RunOptions options;
  options.netgen_compat = environment.netgen_compat;
  if (environment.session.console_setup) {
    apply_setup(*environment.session.console_setup, options);
  }
  return options;
}

cmd::CommandResult compare_command(ConsoleEnvironment& environment, const std::vector<std::string>& args) {
  Session& session = environment.session;
  session.console_comparison.reset();
  if (args.size() != 2) {
    return error("Usage: compare <valid_cellname1> <valid_cellname2>");
  }
  if (!session.console_setup) {
    session.console_setup = std::make_shared<SetupState>();
  }
  SetupContext context;
  context.files = &environment.files;
  context.netgen_compat = environment.netgen_compat;
  context.session_files = &session.loaded;
  context.session_next_file = &session.next_file;
  context.console_command = true;
  const auto first = resolve_console_cell(context, *session.console_setup, args[0]);
  const auto second = resolve_console_cell(context, *session.console_setup, args[1]);
  if (!first || !second) {
    return error((!first ? first.error() : second.error()).text);
  }
  if (first.value().circuit == second.value().circuit) {
    return error("Objects in the same netlist cannot be compared.");
  }
  ConsoleOutput out;
  session.console_comparison =
      ConsoleComparison::start(first.value().circuit->db, first.value().cell, second.value().circuit->db,
                               second.value().cell, console_run_options(environment), out);
  return finish(environment, std::move(out));
}

cmd::CommandResult verify_command(ConsoleComparison& comparison, ConsoleEnvironment& environment,
                                  const std::vector<std::string>& args) {
  auto option = VerifyOption::none;
  if (!args.empty()) {
    const auto parsed = parse_verify_option(args.back());
    if (!parsed) {
      return error("Usage: verify [-list] [nodes|elements|properties|only|all|equivalent|unique]");
    }
    option = *parsed;
  }
  return finish(environment, comparison.verify(option));
}

/// A comparison command with no compared pair (lvs-comparison-algorithm
/// "verify command" "No partition exists", "Forced equivalences", "Reset
/// and stepping commands").
cmd::CommandResult no_comparison(ConsoleEnvironment& environment, std::string_view name,
                                 const std::vector<std::string>& args) {
  ConsoleOutput out;
  if (name == "equate") {
    return error("Circuits not being compared, must specify netlists.");
  }
  const auto option = name == "verify" && !args.empty() ? parse_verify_option(args.back()) : std::nullopt;
  if (option == VerifyOption::equivalent || option == VerifyOption::unique) {
    out.result = "-1";
  } else if (name == "verify") {
    out.output.push_back(OutputText{"Verify:  no current cell to verify.\n", false});
  } else {
    out.output.push_back(OutputText{"Need to initialize data structures first!\n", false});
  }
  return finish(environment, std::move(out));
}

}  // namespace

bool is_comparison_command(std::string_view name, const std::vector<std::string>& args) {
  if (std::find(kComparisonCommands.begin(), kComparisonCommands.end(), name) != kComparisonCommands.end()) {
    return true;
  }
  return name == "equate" && !args.empty() && (args[0] == "nodes" || args[0] == "elements");
}

cmd::CommandResult comparison_command(ConsoleEnvironment& environment, std::string_view name,
                                      const std::vector<std::string>& args) {
  if (name == "compare") {
    return compare_command(environment, args);
  }
  const auto comparison = environment.session.console_comparison;
  if (comparison == nullptr) {
    return no_comparison(environment, name, args);
  }
  if (name == "iterate") {
    return finish(environment, comparison->iterate());
  }
  if (name == "run") {
    return finish(environment, comparison->run(args.empty() ? "resolve" : args.front()));
  }
  if (name == "verify") {
    return verify_command(*comparison, environment, args);
  }
  if (name == "restart") {
    return finish(environment, comparison->restart());
  }
  if (args.size() != 3) {
    return error("Usage: equate " + args[0] + " <name1> <name2>");
  }
  return finish(environment, comparison->equate(args[0] == "nodes", args[1], args[2]));
}

std::vector<std::string> comparison_command_names() {
  return {kComparisonCommands.begin(), kComparisonCommands.end()};
}

}  // namespace hefesto::lvs::console_detail
