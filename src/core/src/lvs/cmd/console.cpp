// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The explicit LVS console mode (see console.hpp).
//
// Owner: LVSCMD (M9 R9).

#include "hefesto/lvs/cmd/console.hpp"

#include <algorithm>
#include <memory>

#include "console_internal.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "hefesto/lvs/session.hpp"
#include "hefesto/lvs/setup/setup.hpp"

namespace hefesto::lvs {

std::vector<std::string> qualified_only_commands() {
  return {"format", "global"};
}

std::vector<std::string> console_banner(bool netgen_compat, std::string_view build_date,
                                        std::string_view hefesto_version) {
  if (!netgen_compat) {
    return {"Hefesto " + std::string{hefesto_version} + " LVS console (netgen " +
            std::string{kNetgenConsoleVersion} + " commands)"};
  }
  std::vector<std::string> lines{"Netgen " + std::string{kNetgenConsoleVersion} + " compiled on " +
                                 std::string{build_date}};
  for (const auto& name : qualified_only_commands()) {
    lines.push_back("Warning: netgen command '" + name + "' use fully-qualified name '::netgen::" + name + "'");
  }
  return lines;
}

ConsoleStream console_stream(const diag::Diagnostic& diagnostic, bool netgen_compat) noexcept {
  // netgen prints these reader warnings with its Printf: the undefined-cell
  // lines (R9-CMD-3) and the case-sensitivity notes (NG-NAME-02, NG-READ-01;
  // proposed row R10-LVS-2).
  // M9 R11: also the duplicate-cell lines (NG-READ-05; proposed row
  // R11-LVS-1).
  if (netgen_compat && (diagnostic.code == read_codes::kUndefinedCell || diagnostic.code == read_codes::kCaseSensitive ||
                        diagnostic.code == read_codes::kDuplicateCell)) {
    return ConsoleStream::out;
  }
  const bool printed = diagnostic.severity == diag::Severity::info || diagnostic.severity == diag::Severity::debug;
  return printed ? ConsoleStream::out : ConsoleStream::err;
}

std::string console_line(const diag::Diagnostic& diagnostic) {
  return diagnostic.text;
}

std::vector<std::string> console_command_names() {
  std::vector<std::string> names;
  for (const auto name : setup_console_command_names()) {
    names.emplace_back(name);
  }
  for (auto& name : console_detail::comparison_command_names()) {
    names.push_back(std::move(name));
  }
  return names;
}

cmd::CommandResult run_console_command(ConsoleEnvironment& environment, std::string_view name,
                                       const std::vector<std::string>& args) {
  if (name == "log") {
    return console_detail::log_command(environment, args);
  }
  if (console_detail::is_comparison_command(name, args)) {
    return console_detail::comparison_command(environment, name, args);
  }
  Session& session = environment.session;
  // M9 R13: any other command may change the databases the comparison of
  // the last `compare` refers to.
  session.console_comparison.reset();
  if (!session.console_setup) {
    session.console_setup = std::make_shared<SetupState>();
  }
  SetupContext context;
  context.files = &environment.files;
  context.netgen_compat = environment.netgen_compat;
  context.session_files = &session.loaded;
  context.session_next_file = &session.next_file;
  context.console_command = true;
  context.reader_sink = &environment.sink;
  if (session.console_circuits.size() == 2) {
    const auto first = session.loaded.find(session.console_circuits[0]);
    const auto second = session.loaded.find(session.console_circuits[1]);
    if (first != session.loaded.end() && second != session.loaded.end()) {
      context.first = &first->second;
      context.second = &second->second;
    }
  }
  context.cancel.flag = session.cancel.get();
  SetupState& state = *session.console_setup;
  auto result = run_setup_console_command(context, state, name, args);
  for (const auto& message : state.log) {
    auto line = diag::make(cmd_codes::kOutput, message.text);
    if (message.stream == SetupMessage::Stream::err) {
      line.severity = diag::Severity::warning;
    }
    environment.sink.emit(line);
  }
  state.log.clear();
  return result;
}

}  // namespace hefesto::lvs
