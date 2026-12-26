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

constexpr std::array<std::string_view, 10> kComparisonCommands{"compare",    "iterate",  "run",   "verify",
                                                                "restart",    "exhaustive", "symmetries",
                                                                "matching",   "print",    "reinitialize"};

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

/// `reinitialize` (lvs-command "netgen command namespace"; M9 R14,
/// R14-LVS-1): clears the console's netlist database (its netlists, file
/// numbering, setup state and last pair); the kept comparison stays, as
/// NG-ALG-09's `iterate` after it shows, so its databases are retired, not
/// freed.
cmd::CommandResult reinitialize(ConsoleEnvironment& environment) {
  Session& session = environment.session;
  session.retired.push_back(std::move(session.loaded));
  session.loaded.clear();
  session.next_file = 0;
  session.console_setup.reset();
  session.console_circuits.clear();
  return cmd::CommandResult::success();
}

/// `matching [node|element] <name>` (R14-LVS-1): the partner's name as the
/// result; `No such node.` or `No such element.` when there is none
/// (NG-ALG-09).
cmd::CommandResult matching_command(const ConsoleComparison* comparison, const std::vector<std::string>& args) {
  if (args.empty() || args.size() > 2 || (args.size() == 2 && args[0] != "node" && args[0] != "element")) {
    return error("Usage: matching [node|element] <name>");
  }
  const bool element = args.size() == 2 && args[0] == "element";
  if (comparison != nullptr) {
    for (const bool nodes : {true, false}) {
      if (nodes == element) {
        continue;
      }
      if (auto found = comparison->matching(nodes, args.back())) {
        return cmd::CommandResult::success(std::move(*found));
      }
      if (args.size() == 2) {
        break;
      }
    }
  }
  return error(element ? "No such element." : "No such node.");
}

/// `print [-list] [nodes|elements|queue]` (R14-LVS-1, NG-ALG-09): without
/// a compared pair, and for `queue`, nothing; another word is a bad option.
cmd::CommandResult print_command(const ConsoleComparison* comparison, ConsoleEnvironment& environment,
                                 const std::vector<std::string>& args) {
  const bool list = !args.empty() && args[0] == "-list";
  const std::size_t at = list ? 1 : 0;
  const std::string word = at < args.size() ? args[at] : std::string{};
  if (!word.empty() && word != "nodes" && word != "elements" && word != "queue") {
    return cmd::CommandResult::success("bad option \"" + word + "\": must be nodes, elements, or queue");
  }
  ConsoleOutput out;
  if (comparison == nullptr || word == "queue") {
    return finish(environment, std::move(out));
  }
  for (const bool nets : {false, true}) {
    if (word.empty() || (word == "nodes") == nets) {
      auto part = comparison->print_classes(nets, list);
      out.output.insert(out.output.end(), part.output.begin(), part.output.end());
      out.result += (out.result.empty() || part.result.empty() ? "" : " ") + part.result;
    }
  }
  return finish(environment, std::move(out));
}

/// `exhaustive [on|off]` and `symmetries` (R14-LVS-1).
cmd::CommandResult inspect_command(ConsoleComparison* comparison, ConsoleEnvironment& environment,
                                   std::string_view name, const std::vector<std::string>& args) {
  if (name == "symmetries") {
    return finish(environment, comparison != nullptr ? comparison->symmetries() : ConsoleOutput{});
  }
  if (!args.empty() && args[0] != "on" && args[0] != "off") {
    return error("Usage: exhaustive [on|off]");
  }
  const std::optional<bool> on = args.empty() ? std::nullopt : std::optional{args[0] == "on"};
  if (comparison != nullptr) {
    return finish(environment, comparison->exhaustive(on));
  }
  ConsoleOutput out;
  out.output.push_back(OutputText{std::string{"Exhaustive subdivision "} + (on.value_or(false) ? "ENABLED" : "DISABLED") +
                                      ".\n",
                                  false});
  return finish(environment, std::move(out));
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
  if (name == "reinitialize") {
    return reinitialize(environment);
  }
  const auto comparison = environment.session.console_comparison;
  if (name == "matching") {
    return matching_command(comparison.get(), args);
  }
  if (name == "print") {
    return print_command(comparison.get(), environment, args);
  }
  if (name == "exhaustive" || name == "symmetries") {
    return inspect_command(comparison.get(), environment, name, args);
  }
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
