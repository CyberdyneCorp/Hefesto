// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The explicit LVS console mode (see console.hpp).
//
// Owner: LVSCMD (M9 R9).

#include "hefesto/lvs/cmd/console.hpp"

#include "hefesto/lvs/read/codes.hpp"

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
  if (netgen_compat && (diagnostic.code == read_codes::kUndefinedCell || diagnostic.code == read_codes::kCaseSensitive)) {
    return ConsoleStream::out;
  }
  const bool printed = diagnostic.severity == diag::Severity::info || diagnostic.severity == diag::Severity::debug;
  return printed ? ConsoleStream::out : ConsoleStream::err;
}

std::string console_line(const diag::Diagnostic& diagnostic) {
  return diagnostic.text;
}

}  // namespace hefesto::lvs
