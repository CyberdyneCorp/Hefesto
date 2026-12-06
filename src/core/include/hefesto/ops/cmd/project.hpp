// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `project` command and `hefesto-cli --new-project` (capability
// hefesto-onboarding-and-help "New-project command and atomic creation";
// openspec/changes/m13-operations design D12):
//   project new -template <id> -pdk <name>[@<version>] [-units <units>]
//               [-magic-compat on|off] <folder>
//   hefesto-cli --new-project <folder> --template <id> --pdk <name>[@<version>]
// cmd::register_all_commands calls register_project_command; src/cli/app.cpp
// calls run_new_project_cli. The scaffold answers OPS-NOTIMPL-001 (exit 2).
//
// Owner: PROJECT (stubs by SCAFFOLD).

#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/ops/cmd/cli.hpp"

namespace hefesto::ops::cmd {

/// Adds `project` to `registry`; false on a duplicate (CMD-REGISTRY-001).
[[nodiscard]] bool register_project_command(hefesto::cmd::CommandRegistry& registry);

/// The options of `hefesto-cli --new-project`.
struct CliNewProjectOptions {
  std::string folder;                          // --new-project <folder>
  std::optional<std::string> template_id;      // --template <id>
  std::optional<std::string> pdk;              // --pdk <name>[@<version>]
  std::optional<std::filesystem::path> pdk_root;  // --pdk-root (global option)

  friend bool operator==(const CliNewProjectOptions&, const CliNewProjectOptions&) = default;
};

/// Runs `hefesto-cli --new-project` and returns the exit status.
[[nodiscard]] int run_new_project_cli(const CliNewProjectOptions& options, const CliIo& io);

}  // namespace hefesto::ops::cmd
