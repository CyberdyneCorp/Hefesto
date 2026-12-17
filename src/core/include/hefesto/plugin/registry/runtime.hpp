// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin::Runtime: the session's plugin set (capability plugin-api,
// Requirements "Plugin lifecycle", "Plugins in headless runs"; capability
// plugin-security-and-platforms, "Native plugin hardening on desktop"
// (location, search paths, unsigned code, safe mode), "Grant and state
// store" (development roots); openspec/changes/m13-plugins design D4, D7,
// D8, tasks 6.1-6.3).
//
// Owned by the session (the CLI's Session, the desktop's CoreSession),
// created after settings and before the first document. start() discovers
// the installed plugins (registry/discovery.hpp), keeps those that may load
// (rule 1 of "Dependency and version compatibility", platform, trust, safe
// mode, development-root grants), resolves the enabled set
// (registry/resolve.hpp) and loads and initializes it in dependency order.
//
// States (plugin-api "Plugin lifecycle"): discovered -> verified -> loaded ->
// initialized -> active, or failed; disable() leaves `disabled` (the native
// library stays mapped and enable() re-runs init in the same process);
// script plugins end `unloaded` (R2). A plugin whose dependency is not
// active stays `verified` and gets PLUGIN-LOAD-004 naming the dependency.
//
// Loading is behind the Instance seam: the default factory maps native
// plugins through Services::loader (NativeLoader, after the Q-PLUGIN-10
// dependency plan) or takes a built-in's entry from the static table, and
// adapts the C ABI (registry/native_instance.cpp). Tests inject fakes either
// at the NativeLoader (hand-built hf_plugin_api) or at the factory.
//
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/bridge/session.hpp"
#include "hefesto/plugin/cmd/io_commands.hpp"
#include "hefesto/plugin/fault/breadcrumb.hpp"
#include "hefesto/plugin/io/format_registry.hpp"
#include "hefesto/plugin/loader/builtin_table.hpp"
#include "hefesto/plugin/loader/native_loader.hpp"
#include "hefesto/plugin/overlay/store.hpp"
#include "hefesto/plugin/panel/registry.hpp"
#include "hefesto/plugin/registry/discovery.hpp"
#include "hefesto/plugin/registry/resolve.hpp"
#include "hefesto/plugin/thread/threads.hpp"

namespace hefesto::cmd {
class CommandRegistry;
class Dispatcher;
}

namespace hefesto::platform {
class TaskExecutor;
}

namespace hefesto::plugin::registry {

class Runtime;

enum class State : std::uint8_t { discovered, verified, loaded, initialized, active, failed, disabled, unloaded };

[[nodiscard]] std::string_view state_name(State state) noexcept;

/// A loaded plugin, as the lifecycle drives it.
class Instance {
 public:
  Instance() = default;
  Instance(const Instance&) = delete;
  Instance& operator=(const Instance&) = delete;
  virtual ~Instance() = default;

  /// Runs the plugin's init; registrations are accepted only while it runs.
  /// An error is the plugin's failure (its diagnostics in the Diagnostic).
  [[nodiscard]] virtual hefesto::diag::Status init() = 0;
  /// Calls the plugin's shutdown and removes every registration it made.
  virtual void shutdown() = 0;
};

/// What the factory gets to load one plugin.
struct LoadRequest {
  const registry::Discovered& plugin;
  const std::vector<std::string>& granted;  // the permissions granted for this session
  hefesto::cmd::CommandRegistry* commands = nullptr;
  hefesto::diag::DiagnosticSink& sink;
  /// The loading runtime (its bridge_services() are bound to every slot it
  /// creates); null only in tests that call a factory directly.
  Runtime* runtime = nullptr;
};

using InstanceFactory = std::function<hefesto::diag::Outcome<std::unique_ptr<Instance>>(const LoadRequest&)>;

/// Host services (design D4). Pointers are not owned and outlive the Runtime.
struct Services {
  platform::FileSystem* files = nullptr;
  NativeLoader* loader = nullptr;              // null: this host loads no native code
  hefesto::cmd::CommandRegistry* commands = nullptr;    // the session's registry
  hefesto::diag::DiagnosticSink* sink = nullptr;        // load-time diagnostics; null: dropped
  std::string platform;                        // manifests' name of this platform
  std::vector<registry::Root> roots;           // the standard user and system roots
  std::span<const loader::BuiltinEntry> builtins;
  manifest::SemVer host_version;
  /// Overrides the default native/built-in loading (tests).
  InstanceFactory factory;
  /// The enabled state the user stored (state.json, PERM); nullopt: no
  /// decision stored (enabled by default). Empty: nothing stored.
  std::function<std::optional<bool>(std::string_view id)> stored_enabled;
  /// Records an enable/disable decision; empty: kept for this session only.
  std::function<hefesto::diag::Status(std::string_view id, bool enabled)> store_enabled;
  /// Round 2 (design "As landed (R2): THREAD and FAULT"):
  /// runs plugin tasks; null: a small pool of the runtime's own. Never pass
  /// a pool the host uses for its own work: a plugin may keep 64 tasks
  /// running on it. Exporters run on a delegate thread of their own.
  platform::TaskExecutor* tasks = nullptr;
  /// The crash breadcrumb file (desktop and hefesto-cli map
  /// `<app state>/plugins/breadcrumb`), opened when the first native plugin
  /// loads, just before its library is loaded: the session writes in memory
  /// until then, so a session without native plugins holds no file. Called
  /// at most once, on the command thread; the store must outlive the
  /// Runtime. Empty, or a null result: kept in memory. Read the previous
  /// session (fault::check_previous_session) before creating the Runtime.
  std::function<BreadcrumbStore*()> breadcrumbs;
  /// Loads manifest kind `script` (the SCRIPT workstream's factory); empty:
  /// a script plugin fails with PLUGIN-LOAD-018.
  InstanceFactory script_factory;
  /// Panel callbacks (PANEL): the desktop host's UI-thread dispatcher and
  /// the sink it calls there. Null dispatcher: the runtime's panels() are
  /// headless (hefesto-cli): registrations and updates are kept, inert.
  panel::UiDispatcher* panel_dispatcher = nullptr;
  panel::EventSink panel_events;
};

/// The session's policy (hefesto-cli flags; the desktop settings).
struct Options {
  bool plugins = true;         // false: --no-plugins (nothing is loaded)
  bool safe_mode = false;      // --safe-mode: no third-party plugin is loaded
  bool developer_mode = false; // --developer-mode / plugins.developerMode
  std::vector<platform::Path> extra_roots;  // --plugin-path / plugins.extraRoots
  /// --plugin <id>[@<range>]: when non-empty, the enabled set is exactly
  /// these (plus their dependencies).
  std::vector<registry::Request> only;
  /// hefesto-cli --yes-permissions: the grants of unsigned and
  /// development-root plugins (Q-PLUGIN-19); a declared permission missing
  /// from it fails the load with PLUGIN-SEC-004. nullopt (the desktop until
  /// the consent sheet, D13): the declared permissions, with a warning.
  std::optional<std::vector<std::string>> yes_permissions;
  registry::ResolveLimits resolve_limits;
};

/// One installed plugin version, as `plugin list` and `plugin info` show it.
struct PluginInfo {
  std::string id;
  std::string version;
  std::string name;
  std::string prefix;
  manifest::Kind kind = manifest::Kind::native;
  State state = State::discovered;
  registry::Trust trust = registry::Trust::unsigned_;
  registry::RootKind root = registry::RootKind::user;
  platform::Path dir;
  std::vector<std::string> permissions;  // declared
  std::vector<std::string> granted;      // for this session
  std::vector<std::string> dependencies; // "<id> <range>"
  std::vector<hefesto::diag::Diagnostic> diagnostics;  // why it is not active
};

class Runtime {
 public:
  explicit Runtime(Services services, Options options = {});
  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;
  /// Shuts down every active plugin (reverse load order).
  ~Runtime();

  /// Discovery, filtering, resolution and loading of the enabled set; every
  /// diagnostic goes to Services::sink. Startup continues past any failure.
  void start();
  /// Discovery and verification only (states discovered / verified, with
  /// the reasons); nothing is loaded. Used by the argv mode's list and info.
  void survey();

  /// Rediscovers the roots (states of known plugins are kept).
  void discover();
  /// Resolves `requests` over the verified plugins, keeping active plugins
  /// at their versions; changes nothing.
  [[nodiscard]] hefesto::diag::Outcome<registry::Plan> resolve(const std::vector<registry::Request>& requests) const;
  /// Loads and initializes the plan's plugins that are not active yet.
  void load_and_init(const registry::Plan& plan);

  /// Enables a plugin (and what it needs) now; refused with the resolution
  /// diagnostic, changing nothing, when the set would not resolve.
  [[nodiscard]] hefesto::diag::Status enable(std::string_view id);
  /// Disables a plugin now: shutdown, registrations removed, library kept
  /// mapped; active dependents are disabled first, each with a diagnostic.
  [[nodiscard]] hefesto::diag::Status disable(std::string_view id);

  /// The state of the active (or newest) version of `id`; nullopt: unknown.
  [[nodiscard]] std::optional<State> state(std::string_view id) const;
  /// Every discovered plugin version, by id then version (newest first).
  [[nodiscard]] std::vector<PluginInfo> list() const;
  /// The active version of `id`, else its newest version.
  [[nodiscard]] std::optional<PluginInfo> info(std::string_view id) const;

  /// Attaches the session's dispatcher, on the thread that runs it (design
  /// D4, Q-PLUGIN-11): that thread becomes the command thread, plugin
  /// commands run through the dispatcher, `import`/`export` see this
  /// runtime's formats, and `file-write` commands a plugin runs must stay
  /// inside `project_root` (Q-PLUGIN-18). Before start() in a session.
  void attach(hefesto::cmd::Dispatcher& dispatcher, platform::Path project_root);
  /// Undoes attach(); host functions that need the session then answer
  /// HF_E_STATE. The destructor detaches.
  void detach() noexcept;

  /// The command bridge and format registry bound to every plugin slot
  /// this runtime creates (bridge::bind, before the plugin's entry runs).
  [[nodiscard]] bridge::Services& bridge_services() noexcept { return bridge_services_; }
  [[nodiscard]] io::FormatRegistry& formats() noexcept { return formats_; }
  /// post_command and submit_task of this runtime's plugins (THREAD).
  [[nodiscard]] thread::Threads& threads() noexcept { return threads_; }
  /// The crash breadcrumb this runtime writes (FAULT).
  [[nodiscard]] fault::Breadcrumb& breadcrumb() noexcept { return breadcrumb_; }
  /// The session's plugin panels and overlay datasets (PANEL, OVERLAY):
  /// register_panel / panel_set and overlay_publish / overlay_clear of every
  /// plugin this runtime loads land here; a plugin's entries are removed
  /// when it is disabled or its init fails. The desktop hosts read them.
  [[nodiscard]] panel::Registry& panels() noexcept { return panels_; }
  [[nodiscard]] overlay::Store& overlays() noexcept { return overlays_; }

  /// Command thread, between two commands (the attached editor's
  /// post-command update calls it): disables, for the session, the plugins
  /// whose fault counter reached 5 (PLUGIN-FAULT-001, not stored), then runs
  /// the commands plugins posted. No-op elsewhere (another thread, inside a
  /// plugin callback or a nested run_command).
  void drain();

  [[nodiscard]] const Options& options() const noexcept { return options_; }
  /// Services::script_factory (the default factory's route for scripts).
  [[nodiscard]] const InstanceFactory& script_factory() const noexcept { return services_.script_factory; }
  /// The session's command registry (where plugin commands are added).
  [[nodiscard]] hefesto::cmd::CommandRegistry* commands() const noexcept { return services_.commands; }

 private:
  struct Record;
  [[nodiscard]] Record* find_active(std::string_view id);
  [[nodiscard]] const Record* find_shown(std::string_view id) const;
  [[nodiscard]] Record* find_version(std::string_view id, const manifest::SemVer& version);
  void verify(Record& record);
  [[nodiscard]] std::optional<hefesto::diag::Diagnostic> check_grants(Record& record) const;
  void load_one(Record& record);
  void open_breadcrumb_file(const Record& record);
  [[nodiscard]] const Record* prefix_holder(const Record& record) const;
  void shut_down(Record& record);
  void drop_ui(const Record& record);
  [[nodiscard]] hefesto::diag::Status disable_impl(std::string_view id, bool store);
  void disable_faulted();
  [[nodiscard]] std::vector<registry::Request> enabled_requests() const;
  [[nodiscard]] std::vector<registry::Request> active_pins() const;
  void start_set(std::vector<registry::Request> requests);
  void report(const hefesto::diag::Diagnostic& d) const;
  void report(Record& record, hefesto::diag::Diagnostic d) const;
  [[nodiscard]] InstanceFactory default_factory() const;

  Services services_;
  Options options_;
  // Before records_: the slots' commands and formats refer to these, and
  // the slots are destroyed first.
  MemoryBreadcrumbStore own_breadcrumbs_;  // until the file opens (Services::breadcrumbs)
  fault::Breadcrumb breadcrumb_;
  bool breadcrumb_file_asked_ = false;
  thread::Threads threads_;
  bridge::Session bridge_session_;
  io::FormatRegistry formats_;
  panel::Registry panels_;
  overlay::Store overlays_;
  bridge::Services bridge_services_;
  io_cmd::IoServices io_services_;
  editor::EditorState* attached_editor_ = nullptr;
  std::mutex faulted_mutex_;
  std::vector<std::string> faulted_;  // ids whose fault counter reached 5, disabled by drain()
  std::vector<std::unique_ptr<Record>> records_;  // discovery order
  std::vector<Record*> load_order_;               // as loaded, for shutdown
  std::set<std::string, std::less<>> disabled_;   // disabled in this session
  bool safe_mode_reported_ = false;
};

/// The Runtime that owns `registry` (the session the `plugin` command runs
/// in); nullptr when the session has none (e.g. a test registry).
[[nodiscard]] Runtime* runtime_for(const hefesto::cmd::CommandRegistry& registry) noexcept;

}  // namespace hefesto::plugin::registry

// The contract names of design "Area contracts" (plugin::Runtime(Services));
// the classes live in plugin::registry, where abi::PluginSlot refers to them.
namespace hefesto::plugin {
using registry::Instance;
using registry::InstanceFactory;
using registry::LoadRequest;
using registry::Options;
using registry::PluginInfo;
using registry::Runtime;
using registry::runtime_for;
using registry::Services;
using registry::State;
using registry::state_name;
}  // namespace hefesto::plugin
