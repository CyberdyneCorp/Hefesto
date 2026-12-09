// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `project` command and `hefesto-cli --new-project` (capability
// hefesto-onboarding-and-help "New-project command and atomic creation",
// "Template format and limits"; openspec/changes/m13-operations design D12,
// Q-TAPEOUT-147, -148):
//   project new -template <id> -pdk <name>[@<version>] [-units <units>]
//               [-magic-compat on|off] [-agent <provider>] <folder>
//   project templates [<pdk>]
//   hefesto-cli --new-project <folder> --template <id> --pdk <name>[@<version>] [--pdk-root <dir>]
// The PDK root is the session's `pdk-root` setting (the CLI's --pdk-root),
// else PDK_ROOT, else ~/.ciel. User templates are read from
// `<user state folder>/templates/` (platform::default_storage_dir).
// cmd::register_all_commands calls register_project_command; src/cli/app.cpp
// calls run_new_project_cli (exit 0 created, 2 nothing written).
//
// Owner: PROJECT.

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/ops/cmd/cli.hpp"
#include "hefesto/pdk/manager.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::cmd {

/// Host mechanisms of the `project` command; tests replace them.
struct ProjectHosts {
  /// The PDK manager's install host (environment, home); empty = the local one.
  std::function<std::unique_ptr<pdk::InstallHost>()> install_host;
  /// The user template folder; empty = `default_storage_dir()/templates`.
  std::function<std::optional<platform::Path>()> user_templates;
};

/// The user template folder `hosts` names.
[[nodiscard]] std::optional<platform::Path> user_templates_folder(const ProjectHosts& hosts);

/// Adds `project` to `registry`; false on a duplicate (CMD-REGISTRY-001).
[[nodiscard]] bool register_project_command(hefesto::cmd::CommandRegistry& registry, ProjectHosts hosts = {});

/// The options of `hefesto-cli --new-project`.
struct CliNewProjectOptions {
  std::string folder;                          // --new-project <folder>
  std::optional<std::string> template_id;      // --template <id>
  std::optional<std::string> pdk;              // --pdk <name>[@<version>]
  std::optional<std::filesystem::path> pdk_root;  // --pdk-root (global option)

  friend bool operator==(const CliNewProjectOptions&, const CliNewProjectOptions&) = default;
};

/// Runs `hefesto-cli --new-project` and returns the exit status: 0 when the
/// project was created (the folder is printed), 2 when nothing was written.
[[nodiscard]] int run_new_project_cli(const CliNewProjectOptions& options, const CliIo& io,
                                      const ProjectHosts& hosts = {});

}  // namespace hefesto::ops::cmd
