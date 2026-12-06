// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Built-in command classes for plugins (capability
// plugin-security-and-platforms, Requirement "Built-in command classes for
// plugins"; Q-PLUGIN-18; openspec/changes/m13-plugins design D13).
//
// Every registered command has a row in perm/command_class_table.inc
// (subcommands too where the class differs, such as `gds read` versus
// `gds write`):
//   read        layout.read     queries; guarded: a change is rolled back
//   mutate      layout.write    the default for an unlisted command
//   file-write  project.write   and the output path must lie in the project
//   denied      never           quit, exit, shell, source, plugin, crash,
//                               mcp, the '*' test commands, `setting set`
//                               of security settings, and the commands that
//                               run scripts or processes later (macro, tag,
//                               send, flow, pdk, sim, ...)
//
// The bridge (CMD) calls admit() for each run_command before running it:
// denied or a missing permission -> HF_E_PERMISSION with PLUGIN-SEC-001; a
// file-write whose output path is outside the project folder, or cannot be
// determined statically -> HF_E_PERMISSION with PLUGIN-SEC-003. For a `read`
// command it takes a ReadGuard before and checks it after; a violation is
// rolled back by the bridge (UndoLog::abort_open_step) and reported with
// misclassified() (PLUGIN-SEC-005) plus PLUGIN-SEC-001.
//
// Subcommands are matched case-insensitively; a file-write or denied
// subcommand also matches any prefix of its name (`gds wr` is `gds write`),
// so an abbreviation never escapes a stricter class. The command name must
// be the full name the registry resolved (a leading `magic::` is ignored).
//
// Owner: PERM.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/namespaces.hpp"
#include "hefesto/plugin/perm/permission.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::plugin::perm {

enum class CommandClass : std::uint8_t { read, mutate, file_write, denied };

/// "read", "mutate", "file-write", "denied".
[[nodiscard]] std::string_view class_name(CommandClass cls) noexcept;
/// The permission a class needs; nullopt for denied.
[[nodiscard]] std::optional<Kind> class_permission(CommandClass cls) noexcept;

struct ClassEntry {
  std::string_view command;
  std::string_view subcommand;  // "" for the command's own row
  CommandClass cls = CommandClass::mutate;
  int target_arg = -1;  // file-write: index in Invocation::args of the output path; -1: undeterminable;
                        // kTargetLastArg: the last argument
};

/// ClassEntry::target_arg of a command whose output path is its last
/// argument wherever options put it (`export -format <id> [-cell <c>] <file>`).
inline constexpr int kTargetLastArg = -2;

/// What classify() decided for one invocation.
struct Classification {
  CommandClass cls = CommandClass::mutate;
  const ClassEntry* entry = nullptr;  // nullptr: unlisted (mutate) or a '*' command (denied)
};

class CommandClassTable {
 public:
  /// The rows of command_class_table.inc.
  [[nodiscard]] static const CommandClassTable& builtin();

  /// `rows` must stay alive and be sorted by (command, subcommand).
  explicit CommandClassTable(std::span<const ClassEntry> rows) : rows_(rows) {}

  [[nodiscard]] Classification classify(const hefesto::cmd::Invocation& invocation) const;
  /// Whether `command` has a row or a rule ('*' commands).
  [[nodiscard]] bool listed(std::string_view command) const;
  [[nodiscard]] std::span<const ClassEntry> entries() const noexcept { return rows_; }

 private:
  std::span<const ClassEntry> rows_;
};

/// The class of `invocation` in the built-in table (design "Area
/// contracts": classify).
[[nodiscard]] CommandClass classify(const hefesto::cmd::Invocation& invocation);

/// Whether `setting set <key>` changes a security setting (denied).
[[nodiscard]] bool security_setting(std::string_view key) noexcept;

/// Whether `target` (absolute, or relative to `project_root`) lies inside
/// `project_root` after lexical normalization. False for an empty root.
[[nodiscard]] bool inside_project(const platform::Path& target, const platform::Path& project_root);

/// Whether `slot` may run `invocation`: Done, or PLUGIN-SEC-001 (denied,
/// missing permission) or PLUGIN-SEC-003 (file-write target). `function`
/// names the host function in the text ("run_command"). `project_root` is
/// the open project's folder (empty when none is open: every file-write is
/// refused).
[[nodiscard]] hefesto::diag::Status admit(const abi::PluginSlot& slot, const hefesto::cmd::Invocation& invocation,
                                          const platform::Path& project_root,
                                          std::string_view function = "run_command",
                                          const CommandClassTable& table = CommandClassTable::builtin());

/// The undo guard of a `read` command: taken before the command runs,
/// violated() after it when the command recorded an undo event or closed or
/// changed a step.
class ReadGuard {
 public:
  explicit ReadGuard(const undo::UndoLog& log) noexcept;
  [[nodiscard]] bool violated(const undo::UndoLog& log) const noexcept;

 private:
  std::size_t open_events_;
  std::size_t steps_;
  std::size_t position_;
  undo::StepMark mark_;
};

/// PLUGIN-SEC-005: the internal-error record naming the misclassified
/// command.
[[nodiscard]] hefesto::diag::Diagnostic misclassified(std::string_view command);

}  // namespace hefesto::plugin::perm
