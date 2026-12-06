// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-operations tasks.md 2.4): `project`
// is registered with its final name and answers OPS-NOTIMPL-001.
//
// Owner: PROJECT (stub by SCAFFOLD).

#include <utility>

#include "hefesto/cmd/command.hpp"
#include "hefesto/ops/cmd/project.hpp"
#include "hefesto/ops/not_implemented.hpp"

namespace hefesto::ops::cmd {

bool register_project_command(hefesto::cmd::CommandRegistry& registry) {
  hefesto::cmd::CommandSpec spec{
      "project",
      "project new -template <id> -pdk <name>[@<version>] [-units <units>] [-magic-compat on|off] <folder>",
      "Creates a new project from a template, atomically (capability hefesto-onboarding-and-help).",
      [](hefesto::cmd::CommandContext& /*context*/, const hefesto::cmd::Invocation& /*invocation*/) {
        return hefesto::cmd::CommandResult::failure(not_implemented("project"));
      }};
  return !registry.add(std::move(spec), hefesto::cmd::kScriptClient).has_value();
}

}  // namespace hefesto::ops::cmd
