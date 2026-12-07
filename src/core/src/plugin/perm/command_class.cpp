// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: PERM (openspec/changes/m13-plugins design D13, Q-PLUGIN-18).

#include "hefesto/plugin/perm/command_class.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/plugin/perm/codes.hpp"
#include "hefesto/plugin/perm/require.hpp"

namespace hefesto::plugin::perm {

namespace {

constexpr auto read = CommandClass::read;
constexpr auto mutate = CommandClass::mutate;
constexpr auto file_write = CommandClass::file_write;
constexpr auto denied = CommandClass::denied;

#define HEFESTO_COMMAND_CLASS(command, subcommand, cls, target) ClassEntry{command, subcommand, cls, target},
constexpr ClassEntry kRows[] = {
#include "plugin/perm/command_class_table.inc"
};
#undef HEFESTO_COMMAND_CLASS

constexpr bool sorted_rows() {
  for (std::size_t i = 1; i < std::size(kRows); ++i) {
    const auto& a = kRows[i - 1];
    const auto& b = kRows[i];
    if (a.command > b.command || (a.command == b.command && a.subcommand >= b.subcommand)) {
      return false;
    }
  }
  return true;
}
static_assert(sorted_rows(), "command_class_table.inc must be sorted by (command, subcommand) without duplicates");

/// Settings a plugin may never change (`setting set`).
constexpr std::array<std::string_view, 4> kSecurityPrefixes{"mcp", "plugins.", "security.", "sandbox"};

char lower(char c) {
  return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool equal_ci(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return lower(x) == lower(y);
         });
}

bool prefix_ci(std::string_view word, std::string_view of) {
  return !word.empty() && word.size() <= of.size() && equal_ci(word, of.substr(0, word.size()));
}

/// Whether a subcommand row matches the typed word: exactly, or by prefix
/// for the stricter classes.
bool matches(const ClassEntry& row, std::string_view word) {
  if (equal_ci(word, row.subcommand)) {
    return true;
  }
  const bool strict = row.cls == file_write || row.cls == denied;
  return strict && prefix_ci(word, row.subcommand);
}

/// `path` normalized lexically, without a trailing separator ("/a/b/." is
/// "/a/b").
platform::Path without_trailing_separator(const platform::Path& path) {
  platform::Path p = path.lexically_normal();
  if (!p.has_filename() && p.has_relative_path()) {
    p = p.parent_path();
  }
  return p;
}

hefesto::diag::Diagnostic outside(const abi::PluginSlot& slot, std::string_view command, std::string_view why) {
  return hefesto::diag::make(codes::kSecOutsideProject,
                             "plugin " + slot.id + ": " + std::string{command} + " " + std::string{why});
}

hefesto::diag::Status check_target(const abi::PluginSlot& slot, const hefesto::cmd::Invocation& invocation,
                                   const ClassEntry* entry, const platform::Path& project_root) {
  int index = entry == nullptr ? -1 : entry->target_arg;
  if (index == kTargetLastArg) {
    index = static_cast<int>(invocation.args.size()) - 1;
  }
  if (index < 0 || static_cast<std::size_t>(index) >= invocation.args.size()) {
    return outside(slot, invocation.name, "has no output path that can be checked before it runs");
  }
  const std::string& target = invocation.args[static_cast<std::size_t>(index)];
  if (project_root.empty()) {
    return outside(slot, invocation.name, "would write '" + target + "' but no project is open");
  }
  if (!inside_project(platform::Path{target}, project_root)) {
    return outside(slot, invocation.name,
                   "would write '" + target + "' outside the project folder " + project_root.generic_string());
  }
  return hefesto::diag::Done{};
}

}  // namespace

std::string_view class_name(CommandClass cls) noexcept {
  switch (cls) {
    case CommandClass::read:
      return "read";
    case CommandClass::mutate:
      return "mutate";
    case CommandClass::file_write:
      return "file-write";
    case CommandClass::denied:
      return "denied";
  }
  return "mutate";
}

std::optional<Kind> class_permission(CommandClass cls) noexcept {
  switch (cls) {
    case CommandClass::read:
      return Kind::layout_read;
    case CommandClass::mutate:
      return Kind::layout_write;
    case CommandClass::file_write:
      return Kind::project_write;
    case CommandClass::denied:
      return std::nullopt;
  }
  return std::nullopt;
}

const CommandClassTable& CommandClassTable::builtin() {
  static const CommandClassTable table{kRows};
  return table;
}

Classification CommandClassTable::classify(const hefesto::cmd::Invocation& invocation) const {
  const std::string_view name = hefesto::cmd::strip_namespace(invocation.name);
  if (name.starts_with('*')) {
    return {denied, nullptr};
  }
  if (name == "setting" && invocation.args.size() >= 2 && equal_ci(invocation.args[0], "set") &&
      security_setting(invocation.args[1])) {
    return {denied, nullptr};
  }
  const auto first = std::lower_bound(rows_.begin(), rows_.end(), name,
                                      [](const ClassEntry& row, std::string_view n) { return row.command < n; });
  const ClassEntry* base = nullptr;
  const ClassEntry* sub = nullptr;
  const std::string_view word = invocation.args.empty() ? std::string_view{} : std::string_view{invocation.args[0]};
  for (auto it = first; it != rows_.end() && it->command == name; ++it) {
    if (it->subcommand.empty()) {
      base = &*it;
    } else if (!word.empty() && matches(*it, word) && (sub == nullptr || it->cls > sub->cls)) {
      sub = &*it;
    }
  }
  const ClassEntry* chosen = sub != nullptr ? sub : base;
  return chosen == nullptr ? Classification{mutate, nullptr} : Classification{chosen->cls, chosen};
}

bool CommandClassTable::listed(std::string_view command) const {
  const std::string_view name = hefesto::cmd::strip_namespace(command);
  if (name.starts_with('*')) {
    return true;
  }
  return std::any_of(rows_.begin(), rows_.end(), [name](const ClassEntry& row) { return row.command == name; });
}

CommandClass classify(const hefesto::cmd::Invocation& invocation) {
  return CommandClassTable::builtin().classify(invocation).cls;
}

bool security_setting(std::string_view key) noexcept {
  return std::any_of(kSecurityPrefixes.begin(), kSecurityPrefixes.end(),
                     [key](std::string_view prefix) { return prefix_ci(prefix, key); });
}

bool inside_project(const platform::Path& target, const platform::Path& project_root) {
  if (project_root.empty()) {
    return false;
  }
  const platform::Path root = without_trailing_separator(project_root);
  const platform::Path full = without_trailing_separator(target.is_absolute() ? target : project_root / target);
  auto f = full.begin();
  for (auto r = root.begin(); r != root.end(); ++r, ++f) {
    if (f == full.end() || *r != *f) {
      return false;
    }
  }
  return f != full.end();  // the root itself is not a file inside it
}

hefesto::diag::Status admit(const abi::PluginSlot& slot, const hefesto::cmd::Invocation& invocation,
                            const platform::Path& project_root, std::string_view function,
                            const CommandClassTable& table) {
  const Classification c = table.classify(invocation);
  const std::string what = std::string{function} + " '" + std::string{invocation.name} + "'";
  const auto permission = class_permission(c.cls);
  if (!permission) {
    return permission_refused(slot, what, "none (the command is denied to plugins)");
  }
  if (auto granted = require(slot, *permission, what); !granted) {
    return granted;
  }
  if (c.cls == file_write) {
    return check_target(slot, invocation, c.entry, project_root);
  }
  return hefesto::diag::Done{};
}

ReadGuard::ReadGuard(const undo::UndoLog& log) noexcept
    : open_events_(log.open_event_count()), steps_(log.step_count()), position_(log.position()), mark_(log.mark()) {}

bool ReadGuard::violated(const undo::UndoLog& log) const noexcept {
  const undo::StepMark now = log.mark();
  return log.open_event_count() != open_events_ || log.step_count() != steps_ || log.position() != position_ ||
         now.generation != mark_.generation || now.dropped != mark_.dropped;
}

hefesto::diag::Diagnostic misclassified(std::string_view command) {
  return hefesto::diag::make(codes::kSecMisclassified,
                             "internal error: command '" + std::string{command} +
                                 "' is classified read for plugins but changed the design; it was rolled back");
}

}  // namespace hefesto::plugin::perm
