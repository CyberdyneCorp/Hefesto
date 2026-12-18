// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The command handler of a plugin command and `run_command` from plugins
// (capability plugin-api, requirements "Plugin commands in the command
// API", "Plugin command arguments and results", "Command thread identity",
// "Threading rules", "Plugin input limits"; Q-PLUGIN-11, -12, -13, -16).
//
// make_command_handler(): parse the arguments (PLUGIN-CMD-002 before any
// plugin code), open one undo group, call the plugin, roll the group back
// on an error status or an oversized result, convert the result, and log
// the canonical line (CommandResult::logged_as).
//
// The undo group is the run of steps between a StepMark taken before the
// plugin call and the end of the call: every command the plugin runs
// through `run_command` is a nested dispatcher command, which closes its
// own step (editor::post_command), so the group is merged into one step on
// success (UndoLog::merge_since) and, on failure, merged, undone and
// dropped without a redo entry - the rollback of
// mcp/tools/undo_step.cpp. No change to undo/ is needed.
//
// Owner: CMD (openspec/changes/m13-plugins design D3, D9, D10).

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin/bridge/schema.hpp"
#include "hefesto/plugin/bridge/session.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::undo {
struct StepMark;
}

namespace hefesto::plugin::bridge {

/// What one call of the plugin's handler gave back.
struct PluginReply {
  bool ok = false;           // the status was HF_OK
  std::int32_t status = 0;   // the hf_status the plugin returned
  /// The converted result, or the PLUGIN-CMD-004 refusal of a result past
  /// its caps (the call then fails and is rolled back).
  hefesto::diag::Outcome<hefesto::cmd::Value> value = hefesto::cmd::Value{};
  /// Diagnostics the plugin emitted during the call (already rewritten by
  /// the ABI emitter), attached to the command result.
  std::vector<hefesto::diag::Diagnostic> diagnostics;
};

/// Calls the plugin's handler with the parsed arguments (the ABI glue
/// builds the hf_value array; tests pass a fake).
using PluginInvoke = std::function<PluginReply(const ArgList& args, hefesto::cmd::CommandContext& context)>;

/// The cmd::Handler of `desc` (design D10).
[[nodiscard]] hefesto::cmd::Handler make_command_handler(Session& session, CommandDesc desc, PluginInvoke invoke);

/// Registers `desc` in `registry` with make_command_handler(). Plugin
/// commands go into the exact-name table (cmd::kScriptClient), so an
/// abbreviated lookup never matches them ("Plugin commands in the command
/// API"; `viafix::st` does not resolve).
[[nodiscard]] std::optional<hefesto::diag::Diagnostic> register_plugin_command(hefesto::cmd::CommandRegistry& registry,
                                                                      Session& session, CommandDesc desc,
                                                                      PluginInvoke invoke);

/// Rolls back the steps recorded since `mark` (merged, undone, dropped;
/// no redo entry is left). False when that is impossible because the undo
/// history was cleared since `mark` (a command such as `load` ran): the
/// caller's diagnostic then says the edits stay.
[[nodiscard]] bool roll_back_since(editor::EditorState& editor, const undo::StepMark& mark, bool magic_compat);

/// How a `run_command` call from a plugin ended.
enum class RunStatus : std::uint8_t {
  ok,            // the command ran and succeeded
  failed,        // the command ran and failed (its diagnostics are in `result`)
  not_found,     // no such command
  wrong_thread,  // not on the command thread (HF_E_WRONG_THREAD); nothing ran
  recursion,     // the 17th nesting level (HF_E_RECURSION); nothing ran
  limit,         // past the per-callback command budget (HF_E_LIMIT); nothing ran
  refused,       // not exactly one command; nothing ran
  denied,        // the command's class is refused for this plugin (HF_E_PERMISSION); nothing ran
  no_session,    // no dispatcher attached (HF_E_STATE); nothing ran
};

struct RunOutcome {
  RunStatus status = RunStatus::ok;
  hefesto::cmd::CommandResult result;
};

/// The command-class verdict on one invocation (PERM, Q-PLUGIN-18).
struct ClassVerdict {
  std::optional<hefesto::diag::Diagnostic> refusal;  // set: refused (HF_E_PERMISSION)
  bool read = false;  // a `read`-class command: run under the undo guard
};

/// Decides whether a plugin may run `invocation`.
using ClassCheck = std::function<ClassVerdict(const hefesto::cmd::Invocation& invocation)>;

/// `host->run_command(line)` (design D9): checked against the command
/// thread, the nesting depth, the callback's command budget and `check`,
/// then run through the session's dispatcher with Origin::plugin. A
/// `read`-class command that changed the design is rolled back
/// (`magic_compat` for the undo replay) and answers `denied` with
/// PLUGIN-SEC-005 (perm::ReadGuard).
[[nodiscard]] RunOutcome run_command(Session& session, std::string_view line, const ClassCheck& check = {},
                                     bool magic_compat = true);

/// A line queued with `host->post_command`, run by the command thread
/// between two commands (design D9, Q-PLUGIN-52): the same checks as
/// run_command except the nesting and callback-scope ones, then run as a
/// top-level command (its own undo group; logged, with Origin::plugin and
/// `origin`, `plugin:<id>@<version>`, as its source).
[[nodiscard]] RunOutcome run_posted(Session& session, std::string_view line, std::string_view origin,
                                    const ClassCheck& check = {}, bool magic_compat = true);

}  // namespace hefesto::plugin::bridge
