// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Argument parsing of the `signoff` command (see
// hefesto/tapeout/signoff/cmd/command.hpp; Q-TAPEOUT-67, -191, -197).
//
// Owner: CMD.

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "hefesto/diag/codes.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "tapeout/signoff/cmd/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

using Field = std::optional<std::string> SignoffArguments::*;

struct OptionName {
  std::string_view name;
  Field field;
};

constexpr std::array<OptionName, 11> kOptions = {{
    {"-profile", &SignoffArguments::profile},
    {"-out", &SignoffArguments::out},
    {"-lef", &SignoffArguments::lef},
    {"-verilog", &SignoffArguments::verilog},
    {"-netlist", &SignoffArguments::netlist},
    {"-pdk", &SignoffArguments::pdk},
    {"-slot", &SignoffArguments::slot},
    {"-rule", &SignoffArguments::rule},
    {"-marker", &SignoffArguments::marker},
    {"-reason", &SignoffArguments::reason},
    {"-run", &SignoffArguments::run},
}};

// Positional words each subcommand takes: {min, max}.
std::pair<std::size_t, std::size_t> positional_range(std::string_view sub) noexcept {
  if (sub == "run" || sub == "report" || sub == "unwaive" || sub == "delete") {
    return {1, 1};
  }
  if (sub == "status") {
    return {0, 1};
  }
  if (sub == "waive") {
    return {1, 1};
  }
  if (sub == "attach") {
    return {2, 2};
  }
  return {0, 0};  // list, profiles, panel
}

diag::Diagnostic usage(std::string text) { return diag::make(cmd_codes::kUsage, "usage: " + std::move(text)); }

const OptionName* find_option(std::string_view word) noexcept {
  const auto it = std::find_if(kOptions.begin(), kOptions.end(),
                               [word](const OptionName& o) { return o.name == word; });
  return it == kOptions.end() ? nullptr : &*it;
}

diag::Status check_words(const std::vector<std::string>& args) {
  if (args.size() > kMaxArguments) {
    return diag::make(cmd_codes::kTooLong, "signoff takes at most " + std::to_string(kMaxArguments) + " words");
  }
  for (const auto& a : args) {
    if (a.size() > kMaxArgumentBytes || a.find('\0') != std::string::npos) {
      return diag::make(cmd_codes::kTooLong, "a signoff argument is longer than " + std::to_string(kMaxArgumentBytes) +
                                                 " bytes or holds a NUL byte");
    }
  }
  return diag::Done{};
}

// The options and positional words after the subcommand.
diag::Status read_words(const std::vector<std::string>& args, SignoffArguments& out) {
  for (std::size_t i = 1; i < args.size(); ++i) {
    const std::string& word = args[i];
    if (word.size() <= 1 || word.front() != '-') {
      out.positional.push_back(word);
      continue;
    }
    const OptionName* option = find_option(word);
    if (option == nullptr || i + 1 >= args.size()) {
      return usage("signoff " + out.subcommand + ": unknown option or missing value: " + word);
    }
    out.*(option->field) = args[++i];
  }
  return diag::Done{};
}

}  // namespace

diag::Outcome<SignoffArguments> parse_signoff_arguments(const std::vector<std::string>& args) {
  if (auto s = check_words(args); !s.ok()) {
    return s.error();
  }
  if (args.empty() || std::find(kSignoffSubcommands.begin(), kSignoffSubcommands.end(), args.front()) ==
                          kSignoffSubcommands.end()) {
    return diag::make(diag::codes::kCmdUsage,
                      "usage: signoff run|status|list|report|waive|unwaive|attach|delete|profiles|panel [args]");
  }
  SignoffArguments out;
  out.subcommand = args.front();
  if (auto s = read_words(args, out); !s.ok()) {
    return s.error();
  }
  const auto [min, max] = positional_range(out.subcommand);
  if (out.positional.size() < min || out.positional.size() > max) {
    return usage("signoff " + out.subcommand + ": expected " + std::to_string(min) +
                 (min == max ? "" : " to " + std::to_string(max)) + " argument(s)");
  }
  if (out.subcommand == "waive" && (!out.reason || out.reason->empty())) {
    return usage("signoff waive <item> [-rule <rule>] [-marker <n>] -reason <text>");
  }
  return out;
}

}  // namespace hefesto::tapeout::signoff
