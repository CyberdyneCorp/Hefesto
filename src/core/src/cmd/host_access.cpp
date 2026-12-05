// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "hefesto/cmd/host_access.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::cmd {

namespace {

// The script area's denials (docs/diagnostics/codes/script.md).
constexpr std::string_view kProcessDenied = "SCRIPT-SANDBOX-001";
constexpr std::string_view kTrustDenied = "SCRIPT-SANDBOX-008";

// True when `word` is a non-empty case-insensitive prefix of `name` (a
// keyword the command would accept for it).
bool abbreviates(std::string_view word, std::string_view name) noexcept {
  if (word.empty() || word.size() > name.size()) {
    return false;
  }
  for (std::size_t i = 0; i < word.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(word[i])) != std::tolower(static_cast<unsigned char>(name[i]))) {
      return false;
    }
  }
  return true;
}

// The first word that is not an option.
std::string_view first_word(const std::vector<std::string>& args) noexcept {
  for (const std::string& arg : args) {
    if (!arg.starts_with('-')) {
      return arg;
    }
  }
  return {};
}

bool refused_tech(const std::vector<std::string>& args) {
  constexpr std::array<std::string_view, 4> kChanging = {"load", "revert", "locked", "unlocked"};
  const std::string_view word = first_word(args);
  return std::any_of(kChanging.begin(), kChanging.end(), [&](std::string_view name) { return abbreviates(word, name); });
}

bool refused_pdk(const std::vector<std::string>& args) {
  constexpr std::array<std::string_view, 3> kQueries = {"root", "list", "info"};
  const std::string_view word = first_word(args);
  return std::find(kQueries.begin(), kQueries.end(), word) == kQueries.end();
}

}  // namespace

bool may_reach_host(Origin origin) noexcept {
  return origin != Origin::script && origin != Origin::key && origin != Origin::plugin && origin != Origin::agent;
}

std::optional<CommandResult> refuse_host_access(const Invocation& invocation, std::string_view what,
                                                HostAccess access) {
  if (may_reach_host(invocation.origin)) {
    return std::nullopt;
  }
  const std::string_view code = access == HostAccess::trust ? kTrustDenied : kProcessDenied;
  return CommandResult::raised(diag::make(code, std::string{what} + " is not permitted in the script sandbox"));
}

CommandResult refuse_process_execution(std::string_view what) {
  return CommandResult::raised(diag::make(
      kProcessDenied, std::string{what} + ": process execution is not permitted (Hefesto runs no external programs)"));
}

bool refused_for_agent(std::string_view name, const std::vector<std::string>& args) {
  constexpr std::array<std::string_view, 5> kRefused = {"shell", "source", "crash", "quit", "exit"};
  const std::string_view bare = strip_namespace(name);
  if (std::find(kRefused.begin(), kRefused.end(), bare) != kRefused.end()) {
    return true;
  }
  if (bare == "tech") {
    return refused_tech(args);
  }
  if (bare == "setting") {
    return first_word(args) == "set";  // project settings are the user's (Q-AGENT-39)
  }
  return bare == "pdk" && refused_pdk(args);
}

std::optional<CommandResult> refuse_for_agent(const Invocation& invocation) {
  if (invocation.origin != Origin::agent || !refused_for_agent(invocation.name, invocation.args)) {
    return std::nullopt;
  }
  return CommandResult::failure(diag::make(
      kAgentCommandRefused, "The command '" + format_command_line(invocation) + "' is refused for agents."));
}

}  // namespace hefesto::cmd
