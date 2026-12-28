// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The reliability commands (capabilities reliability-ir-drop "The irdrop
// command", reliability-em-check "The emcheck command", reliability-em-rules
// "Rule file authoring and inspection"; openspec/changes/m10-reliability
// design D3). They are registered in the `*script` table (exact names only):
// Magic has no such commands, so no Lookup() abbreviation of an existing
// command changes in either magic-compat mode (task 2.2).
//
// Owner: IR (`irdrop`), EM (`emcheck`), RULES (`emrules`).

#pragma once

#include <optional>
#include <string>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/rules/rules.hpp"

namespace hefesto::cmd {
class CommandRegistry;
}

namespace hefesto::reliability {

/// Registers `irdrop`, `emcheck` and `emrules`.
[[nodiscard]] bool register_reliability_commands(cmd::CommandRegistry& registry);

/// The effective rule file of a design for `emrules` (and later the runs):
/// the project override `reliability/em-rules.json` relative to
/// `project_folder` when it exists, then the bundled file of `pdk` (the
/// PDK-store entry's file). Adapters join when the plugin host offers them.
struct EffectiveRules {
  RuleSet set;
  std::string text;  // the effective file's bytes (empty when none applies)
};
[[nodiscard]] diag::Outcome<EffectiveRules> effective_rules(platform::FileSystem& files,
                                                            const platform::Path& project_folder, std::string_view pdk,
                                                            const tech::Technology& technology,
                                                            diag::DiagnosticSink& sink, const Limits& limits = {});

}  // namespace hefesto::reliability
