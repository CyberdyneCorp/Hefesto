// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Script plugins (capability plugin-api, Requirement "Script plugins";
// capability plugin-security-and-platforms, Requirements "Script plugin
// sandbox", "Script plugin memory accounting", "Permissions";
// openspec/changes/m13-plugins design D19; Q-PLUGIN-8, -27, -55..-59).
//
// A script plugin is a manifest of kind `script` whose entry is a Tcl file.
// Each one gets:
//   - its own interpreter of the hefesto-scripting sandbox
//     (hefesto::script::create_project_interpreter), never shared, so no
//     variable, namespace or channel is visible to another plugin or to the
//     project's interpreter; `magic::` does not exist in it (Q-PLUGIN-8:
//     Magic's commands are reached only through
//     hefesto::plugin::run_command);
//   - a sandbox policy built from its grants (script/policy.hpp);
//   - an abi::PluginSlot whose host table is the one native plugins get:
//     every `hefesto::plugin::*` Tcl command (script/tcl_api.hpp) calls the
//     same trampolines (state, thread and permission checks), and its
//     commands, importers and exporters are registered through
//     host->register_command / register_importer / register_exporter with
//     C handlers of this module, so argument parsing, undo groups, result
//     caps and logging are the bridge's (bridge::make_command_handler);
//   - a time limit per callback (the interpreter's evaluation limit) and a
//     memory account (Tcl patch 0003, script/accounting.hpp).
//
// A callback is one top-level evaluation in the plugin's interpreter (init,
// a command, an importer, an exporter, shutdown). Past its time limit it
// fails with `plugin time limit exceeded` (PLUGIN-SCR-002); past the memory
// limit with `plugin memory limit exceeded` (PLUGIN-SCR-003), and once no
// callback of the plugin runs any more the interpreter is deleted and
// recreated and the entry script evaluated again (registrations it repeats
// are re-bound, not registered twice; Q-PLUGIN-59).
//
// Unload deletes the interpreter (shutdown); a developer-mode reload
// (reload()) is shutdown followed by init with the entry script read again.
//
// Inside namespace hefesto::plugin this module's namespace hides
// hefesto::script: write the scripting core's names in full.
//
// Owner: SCRIPT (m13-plugins design D3).

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/abi/host_table.hpp"
#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/registry/runtime.hpp"
#include "hefesto/plugin/script/limits.hpp"

namespace hefesto::app {
class SettingsStack;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::script {
class Interpreter;
}

namespace hefesto::plugin::bridge {
struct Services;
}

namespace hefesto::plugin::script {

/// What the host gives the script loader. Null pointers are derived from
/// the session's plugin Runtime (registry::runtime_for(*request.commands)):
/// its bridge services, their session's editor, the editor's settings.
struct Host {
  platform::FileSystem* files = nullptr;   // reads entry scripts; required
  platform::Path app_data;                 // `<app data>`; plugin-data is `<app data>/plugin-data/<id>/`
  bool developer_mode = false;             // reload() allowed
  bridge::Services* bridge = nullptr;      // the command bridge of the session
  editor::EditorState* editor = nullptr;   // the session the interpreters belong to
  const app::SettingsStack* settings = nullptr;  // the limit settings
  /// Files the user picked in a host file dialog in this session
  /// (files.*:user-picked); read when an interpreter is created.
  std::function<std::vector<platform::Path>()> user_picked;
};

class ScriptPlugin;

/// Loads one script plugin (`request.plugin.manifest.kind` is script): its
/// slot and interpreter are made by init(). PLUGIN-SCR-006 when the host
/// has no file system or session to run it in.
[[nodiscard]] hefesto::diag::Outcome<std::unique_ptr<registry::Instance>> make_instance(
    const registry::LoadRequest& request, const Host& host);

/// make_instance() with `host`, as a registry::InstanceFactory (the
/// Runtime's script factory; tests pass it as Services::factory).
[[nodiscard]] registry::InstanceFactory make_factory(Host host);

/// The script plugin behind `instance`, or null for another kind.
[[nodiscard]] ScriptPlugin* as_script_plugin(registry::Instance* instance) noexcept;

/// The interpreters of script plugins and their callbacks (see the file
/// comment). Non-movable: the slot's hf_ctx and the C handlers point here.
class ScriptPlugin final : public registry::Instance {
 public:
  struct Impl;
  explicit ScriptPlugin(std::unique_ptr<Impl> impl);
  ~ScriptPlugin() override;
  ScriptPlugin(const ScriptPlugin&) = delete;
  ScriptPlugin& operator=(const ScriptPlugin&) = delete;
  ScriptPlugin(ScriptPlugin&&) = delete;
  ScriptPlugin& operator=(ScriptPlugin&&) = delete;

  /// Creates the interpreter and evaluates the entry script with
  /// registrations open (the C API's init).
  [[nodiscard]] hefesto::diag::Status init() override;
  /// Runs the shutdown hook (hefesto::plugin::on_shutdown), removes every
  /// registration and deletes the interpreter.
  void shutdown() override;
  /// Developer mode only (PLUGIN-SCR-007 otherwise): shutdown() and init()
  /// with the entry script read again.
  [[nodiscard]] hefesto::diag::Status reload();

  [[nodiscard]] abi::PluginSlot& slot() noexcept;
  [[nodiscard]] const Limits& limits() const noexcept;
  /// The plugin's interpreter; null before init and after shutdown.
  [[nodiscard]] hefesto::script::Interpreter* interpreter() noexcept;
  /// Bytes the plugin's callbacks hold through Tcl's allocator now.
  [[nodiscard]] std::int64_t memory_balance() const noexcept;
  /// Interpreters created so far (1 after init; +1 per memory reset or reload).
  [[nodiscard]] std::uint32_t generation() const noexcept;

  // Used by the Tcl commands and the C handlers of this module.
  [[nodiscard]] Impl& impl() noexcept { return *impl_; }

 private:
  std::unique_ptr<Impl> impl_;
};

/// This module's host functions: none (script plugins call the table the
/// other modules fill). Called by nobody yet; kept for the module contract
/// of the scaffold.
void install_host_functions(abi::HostFunctionTable& table);

}  // namespace hefesto::plugin::script
