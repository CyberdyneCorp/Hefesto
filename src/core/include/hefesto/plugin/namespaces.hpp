// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Two plugin modules are named like core namespaces: plugin/diag (namespace
// hefesto::plugin::diag) and plugin/cmd (hefesto::plugin::cmd). Inside
// namespace hefesto::plugin, an unqualified `diag::` or `cmd::` finds the
// plugin module first, so this header re-declares the core names the plugin
// code uses there: `diag::Diagnostic` and `cmd::Invocation` keep working
// in every plugin module. Any other core name is written in full
// (`hefesto::diag::...`, `hefesto::cmd::...`). Every header that opens
// hefesto::plugin::diag or hefesto::plugin::cmd includes this one first.
//
// Owner: SCAFFOLD (openspec/changes/m13-plugins design D3).

#pragma once

#include "hefesto/cmd/command.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"

namespace hefesto::cmd {
class CommandContext;
class CommandRegistry;
}  // namespace hefesto::cmd

namespace hefesto::plugin::diag {
using hefesto::diag::Diagnostic;
using hefesto::diag::Done;
using hefesto::diag::LayoutLocation;
using hefesto::diag::Location;
using hefesto::diag::make;
using hefesto::diag::make_native;
using hefesto::diag::Outcome;
using hefesto::diag::Severity;
using hefesto::diag::SourceLocation;
using hefesto::diag::Status;
}  // namespace hefesto::plugin::diag

namespace hefesto::plugin::cmd {
using hefesto::cmd::CommandContext;
using hefesto::cmd::CommandRegistry;
using hefesto::cmd::CommandResult;
using hefesto::cmd::Invocation;
using hefesto::cmd::Origin;
}  // namespace hefesto::plugin::cmd
