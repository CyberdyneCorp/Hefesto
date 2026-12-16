// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The state of one script plugin, shared by script_plugin.cpp (lifecycle,
// callbacks, C handlers) and tcl_api.cpp (the hefesto::plugin namespace).
// Private to src/core/src/plugin/script/. Owner: SCRIPT.

#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/value.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/plugin/registry/discovery.hpp"
#include "hefesto/plugin/script/script_plugin.hpp"
#include "hefesto/script/interp.hpp"
#include "plugin/script/accounting.hpp"

namespace hefesto::plugin::thread {
class Threads;
}

namespace hefesto::plugin::script {

/// What a registration's C handler calls back into.
enum class BindingKind : std::uint8_t { command, importer, exporter };

/// One registration of the plugin: the C handler's `user`. Stable for the
/// plugin's life (released by shutdown, after the registration is gone).
struct Binding {
  ScriptPlugin::Impl* impl = nullptr;
  BindingKind kind = BindingKind::command;
  std::string name;  // the command's short name or the format id
  std::string proc;  // the Tcl procedure the callback runs
};

/// Opaque Tcl words for host handles (`snapshot1`, `istream2`, ...;
/// Q-PLUGIN-58). Handles a callback receives (streams, an exporter's
/// snapshot) are borrowed and dropped when the callback ends; snapshots
/// from snapshot_open are released by `hefesto::plugin::release` or at
/// shutdown.
enum class HandleKind : std::uint8_t { snapshot, istream, ostream };

class Handles {
 public:
  struct Entry {
    HandleKind kind = HandleKind::snapshot;
    void* pointer = nullptr;
    bool owned = false;  // released through host->release
  };

  std::string add(HandleKind kind, void* pointer, bool owned);
  /// The handle `word` of `kind`, or null.
  [[nodiscard]] const Entry* find(std::string_view word, HandleKind kind) const;
  /// Removes `word`; the entry, or nullopt when unknown.
  std::optional<Entry> take(std::string_view word);
  /// Removes every handle; the owned pointers are returned for release.
  std::vector<void*> clear();

 private:
  std::uint64_t next_ = 1;
  std::map<std::string, Entry, std::less<>> entries_;
};

/// How one callback ended.
struct CallbackOutcome {
  hf_status status = HF_OK;
  hefesto::cmd::Value value;
};

struct ScriptPlugin::Impl {
  ScriptPlugin* owner = nullptr;
  registry::Discovered plugin;           // manifest and folder
  std::vector<std::string> granted;      // the session's grants
  Host host;                             // resolved: files, bridge, editor
  hefesto::cmd::CommandRegistry* commands = nullptr;
  hefesto::diag::DiagnosticSink* sink = nullptr;
  Limits limits;
  std::unique_ptr<abi::PluginSlot> slot;
  std::unique_ptr<hefesto::script::Interpreter> interp;
  TclAllocAccount account{};
  std::map<std::string, std::unique_ptr<Binding>, std::less<>> bindings;  // "<kind>:<name>"
  Handles handles;
  std::optional<hefesto::diag::Diagnostic> last_host;  // the newest record the slot emitted
  std::string last_failure;      // the newest script error, with its location
  int depth = 0;                 // callbacks of this plugin running now
  bool reset_pending = false;    // the memory limit was passed; reset at depth 0
  bool rebinding = false;        // init re-runs after a reset: repeated registrations re-bind
  bool broken = false;           // init failed after a reset (PLUGIN-SCR-008)
  bool initialized = false;
  std::uint32_t generation = 0;

  // ---- lifecycle (script_plugin.cpp) ----
  /// init: a new interpreter, then the entry script with registrations open.
  [[nodiscard]] hefesto::diag::Status start();
  /// shutdown: the shutdown hook, registrations removed, interpreter deleted.
  void stop();
  /// After the memory limit: a new interpreter and init again, re-binding
  /// the registrations it repeats (Q-PLUGIN-59).
  void reset();
  [[nodiscard]] hefesto::diag::Status create_interpreter();
  /// The entry script. `counted`: as one plugin callback of kind init
  /// (bridge::invoke: breadcrumb, fault counter; Q-PLUGIN-54). The re-init
  /// after a memory reset is not counted: it runs inside the callback that
  /// passed the limit, which is counted already.
  [[nodiscard]] hefesto::diag::Status run_init(bool counted);
  /// The session's THREAD services (posted lines), or null.
  [[nodiscard]] thread::Threads* threads() const;
  void release_handles();
  void remove_registrations();
  [[nodiscard]] platform::Path entry_path() const;

  // ---- callbacks (script_plugin.cpp) ----
  /// One top-level evaluation of `script` in the plugin's interpreter,
  /// named `what` in diagnostics, with the plugin's account current.
  [[nodiscard]] CallbackOutcome run_callback(std::string_view what, std::string_view script);
  /// The outcome of an evaluation: memory limit, time limit, script error.
  [[nodiscard]] CallbackOutcome settle(std::string_view what, hefesto::cmd::CommandResult& result);
  hf_status call_command(const Binding& binding, const hf_command_call* call, hf_value* result);
  hf_status call_import(const Binding& binding, hf_istream in);
  hf_status call_export(const Binding& binding, hf_snapshot snapshot, hf_cell cell, hf_ostream out);

  // ---- host calls (tcl_api.cpp) ----
  /// The Tcl error of a host function that answered `status`, with the
  /// record it emitted when there is one.
  [[nodiscard]] hefesto::cmd::CommandResult host_failure(std::string_view function, hf_status status) const;
  /// Emits `diagnostic` as a record about this plugin.
  void emit(hefesto::diag::Diagnostic diagnostic);

  /// Registration words from the prelude: the descriptor is built and
  /// handed to host->register_command (or re-bound while rebinding).
  [[nodiscard]] hefesto::cmd::CommandResult register_command(const hefesto::cmd::Invocation& invocation);
  [[nodiscard]] hefesto::cmd::CommandResult register_format(const hefesto::cmd::Invocation& invocation);
  /// A binding for `key` (new, or the existing one while rebinding).
  Binding& bind(BindingKind kind, std::string_view name, std::string proc);
};

/// The C handlers of script registrations (`user` is the Binding).
hf_status command_handler(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result);
hf_status import_handler(hf_ctx ctx, void* user, hf_istream in);
hf_status export_handler(hf_ctx ctx, void* user, hf_snapshot snapshot, hf_cell cell, hf_ostream out);

/// Defines the hefesto::plugin namespace in `interp` (tcl_api.cpp).
void install_tcl_api(ScriptPlugin::Impl& impl, hefesto::script::Interpreter& interp);

/// The Tcl name of an hf_status ("HF_E_PERMISSION").
[[nodiscard]] std::string_view status_name(hf_status status) noexcept;

/// A failed command result with one PLUGIN-SCR-005 diagnostic.
[[nodiscard]] hefesto::cmd::CommandResult bad_call(std::string text);

}  // namespace hefesto::plugin::script
