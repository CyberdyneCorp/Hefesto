// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugins in hefesto-cli (capability plugin-api, Requirement "Plugins in
// headless runs"; plugin-security-and-platforms, "Grant and state store"
// (development roots), "Native plugin hardening on desktop" (safe mode);
// plugin-packaging-and-distribution, "Command-line management" and "Plugin
// command"; Q-PLUGIN-19, Q-PLUGIN-22; openspec/changes/m13-plugins design D8,
// tasks 6.6 and 6.7).
//
// Flags (parsed by parse_plugin_option, called from options.cpp):
//   --no-plugins               load no plugin at all
//   --plugin <id>[@<range>]    restrict the enabled set (repeatable)
//   --plugin-path <dir>        an extra plugin root (repeatable; developer mode)
//   --developer-mode           unsigned plugins and extra roots may load
//   --safe-mode                no third-party plugin is loaded
//   --yes-permissions <list>   comma-separated grants for unsigned and
//                              development-root plugins; a declared
//                              permission not listed fails the load with
//                              PLUGIN-SEC-004
// The argv mode `hefesto-cli plugin list [--json] | info <id> | enable <id> |
// disable <id>` runs without a session (install, remove, verify and update
// come with packages, R3/R4).
//
// Crash breadcrumbs (task 12.4, Q-PLUGIN-21): an open record left by the
// previous session in `<app state>/plugins/breadcrumb`
// (plugin_breadcrumb_posix.hpp) is reported first (PLUGIN-FAULT-002, naming
// the plugin) and the plugins still load unless --no-plugins or --safe-mode
// says otherwise. With --no-plugins the file is only read. The session maps
// and locks the file when its first native plugin loads and keeps it until
// it ends; before that, and in a session without native plugins, it holds
// no descriptor (Magic's `*files` lists the same descriptors as Magic).
//
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/perm/state_store.hpp"
#include "hefesto/plugin/registry/runtime.hpp"

namespace hefesto::cmd {
class CommandRegistry;
}

namespace hefesto::platform {
class TaskExecutor;
}

namespace hefesto::cli {

struct PluginCliOptions {
  bool no_plugins = false;
  bool developer_mode = false;
  bool safe_mode = false;
  std::vector<std::string> only;                   // --plugin <id>[@<range>] as given
  std::vector<std::filesystem::path> paths;        // --plugin-path
  std::optional<std::vector<std::string>> yes_permissions;  // --yes-permissions

  friend bool operator==(const PluginCliOptions&, const PluginCliOptions&) = default;
};

/// Reads the value of an option (`--name=value` or the next word); nullopt
/// after reporting a missing value.
using OptionValue = std::function<std::optional<std::string_view>(std::string_view name)>;

/// True when `arg` is a plugin flag; it is then applied to `options` (a bad
/// value sets `error`).
[[nodiscard]] bool parse_plugin_option(std::string_view arg, const OptionValue& value, PluginCliOptions& options,
                                       std::optional<std::string>& error);

/// The usage lines of the plugin flags and the argv mode.
[[nodiscard]] std::string plugin_usage_text();

/// The Runtime policy of the flags; a bad `--plugin` value fails with
/// CLI-USAGE-001.
[[nodiscard]] hefesto::diag::Outcome<plugin::Options> runtime_options(const PluginCliOptions& options);

/// Where this platform's user root is (from HOME and, on Linux,
/// XDG_DATA_HOME, the platform's definition of the data directory). The
/// system roots are desktop-only and never scanned by hefesto-cli.
[[nodiscard]] std::vector<plugin::registry::Root> host_roots();

/// `<app data>`, which holds `plugins/state.json` (Q-PLUGIN-19), from the
/// same variables.
[[nodiscard]] std::filesystem::path host_app_data();

/// Binds the Runtime's enabled-state services to `store`: stored decisions
/// are read at startup, `plugin enable|disable` are recorded.
void bind_state_store(plugin::Services& services, plugin::perm::StateStore& store);

/// The plugin set of one hefesto-cli session: created with the session,
/// started before the first document is opened.
class PluginSession {
 public:
  /// `tasks` runs plugin tasks and exporters (the session's executor; null:
  /// the runtime's own small pool).
  PluginSession(const PluginCliOptions& options, platform::FileSystem& files, hefesto::cmd::CommandRegistry& registry,
                hefesto::diag::DiagnosticSink& sink, platform::TaskExecutor* tasks = nullptr);
  ~PluginSession();
  PluginSession(const PluginSession&) = delete;
  PluginSession& operator=(const PluginSession&) = delete;

  /// Attaches the session's dispatcher (the command thread, Q-PLUGIN-11;
  /// `project_root` bounds plugin file writes, Q-PLUGIN-18), then
  /// discovers, resolves, loads and initializes the enabled plugins.
  void start(hefesto::cmd::Dispatcher& dispatcher, const std::filesystem::path& project_root);
  [[nodiscard]] plugin::Runtime* runtime() noexcept { return runtime_.get(); }

 private:
  // Before runtime_, which writes into it; opened with the first native
  // plugin (Services::breadcrumbs).
  std::unique_ptr<plugin::BreadcrumbStore> breadcrumbs_;
  std::unique_ptr<plugin::NativeLoader> loader_;
  std::unique_ptr<plugin::perm::StateStore> state_;
  std::unique_ptr<plugin::Runtime> runtime_;
};

/// True when argv starts with the `plugin` mode word.
[[nodiscard]] bool is_plugin_argv(std::span<const std::string_view> args) noexcept;

/// `hefesto-cli plugin <sub> ...` (argv[1..] after `plugin`); returns the
/// exit status (0 success, 1 failure, 2 usage).
[[nodiscard]] int run_plugin_argv(std::span<const std::string_view> args, std::FILE* out, std::FILE* err);

}  // namespace hefesto::cli
