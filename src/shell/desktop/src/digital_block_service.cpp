// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Text helpers shared by the digital-flow view models (digital_block_service.hpp).
// Owner: SHELL.

#include "hefesto/shell/digital_block_service.hpp"

#include <algorithm>
#include <string_view>

namespace hefesto::shell::digital {

std::string severity_mark(Severity severity) {
  switch (severity) {
    case Severity::error:
      return "■";
    case Severity::warning:
      return "▲";
    case Severity::info:
      break;
  }
  return "◆";
}

std::string finding_line(const Finding& finding) {
  std::string line = severity_mark(finding.severity);
  if (!finding.code.empty()) line += " " + finding.code;
  if (!finding.message.empty()) line += " " + finding.message;
  return line;
}

std::string tcl_word(const std::string& word) {
  constexpr std::string_view kSpecial = " \t\n;$[]\"\\{}";
  if (!word.empty() && word.find_first_of(kSpecial) == std::string::npos) return word;
  return "{" + word + "}";
}

}  // namespace hefesto::shell::digital
