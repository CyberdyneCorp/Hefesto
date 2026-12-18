// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plugin lifecycle (plugin/registry/runtime.hpp).
// Owner: LOADER (m13-plugins design D3, D8).

#include "hefesto/plugin/registry/runtime.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

#include "hefesto/cmd/command_log.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/loader/codes.hpp"
#include "hefesto/plugin/registry/codes.hpp"
#include "hefesto/plugin/loader/entry.hpp"
#include "hefesto/ui/state.hpp"

namespace hefesto::plugin::registry {

namespace {



// PLUGIN-SEC-004 is declared by PERM (perm/codes.inc): a development-root
// plugin declares a permission that --yes-permissions does not list.
constexpr std::string_view kSecNeedsYesPermissions = "PLUGIN-SEC-004";
// PLUGIN-LOAD-001 is declared by ABI (abi/codes.inc): API not supported.
constexpr std::string_view kLoadApi = "PLUGIN-LOAD-001";

std::string label(const registry::Discovered& d) {
  return d.manifest.id + " " + d.manifest.version.to_string();
}

Request exact(const std::string& id, const manifest::SemVer& version) {
  const std::string text = "=" + version.to_string();
  return {id, *manifest::Range::parse(text), text};
}

std::mutex& link_mutex() {
  static std::mutex m;
  return m;
}

std::map<const hefesto::cmd::CommandRegistry*, Runtime*>& links() {
  static std::map<const hefesto::cmd::CommandRegistry*, Runtime*> map;
  return map;
}

// The post-command update hook through which a runtime drains between
// commands (ui::UiState::update_handlers; found again by its target type).
struct DrainHook {
  Runtime* runtime = nullptr;
  void operator()(editor::EditorState& /*editor*/) const { runtime->drain(); }
};

}  // namespace

struct Runtime::Record {
  registry::Discovered plugin;
  State state = State::discovered;
  bool loadable = false;  // passed verify()
  std::vector<std::string> granted;
  std::vector<hefesto::diag::Diagnostic> diagnostics;
  std::unique_ptr<Instance> instance;  // kept while disabled: the library stays mapped
};

std::string_view state_name(State state) noexcept {
  switch (state) {
    case State::discovered: return "discovered";
    case State::verified: return "verified";
    case State::loaded: return "loaded";
    case State::initialized: return "initialized";
    case State::active: return "active";
    case State::failed: return "failed";
    case State::disabled: return "disabled";
    case State::unloaded: return "unloaded";
  }
  return "discovered";
}

Runtime* runtime_for(const hefesto::cmd::CommandRegistry& registry) noexcept {
  const std::scoped_lock lock{link_mutex()};
  const auto found = links().find(&registry);
  return found == links().end() ? nullptr : found->second;
}

Runtime::Runtime(Services services, Options options)
    : services_(std::move(services)),
      options_(std::move(options)),
      breadcrumb_(own_breadcrumbs_.bytes()),
      threads_(services_.tasks),
      panels_(panel::Registry::Options{.headless = services_.panel_dispatcher == nullptr,
                                       .dispatcher = services_.panel_dispatcher,
                                       .sink = services_.panel_events}) {
  breadcrumb_.start_session();
  bridge_services_.session = &bridge_session_;
  bridge_services_.commands = services_.commands;
  bridge_services_.formats = &formats_;
  bridge_services_.threads = &threads_;
  bridge_services_.breadcrumb = &breadcrumb_;
  bridge_services_.on_fault_limit = [this](abi::PluginSlot& slot) {
    const std::scoped_lock lock{faulted_mutex_};
    faulted_.push_back(slot.id);
  };
  bridge_services_.register_panel = [this](abi::PluginSlot& slot, const hf_value* value) {
    return panel::register_from_value(panels_, slot, value);
  };
  bridge_services_.panel_set = [this](abi::PluginSlot& slot, const hf_value* value) {
    return panel::set_from_value(panels_, slot, value);
  };
  bridge_services_.overlay_publish = [this](abi::PluginSlot& slot, const hf_value* value) {
    return overlay::publish_from_value(overlays_, slot, value);
  };
  bridge_services_.overlay_clear = [this](abi::PluginSlot& slot, const hf_value* value) {
    return overlay::clear_from_value(overlays_, slot, value);
  };
  io_services_.formats = &formats_;
  io_services_.session = &bridge_session_;
  io_services_.delegate_exporters = true;  // on a thread of their own, never the tasks' workers
  if (!services_.factory) {
    services_.factory = default_factory();
  }
  if (services_.commands != nullptr) {
    const std::scoped_lock lock{link_mutex()};
    links()[services_.commands] = this;
  }
}

Runtime::~Runtime() {
  for (auto it = load_order_.rbegin(); it != load_order_.rend(); ++it) {
    if ((*it)->instance && (*it)->state == State::active) {
      (*it)->instance->shutdown();  // its tasks are joined first (NativeInstance)
    }
  }
  threads_.tasks().stop_all();
  breadcrumb_.mark_clean();
  if (services_.commands != nullptr) {
    const std::scoped_lock lock{link_mutex()};
    links().erase(services_.commands);
  }
  detach();
}

void Runtime::attach(hefesto::cmd::Dispatcher& dispatcher, platform::Path project_root) {
  detach();
  bridge_session_.attach(dispatcher);
  bridge_services_.project_root = std::move(project_root);
  attached_editor_ = bridge_session_.editor();
  if (attached_editor_ != nullptr) {
    io_cmd::attach(*attached_editor_, &io_services_);
    ui::state(*attached_editor_).update_handlers.emplace_back(DrainHook{this});  // design D9: between commands
  }
}

void Runtime::detach() noexcept {
  if (attached_editor_ != nullptr) {
    io_cmd::attach(*attached_editor_, nullptr);
    std::erase_if(ui::state(*attached_editor_).update_handlers, [this](const auto& handler) {
      const auto* hook = handler.template target<DrainHook>();
      return hook != nullptr && hook->runtime == this;
    });
    attached_editor_ = nullptr;
  }
  bridge_session_.detach();
}

void Runtime::drain() {
  const bridge::Session& session = bridge_session_;
  if (!session.on_command_thread() || session.in_callback() || session.depth() > 0 ||
      hefesto::cmd::ReplayedByOuterCommand::active()) {
    return;
  }
  disable_faulted();
  threads_.drain();
}

void Runtime::disable_faulted() {
  std::vector<std::string> ids;
  {
    const std::scoped_lock lock{faulted_mutex_};
    ids.swap(faulted_);
  }
  for (const auto& id : ids) {
    if (find_active(id) != nullptr) {
      (void)disable_impl(id, false);  // for this session only (Q-PLUGIN-20)
    }
  }
}

void Runtime::report(const hefesto::diag::Diagnostic& d) const {
  if (services_.sink != nullptr) {
    services_.sink->emit(d);
  }
}

void Runtime::report(Record& record, hefesto::diag::Diagnostic d) const {
  report(d);
  record.diagnostics.push_back(std::move(d));
}

// ---- discovery and verification --------------------------------------------

void Runtime::discover() {
  if (services_.files == nullptr) {
    return;
  }
  std::vector<registry::Root> roots = services_.roots;
  for (const auto& extra : options_.extra_roots) {
    roots.push_back({registry::RootKind::extra, extra});
  }
  manifest::ParseContext context;
  if (services_.commands != nullptr) {
    const hefesto::cmd::CommandRegistry* commands = services_.commands;
    context.is_builtin_command = [commands](std::string_view name) { return commands->find(name) != nullptr; };
  }
  auto found = registry::discover(*services_.files, roots, services_.builtins, context);
  for (const auto& d : found.diagnostics) {
    report(d);
  }
  for (auto& plugin : found.plugins) {
    if (find_version(plugin.manifest.id, plugin.manifest.version) == nullptr) {
      auto record = std::make_unique<Record>();
      record->plugin = std::move(plugin);
      records_.push_back(std::move(record));
    }
  }
}

std::optional<hefesto::diag::Diagnostic> Runtime::check_grants(Record& record) const {
  const auto& declared = record.plugin.manifest.permissions;
  if (record.plugin.trust == registry::Trust::hefesto) {
    record.granted = declared;  // built-ins are app code
    return std::nullopt;
  }
  if (!options_.yes_permissions) {
    record.granted = declared;
    if (!declared.empty()) {
      report(record, hefesto::diag::make(registry::codes::kLoadDeveloperGrant,
                                label(record.plugin) + " from a development root is granted its declared permissions "
                                                       "without a consent sheet (developer mode)"));
    }
    return std::nullopt;
  }
  std::vector<std::string> missing;
  for (const auto& p : declared) {
    if (std::find(options_.yes_permissions->begin(), options_.yes_permissions->end(), p) ==
        options_.yes_permissions->end()) {
      missing.push_back(p);
    }
  }
  if (missing.empty()) {
    record.granted = declared;
    return std::nullopt;
  }
  std::string list;
  for (const auto& p : missing) {
    list += (list.empty() ? "" : ",") + p;
  }
  return hefesto::diag::make(kSecNeedsYesPermissions, label(record.plugin) + " not loaded: --yes-permissions must list " + list);
}

void Runtime::verify(Record& record) {
  record.loadable = false;
  record.diagnostics.clear();
  const auto& m = record.plugin.manifest;
  const bool builtin = record.plugin.root == registry::RootKind::builtin;
  if (!options_.plugins) {
    return;
  }
  if (options_.safe_mode && !builtin) {
    if (!safe_mode_reported_) {
      report(hefesto::diag::make(registry::codes::kLoadSafeMode, "safe mode: no third-party plugin is loaded"));
      safe_mode_reported_ = true;
    }
    record.diagnostics.push_back(hefesto::diag::make(registry::codes::kLoadSafeMode, "not loaded in safe mode"));
    return;
  }
  if (!m.hefesto.contains(services_.host_version)) {
    report(record, hefesto::diag::make(registry::codes::kDepHostVersion,
                              label(record.plugin) + " requires Hefesto " + m.hefesto_text + "; this Hefesto is " +
                                  services_.host_version.to_string()));
    return;
  }
  if (m.api.major != loader::kHostApiMajor || m.api.minor_min > loader::kHostApiMinor) {
    report(record, hefesto::diag::make(kLoadApi, "plugin requires API " + std::to_string(m.api.major) + "." +
                                            std::to_string(m.api.minor_min) + " or later; this Hefesto provides " +
                                            std::to_string(loader::kHostApiMajor) + "." + std::to_string(loader::kHostApiMinor)));
    return;
  }
  if (!builtin && m.kind == manifest::Kind::native && !m.supports_platform(services_.platform)) {
    report(record, hefesto::diag::make(registry::codes::kLoadPlatform,
                              label(record.plugin) + " has no library for " + services_.platform));
    return;
  }
  if (!builtin && m.kind == manifest::Kind::native && services_.loader == nullptr) {
    report(record, hefesto::diag::make(loader::codes::kLoadNoLoader, label(record.plugin) + ": this host loads no native code"));
    return;
  }
  if (record.plugin.trust == registry::Trust::unsigned_ && !options_.developer_mode) {
    report(record, hefesto::diag::make(registry::codes::kLoadUnsigned,
                              label(record.plugin) + " is unsigned (" +
                                  std::string{registry::root_kind_name(record.plugin.root)} +
                                  " root); unsigned plugins load only in developer mode"));
    return;
  }
  if (auto refused = check_grants(record)) {
    report(record, std::move(*refused));
    return;
  }
  record.loadable = true;
  if (record.state == State::discovered) {
    record.state = State::verified;
  }
}

// ---- resolution --------------------------------------------------------------

std::vector<Request> Runtime::active_pins() const {
  std::vector<Request> pins;
  for (const auto& r : records_) {
    if (r->state == State::active) {
      pins.push_back(exact(r->plugin.manifest.id, r->plugin.manifest.version));
    }
  }
  return pins;
}

hefesto::diag::Outcome<registry::Plan> Runtime::resolve(const std::vector<Request>& requests) const {
  std::vector<registry::Candidate> candidates;
  for (const auto& r : records_) {
    if (r->loadable) {
      candidates.push_back({r->plugin.manifest.id, r->plugin.manifest.version, r->plugin.manifest.dependencies});
    }
  }
  std::vector<Request> all = active_pins();
  all.insert(all.end(), requests.begin(), requests.end());
  return registry::resolve(candidates, all, options_.resolve_limits);
}

std::vector<Request> Runtime::enabled_requests() const {
  if (!options_.plugins) {
    return {};
  }
  if (!options_.only.empty()) {
    return options_.only;
  }
  std::set<std::string, std::less<>> ids;
  for (const auto& r : records_) {
    const std::string& id = r->plugin.manifest.id;
    const bool stored_off = services_.stored_enabled && services_.stored_enabled(id) == std::optional<bool>{false};
    if (r->loadable && !disabled_.contains(id) && !stored_off) {
      ids.insert(id);
    }
  }
  std::vector<Request> requests;
  for (const auto& id : ids) {
    requests.push_back({id, manifest::Range{}, "*"});
  }
  return requests;
}

// The whole enabled set when it resolves; otherwise each request in id order
// is added only when the set still resolves, and each refusal is reported.
void Runtime::start_set(std::vector<Request> requests) {
  if (requests.empty()) {
    return;
  }
  if (auto plan = resolve(requests)) {
    load_and_init(plan.value());
    return;
  }
  std::sort(requests.begin(), requests.end(), [](const Request& a, const Request& b) { return a.id < b.id; });
  std::vector<Request> accepted;
  for (auto& r : requests) {
    std::vector<Request> trial = accepted;
    trial.push_back(r);
    if (auto plan = resolve(trial)) {
      accepted = std::move(trial);
    } else {
      report(plan.error());
    }
  }
  if (auto plan = resolve(accepted)) {
    load_and_init(plan.value());
  }
}

void Runtime::survey() {
  discover();
  for (auto& r : records_) {
    verify(*r);
  }
}

void Runtime::start() {
  survey();
  for (const auto& r : options_.only) {
    const bool known = std::any_of(records_.begin(), records_.end(),
                                   [&r](const auto& rec) { return rec->plugin.manifest.id == r.id; });
    if (!known) {
      report(hefesto::diag::make(registry::codes::kLoadUnknownPlugin, "--plugin " + r.id + ": no such plugin is installed"));
    }
  }
  start_set(enabled_requests());
}

// ---- loading -----------------------------------------------------------------

void Runtime::load_and_init(const registry::Plan& plan) {
  for (const auto& id : plan.order) {
    Record* record = find_version(id, plan.chosen.at(id));
    if (record == nullptr || record->state == State::active) {
      continue;
    }
    const auto& deps = record->plugin.manifest.dependencies;
    const auto missing = std::find_if(deps.begin(), deps.end(), [this](const manifest::Dependency& d) {
      return find_active(d.id) == nullptr;
    });
    if (missing != deps.end()) {
      report(*record, hefesto::diag::make(registry::codes::kLoadDependentSkipped,
                                 label(record->plugin) + " not loaded: its dependency " + missing->id +
                                     " is not active"));
      continue;
    }
    if (const Record* holder = prefix_holder(*record); holder != nullptr) {
      report(*record, hefesto::diag::make(registry::codes::kLoadPrefixTaken,
                                 label(record->plugin) + " not loaded: prefix `" + record->plugin.manifest.prefix +
                                     "` is used by " + label(holder->plugin)));
      continue;
    }
    load_one(*record);
  }
}

const Runtime::Record* Runtime::prefix_holder(const Record& record) const {
  for (const auto& r : records_) {
    if (r->state == State::active && r->plugin.manifest.prefix == record.plugin.manifest.prefix &&
        r->plugin.manifest.id != record.plugin.manifest.id) {
      return r.get();
    }
  }
  return nullptr;
}

// The first native plugin moves the breadcrumb from memory to the host's
// file (Services::breadcrumbs), before its library runs any code.
void Runtime::open_breadcrumb_file(const Record& record) {
  if (breadcrumb_file_asked_ || record.plugin.manifest.kind != manifest::Kind::native || !services_.breadcrumbs) {
    return;
  }
  breadcrumb_file_asked_ = true;
  if (BreadcrumbStore* file = services_.breadcrumbs(); file != nullptr) {
    breadcrumb_.rebind(file->bytes());
  }
}

void Runtime::load_one(Record& record) {
  open_breadcrumb_file(record);
  if (!record.instance) {
    static hefesto::diag::NullSink dropped;
    auto made = services_.factory(LoadRequest{record.plugin, record.granted, services_.commands,
                                              services_.sink != nullptr ? *services_.sink : dropped, this});
    if (!made) {
      record.state = State::failed;
      report(record, made.error());
      return;
    }
    record.instance = std::move(made).value();
  }
  record.state = State::loaded;
  if (auto status = record.instance->init(); !status) {
    record.instance->shutdown();
    drop_ui(record);
    record.state = State::failed;
    if (status.error().code != registry::codes::kLoadInitFailed) {
      report(record, hefesto::diag::make(registry::codes::kLoadInitFailed, "init of " + label(record.plugin) + " failed"));
    }
    report(record, status.error());
    return;
  }
  record.state = State::active;
  load_order_.push_back(&record);
}

void Runtime::shut_down(Record& record) {
  record.instance->shutdown();
  drop_ui(record);
  record.state = State::disabled;
  load_order_.erase(std::remove(load_order_.begin(), load_order_.end(), &record), load_order_.end());
}

// A stopped plugin's panels and overlay datasets go with its registrations.
void Runtime::drop_ui(const Record& record) {
  panels_.remove_plugin(record.plugin.manifest.id);
  overlays_.remove_plugin(record.plugin.manifest.id);
}

// ---- enable and disable ------------------------------------------------------

hefesto::diag::Status Runtime::enable(std::string_view id) {
  const Record* shown = find_shown(id);
  if (shown == nullptr) {
    return hefesto::diag::make(registry::codes::kLoadUnknownPlugin, "no plugin " + std::string{id} + " is installed");
  }
  if (shown->state == State::active) {
    return hefesto::diag::Done{};
  }
  auto plan = resolve({Request{std::string{id}, manifest::Range{}, "*"}});
  if (!plan) {
    return plan.error();
  }
  disabled_.erase(std::string{id});
  if (services_.store_enabled) {
    if (auto stored = services_.store_enabled(id, true); !stored) {
      return stored.error();
    }
  }
  load_and_init(plan.value());
  if (Record* active = find_active(id); active != nullptr) {
    return hefesto::diag::Done{};
  }
  const Record* now = find_shown(id);
  if (now != nullptr && !now->diagnostics.empty()) {
    return now->diagnostics.back();
  }
  return hefesto::diag::make(registry::codes::kLoadState, std::string{id} + " could not be enabled");
}

hefesto::diag::Status Runtime::disable(std::string_view id) {
  return disable_impl(id, true);
}

hefesto::diag::Status Runtime::disable_impl(std::string_view id, bool store) {
  if (find_shown(id) == nullptr) {
    return hefesto::diag::make(registry::codes::kLoadUnknownPlugin, "no plugin " + std::string{id} + " is installed");
  }
  disabled_.insert(std::string{id});
  if (store && services_.store_enabled) {
    if (auto stored = services_.store_enabled(id, false); !stored) {
      return stored.error();
    }
  }
  Record* target = find_active(id);
  if (target == nullptr) {
    return hefesto::diag::Done{};
  }
  // Dependents first, latest loaded first; each depends (transitively) on id.
  std::set<std::string, std::less<>> gone{std::string{id}};
  bool changed = true;
  while (changed) {
    changed = false;
    for (auto it = load_order_.rbegin(); it != load_order_.rend(); ++it) {
      Record* r = *it;
      const auto& deps = r->plugin.manifest.dependencies;
      const bool needs = std::any_of(deps.begin(), deps.end(), [&gone](const auto& d) { return gone.contains(d.id); });
      if (needs && !gone.contains(r->plugin.manifest.id)) {
        gone.insert(r->plugin.manifest.id);
        report(*r, hefesto::diag::make(registry::codes::kLoadDependentDisabled,
                              label(r->plugin) + " disabled: it depends on " + std::string{id}));
        shut_down(*r);
        changed = true;
        break;
      }
    }
  }
  shut_down(*target);
  return hefesto::diag::Done{};
}

// ---- queries -----------------------------------------------------------------

Runtime::Record* Runtime::find_active(std::string_view id) {
  for (auto& r : records_) {
    if (r->plugin.manifest.id == id && r->state == State::active) {
      return r.get();
    }
  }
  return nullptr;
}

const Runtime::Record* Runtime::find_shown(std::string_view id) const {
  const Record* best = nullptr;
  for (const auto& r : records_) {
    if (r->plugin.manifest.id != id) {
      continue;
    }
    if (r->state == State::active || r->state == State::disabled) {
      return r.get();
    }
    if (best == nullptr || r->plugin.manifest.version > best->plugin.manifest.version) {
      best = r.get();
    }
  }
  return best;
}

Runtime::Record* Runtime::find_version(std::string_view id, const manifest::SemVer& version) {
  for (auto& r : records_) {
    if (r->plugin.manifest.id == id && r->plugin.manifest.version == version) {
      return r.get();
    }
  }
  return nullptr;
}

std::optional<State> Runtime::state(std::string_view id) const {
  const Record* r = find_shown(id);
  return r == nullptr ? std::nullopt : std::optional{r->state};
}

namespace {

PluginInfo make_info(const registry::Discovered& d, State state, const std::vector<std::string>& granted,
                     const std::vector<hefesto::diag::Diagnostic>& diagnostics) {
  const auto& m = d.manifest;
  PluginInfo info{m.id, m.version.to_string(), m.name, m.prefix, m.kind, state, d.trust, d.root, d.dir,
                  m.permissions, granted, {}, diagnostics};
  for (const auto& dep : m.dependencies) {
    info.dependencies.push_back(dep.id + " " + dep.range_text);
  }
  return info;
}

}  // namespace

std::vector<PluginInfo> Runtime::list() const {
  std::vector<const Record*> sorted;
  for (const auto& r : records_) {
    sorted.push_back(r.get());
  }
  std::sort(sorted.begin(), sorted.end(), [](const Record* a, const Record* b) {
    if (a->plugin.manifest.id != b->plugin.manifest.id) {
      return a->plugin.manifest.id < b->plugin.manifest.id;
    }
    return a->plugin.manifest.version > b->plugin.manifest.version;
  });
  std::vector<PluginInfo> out;
  for (const Record* r : sorted) {
    out.push_back(make_info(r->plugin, r->state, r->granted, r->diagnostics));
  }
  return out;
}

std::optional<PluginInfo> Runtime::info(std::string_view id) const {
  const Record* r = find_shown(id);
  if (r == nullptr) {
    return std::nullopt;
  }
  return make_info(r->plugin, r->state, r->granted, r->diagnostics);
}

}  // namespace hefesto::plugin::registry
