// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Structured command help (capability hefesto-onboarding-and-help
// "Command help", "Command help in magic-compat mode"; openspec/changes/
// m13-operations design D15, Q-TAPEOUT-152). Area contract only in round
// 1: the HELP workstream implements it in rounds 2 and 3.
//
// Owner: HELP (skeleton by SCAFFOLD).

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace hefesto::ops::help {

struct Option {
  std::string name;
  std::string value;
  std::string default_value;
  std::string text;
};

struct CommandHelp {
  std::string name;
  std::vector<std::string> synopsis;
  std::vector<Option> options;
  std::vector<std::string> examples;
  std::vector<std::string> related;
  std::string since;
};

/// The entry of a registered command; nullptr when none.
[[nodiscard]] const CommandHelp* lookup(std::string_view name);
[[nodiscard]] std::string format_full(const CommandHelp& help);
[[nodiscard]] std::vector<const CommandHelp*> search(std::string_view query);

}  // namespace hefesto::ops::help
