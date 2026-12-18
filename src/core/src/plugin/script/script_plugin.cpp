// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Script plugins: loading, the interpreter's life, callbacks and the C
// handlers registered for them (hefesto/plugin/script/script_plugin.hpp).
// Owner: SCRIPT (m13-plugins design D3, D19).

#include "hefesto/plugin/script/script_plugin.hpp"

#include <exception>
#include <string>
#include <utility>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/bridge/invoke.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/bridge/values.hpp"
#include "hefesto/plugin/io/format_registry.hpp"
#include "hefesto/plugin/registry/codes.hpp"
#include "hefesto/plugin/script/codes.hpp"
#include "hefesto/plugin/script/policy.hpp"
#include "hefesto/plugin/thread/threads.hpp"
#include "hefesto/script/tcl/tcl_interpreter.hpp"
#include "plugin/script/script_internal.hpp"

namespace hefesto::plugin::script {

namespace {

namespace hdiag = hefesto::diag;
using hefesto::cmd::Value;

constexpr std::string_view kTclLimitCode = "SCRIPT-TCL-003";
constexpr std::string_view kTclLimitText = "time limit exceeded";
constexpr std::string_view kSandboxPrefix = "SCRIPT-SANDBOX-";
constexpr int kMaxArgDepth = 32;

std::string label(const registry::Discovered& plugin) {
  return plugin.manifest.id + " " + plugin.manifest.version.to_string();
}

// Tcl's memory limit was passed: stop the evaluation at this command
// boundary (called by the Tcl patch outside its allocator and locks).
void on_memory_exceeded(void* data) {
  auto* impl = static_cast<ScriptPlugin::Impl*>(data);
  if (impl->interp != nullptr) {
    impl->interp->request_interrupt();
  }
}

// A host value (an argument) as a Tcl value.
Value value_of(const hf_value& v, int depth) {
  switch (v.kind) {
    case HF_VALUE_INT:
      return Value{v.i};
    case HF_VALUE_BOOL:
      return Value{std::int64_t{v.i != 0 ? 1 : 0}};
    case HF_VALUE_DOUBLE:
      return Value{v.d};
    case HF_VALUE_STRING:
      return v.s.data == nullptr ? Value{std::string{}} : Value{std::string{v.s.data, v.s.len}};
    case HF_VALUE_LIST: {
      Value::List items;
      for (std::uint64_t i = 0; depth < kMaxArgDepth && v.items != nullptr && i < v.count; ++i) {
        items.push_back(value_of(v.items[i], depth + 1));
      }
      return Value{std::move(items)};
    }
    default:
      return Value{};
  }
}

hf_status release_value(void* /*user*/, void* ptr) {
  delete static_cast<bridge::ValueTree*>(ptr);  // NOLINT(cppcoreguidelines-owning-memory): handed out by call_command
  return HF_OK;
}

std::unique_ptr<abi::PluginSlot> make_slot(ScriptPlugin::Impl& impl, registry::Runtime* runtime) {
  const auto& m = impl.plugin.manifest;
  auto slot = std::make_unique<abi::PluginSlot>();
  slot->id = m.id;
  slot->command_thread_only = true;  // the interpreter is bound to this thread
  slot->version = m.version.to_string();
  slot->prefix = m.prefix;
  slot->api_major = static_cast<std::uint32_t>(m.api.major);
  slot->api_minor_min = static_cast<std::uint32_t>(m.api.minor_min);
  for (const auto& point : m.provides) {
    if (const auto kind = abi::parse_extension_kind(point)) {
      slot->declare(*kind);
    }
  }
  if (auto granted = perm::PermissionSet::parse(impl.granted)) {
    slot->granted = std::move(granted).value();
  }
  slot->runtime = runtime;
  bridge::bind(*slot, impl.host.bridge);
  slot->emitter.bind(slot->id, slot->version, slot->prefix);
  ScriptPlugin::Impl* self = &impl;
  slot->emitter.set_sink([self](const diag::PluginDiagnostic& d) {
    self->last_host = d.diagnostic;
    if (self->sink != nullptr) {
      self->sink->emit(diag::with_origin(d));
    }
  });
  slot->plugin_api.struct_size = sizeof(hf_plugin_api);
  slot->plugin_api.api_major = HF_API_VERSION_MAJOR;
  slot->plugin_api.api_minor = HF_API_VERSION_MINOR;
  slot->plugin_api.build_id = HF_API_BUILD_ID;
  slot->plugin_api.user = self;
  slot->plugin_api.release = &release_value;
  (void)abi::make_host_table(*slot);
  return slot;
}

// The location of a Tcl error: the entry script, at Tcl's -errorline.
hdiag::Location located(const hdiag::Diagnostic& error, const platform::Path& entry) {
  if (const auto* source = std::get_if<hdiag::SourceLocation>(&error.location)) {
    return hdiag::SourceLocation{source->file.empty() ? entry.generic_string() : source->file, source->line};
  }
  return hdiag::SourceLocation{entry.generic_string(), 0};
}

std::string where(const hdiag::Location& location) {
  if (const auto* source = std::get_if<hdiag::SourceLocation>(&location)) {
    return " (" + source->file + (source->line > 0 ? ", line " + std::to_string(source->line) : "") + ")";
  }
  return {};
}

// " (body line N)" from Tcl's errorInfo of a failed callback procedure:
// the line in the registered body where the error was raised.
std::string body_line(const hefesto::script::Interpreter& interp) {
  const auto info = interp.get_var("::errorInfo");
  if (!info) {
    return {};
  }
  const std::string text = info->to_string();
  constexpr std::string_view kMarker = "(procedure \"::hefesto::plugin::_";
  const std::size_t at = text.find(kMarker);
  const std::size_t line = at == std::string::npos ? at : text.find("\" line ", at);
  if (line == std::string::npos) {
    return {};
  }
  const std::size_t start = line + 7;
  const std::size_t stop = text.find(')', start);
  return stop == std::string::npos ? std::string{} : " (body line " + text.substr(start, stop - start) + ")";
}

bool time_limit_error(const hdiag::Diagnostic& error) {
  return error.code == kTclLimitCode || error.text == kTclLimitText;
}

}  // namespace

// ---- C handlers (the registrations' `user` is their Binding) ----------------

hf_status command_handler(hf_ctx /*ctx*/, void* user, const hf_command_call* call, hf_value* result) {
  const auto* binding = static_cast<const Binding*>(user);
  try {
    return binding->impl->call_command(*binding, call, result);
  } catch (const std::exception&) {
    return HF_E_INTERNAL;
  }
}

hf_status import_handler(hf_ctx /*ctx*/, void* user, hf_istream in) {
  const auto* binding = static_cast<const Binding*>(user);
  try {
    return binding->impl->call_import(*binding, in);
  } catch (const std::exception&) {
    return HF_E_INTERNAL;
  }
}

hf_status export_handler(hf_ctx /*ctx*/, void* user, hf_snapshot snapshot, hf_cell cell, hf_ostream out) {
  const auto* binding = static_cast<const Binding*>(user);
  try {
    return binding->impl->call_export(*binding, snapshot, cell, out);
  } catch (const std::exception&) {
    return HF_E_INTERNAL;
  }
}

// ---- Handles ------------------------------------------------------------------

std::string Handles::add(HandleKind kind, void* pointer, bool owned) {
  static constexpr std::string_view kNames[] = {"snapshot", "istream", "ostream"};
  std::string word = std::string{kNames[static_cast<std::size_t>(kind)]} + std::to_string(next_++);
  entries_[word] = Entry{kind, pointer, owned};
  return word;
}

const Handles::Entry* Handles::find(std::string_view word, HandleKind kind) const {
  const auto found = entries_.find(word);
  return found != entries_.end() && found->second.kind == kind ? &found->second : nullptr;
}

std::optional<Handles::Entry> Handles::take(std::string_view word) {
  const auto found = entries_.find(word);
  if (found == entries_.end()) {
    return std::nullopt;
  }
  Entry entry = found->second;
  entries_.erase(found);
  return entry;
}

std::vector<void*> Handles::clear() {
  std::vector<void*> owned;
  for (const auto& [word, entry] : entries_) {
    if (entry.owned) {
      owned.push_back(entry.pointer);
    }
  }
  entries_.clear();
  return owned;
}

// ---- the plugin's state -------------------------------------------------------

void ScriptPlugin::Impl::emit(hdiag::Diagnostic diagnostic) {
  slot->emitter.emit_host(std::move(diagnostic));
}

platform::Path ScriptPlugin::Impl::entry_path() const {
  return plugin.dir / plugin.manifest.script_entry;
}

Binding& ScriptPlugin::Impl::bind(BindingKind kind, std::string_view name, std::string proc) {
  static constexpr std::string_view kKinds[] = {"command:", "importer:", "exporter:"};
  std::string key = std::string{kKinds[static_cast<std::size_t>(kind)]} + std::string{name};
  auto& binding = bindings[key];
  if (binding == nullptr) {
    binding = std::make_unique<Binding>(Binding{this, kind, std::string{name}, {}});
  }
  binding->proc = std::move(proc);
  return *binding;
}

CallbackOutcome ScriptPlugin::Impl::run_callback(std::string_view what, std::string_view script) {
  if (interp == nullptr || broken) {
    emit(hdiag::make(codes::kResetFailed, std::string{what} + ": the plugin has no interpreter (its init failed "
                                                              "after a memory reset); reload or re-enable it"));
    return CallbackOutcome{HF_E_STATE, {}};
  }
  hefesto::cmd::CommandResult result;
  ++depth;
  {
    const AccountScope current{&account};
    result = interp->evaluate(script, hefesto::cmd::Origin::plugin);
  }
  --depth;
  for (std::size_t i = result.ok() ? 0 : 1; i < result.diagnostics.size(); ++i) {
    if (result.diagnostics[i].code.starts_with(kSandboxPrefix)) {
      emit(result.diagnostics[i]);  // the denial, now with the plugin's origin
    }
  }
  CallbackOutcome outcome = settle(what, result);
  if (reset_pending && depth == 0 && initialized) {
    reset();
  }
  return outcome;
}

CallbackOutcome ScriptPlugin::Impl::settle(std::string_view what, hefesto::cmd::CommandResult& result) {
  if (account.exceeded != 0) {
    if (!reset_pending) {
      reset_pending = true;
      emit(hdiag::make(codes::kMemoryLimit,
                       "plugin memory limit exceeded: " + std::string{what} + " of " + plugin.manifest.id +
                           " holds more than " + std::to_string(limits.memory_bytes >> 20U) +
                           " MiB through Tcl's allocator; the interpreter is reset and init runs again"));
    }
    return CallbackOutcome{HF_E_LIMIT, {}};
  }
  if (result.ok()) {
    return CallbackOutcome{HF_OK, std::move(result.value)};
  }
  const hdiag::Diagnostic& error = result.diagnostics.front();
  if (time_limit_error(error)) {
    emit(hdiag::make(codes::kTimeLimit, "plugin time limit exceeded: " + std::string{what} + " of " +
                                            plugin.manifest.id + " ran longer than " +
                                            std::to_string(limits.time.count()) + " s"));
    return CallbackOutcome{HF_E_LIMIT, {}};
  }
  hdiag::Location location = located(error, entry_path());
  last_failure = error.text + body_line(*interp) + where(location);
  emit(hdiag::make(codes::kScriptError, std::string{what} + ": " + last_failure, std::move(location)));
  return CallbackOutcome{HF_E_INTERNAL, {}};
}

hf_status ScriptPlugin::Impl::call_command(const Binding& binding, const hf_command_call* call, hf_value* result) {
  Value::List args;
  for (std::uint32_t i = 0; call != nullptr && call->args != nullptr && i < call->arg_count; ++i) {
    args.push_back(value_of(call->args[i], 0));
  }
  if (interp != nullptr) {
    (void)interp->set_var("::hefesto::plugin::_argv", Value{std::move(args)});
  }
  CallbackOutcome outcome =
      run_callback(plugin.manifest.prefix + "::" + binding.name, binding.proc + " $::hefesto::plugin::_argv");
  if (outcome.status != HF_OK) {
    return outcome.status;
  }
  auto* tree = new bridge::ValueTree(outcome.value);  // NOLINT(cppcoreguidelines-owning-memory): freed by release_value
  *result = tree->root();
  result->owner_token = tree;
  return HF_OK;
}

hf_status ScriptPlugin::Impl::call_import(const Binding& binding, hf_istream in) {
  const std::string word = handles.add(HandleKind::istream, in, false);
  const CallbackOutcome outcome = run_callback("importer " + binding.name, binding.proc + " " + word);
  (void)handles.take(word);
  return outcome.status;
}

hf_status ScriptPlugin::Impl::call_export(const Binding& binding, hf_snapshot snapshot, hf_cell cell, hf_ostream out) {
  const std::string snapshot_word = handles.add(HandleKind::snapshot, snapshot, false);
  const std::string out_word = handles.add(HandleKind::ostream, out, false);
  const std::string cell_word = std::to_string(reinterpret_cast<std::uintptr_t>(cell));  // NOLINT: the LIST layouts' integer form
  const CallbackOutcome outcome =
      run_callback("exporter " + binding.name, binding.proc + " " + snapshot_word + " " + cell_word + " " + out_word);
  (void)handles.take(snapshot_word);
  (void)handles.take(out_word);
  return outcome.status;
}

// ---- lifecycle ----------------------------------------------------------------

hdiag::Status ScriptPlugin::Impl::create_interpreter() {
  const perm::PermissionSet& grants = slot->granted;
  PolicyInputs inputs{plugin.manifest.id, plugin.dir, host.app_data, host.bridge->project_root, {}, limits.time};
  if (host.user_picked) {
    inputs.user_picked = host.user_picked();
  }
  if (!host.app_data.empty() && grants.covers(perm::Kind::files_write_plugin_data)) {
    (void)host.files->create_directories(plugin_data_dir(host.app_data, plugin.manifest.id));
  }
  try {
    interp = hefesto::script::create_project_interpreter(*host.editor, make_policy(grants, inputs));
    install_tcl_api(*this, *interp);
  } catch (const std::exception& error) {
    interp.reset();
    return hdiag::make(registry::codes::kLoadInitFailed,
                       "init of " + label(plugin) + " failed: its interpreter could not be created: " + error.what());
  }
  ++generation;
  reset_account(account, static_cast<long long>(limits.memory_bytes), &on_memory_exceeded, this);
  return hdiag::Done{};
}

thread::Threads* ScriptPlugin::Impl::threads() const {
  const bridge::Services* services = bridge::services_of(*slot);
  return services == nullptr ? nullptr : services->threads;
}

hdiag::Status ScriptPlugin::Impl::run_init(bool counted) {
  const platform::Path entry = entry_path();
  auto text = host.files->read(entry);
  if (!text.ok()) {
    return hdiag::make(registry::codes::kLoadInitFailed, "init of " + label(plugin) + " failed: its entry script " +
                                                             entry.generic_string() + " cannot be read: " +
                                                             text.error().text);
  }
  (void)interp->set_var("::hefesto::plugin::_entry", Value{entry.generic_string()});
  (void)interp->evaluate("info script $::hefesto::plugin::_entry", hefesto::cmd::Origin::plugin);
  slot->in_init = true;
  slot->emitter.begin_callback();
  const auto call = [this, &text] { return run_callback("init", text.value()).status; };
  const hf_status status = counted ? bridge::invoke(*slot, fault::CallbackKind::init, call) : call();
  (void)slot->emitter.end_callback();
  slot->in_init = false;
  if (status != HF_OK) {
    const std::string why = status == HF_E_LIMIT ? "a limit was exceeded" : last_failure;
    return hdiag::make(registry::codes::kLoadInitFailed, "init of " + label(plugin) + " failed: " + why);
  }
  return hdiag::Done{};
}

hdiag::Status ScriptPlugin::Impl::start() {
  slot->state = abi::SlotState::loaded;
  slot->faults.reset();  // enabling again starts the fault counter at 0 (Q-PLUGIN-20)
  if (thread::Threads* t = threads(); t != nullptr) {
    t->resume(*slot);
  }
  broken = false;
  reset_pending = false;
  auto created = create_interpreter();
  if (!created) {
    slot->state = abi::SlotState::failed;
    return created;
  }
  auto ran = run_init(true);
  if (!ran) {
    slot->state = abi::SlotState::failed;
    return ran;
  }
  initialized = true;
  slot->state = abi::SlotState::active;
  return hdiag::Done{};
}

void ScriptPlugin::Impl::release_handles() {
  for (void* owned : handles.clear()) {
    (void)slot->host_api.release(slot->ctx(), owned);
  }
}

void ScriptPlugin::Impl::remove_registrations() {
  for (const auto& [key, binding] : bindings) {
    if (binding->kind == BindingKind::command && commands != nullptr) {
      (void)commands->remove(plugin.manifest.prefix + "::" + binding->name, hefesto::cmd::kScriptClient);
    }
  }
  if (host.bridge != nullptr && host.bridge->formats != nullptr) {
    host.bridge->formats->remove(plugin.manifest.prefix);
  }
  bindings.clear();
  slot->registrations = {};
}

void ScriptPlugin::Impl::stop() {
  if (thread::Threads* t = threads(); t != nullptr) {
    t->stop(*slot);  // its posted lines dropped (PLUGIN-THR-004) before its shutdown, as a native plugin's
  }
  if (interp != nullptr && initialized && !broken) {
    slot->emitter.begin_callback();
    (void)bridge::invoke(*slot, fault::CallbackKind::shutdown,
                         [this] { return run_callback("shutdown", "::hefesto::plugin::_run_shutdown").status; });
    (void)slot->emitter.end_callback();
  }
  remove_registrations();
  release_handles();
  slot->allocations.release_all();
  interp.reset();
  initialized = false;
  reset_pending = false;
  broken = false;
  slot->state = abi::SlotState::disabled;
}

void ScriptPlugin::Impl::reset() {
  reset_pending = false;
  release_handles();
  interp.reset();
  if (auto created = create_interpreter(); !created) {
    broken = true;
    emit(hdiag::make(codes::kResetFailed, created.error().text));
    return;
  }
  rebinding = true;
  auto ran = run_init(false);
  rebinding = false;
  if (!ran) {
    broken = true;
    interp.reset();
    emit(hdiag::make(codes::kResetFailed, "after its memory reset, " + ran.error().text +
                                              "; the plugin answers no call until it is reloaded or re-enabled"));
  }
}

// ---- ScriptPlugin ---------------------------------------------------------------

ScriptPlugin::ScriptPlugin(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {
  impl_->owner = this;
}

ScriptPlugin::~ScriptPlugin() {
  // Registrations left by a missing shutdown() would point at freed bindings.
  if (!impl_->bindings.empty()) {
    impl_->remove_registrations();
  }
  impl_->release_handles();
  impl_->interp.reset();
  bridge::bind(*impl_->slot, nullptr);
}

hdiag::Status ScriptPlugin::init() {
  return impl_->start();
}

void ScriptPlugin::shutdown() {
  impl_->stop();
}

hdiag::Status ScriptPlugin::reload() {
  if (!impl_->host.developer_mode) {
    return hdiag::make(codes::kReloadRefused, "reload of " + label(impl_->plugin) + " needs developer mode");
  }
  impl_->stop();
  return impl_->start();
}

abi::PluginSlot& ScriptPlugin::slot() noexcept {
  return *impl_->slot;
}

const Limits& ScriptPlugin::limits() const noexcept {
  return impl_->limits;
}

hefesto::script::Interpreter* ScriptPlugin::interpreter() noexcept {
  return impl_->interp.get();
}

std::int64_t ScriptPlugin::memory_balance() const noexcept {
  return impl_->account.balance;
}

std::uint32_t ScriptPlugin::generation() const noexcept {
  return impl_->generation;
}

// ---- loading --------------------------------------------------------------------

namespace {

// `host` with what it leaves null taken from the session's Runtime.
Host resolve_host(const registry::LoadRequest& request, Host host) {
  registry::Runtime* runtime = request.commands != nullptr ? registry::runtime_for(*request.commands) : nullptr;
  if (host.bridge == nullptr && runtime != nullptr) {
    host.bridge = &runtime->bridge_services();
  }
  if (host.editor == nullptr && host.bridge != nullptr && host.bridge->session != nullptr) {
    host.editor = host.bridge->session->editor();
  }
  if (host.settings == nullptr && host.editor != nullptr) {
    host.settings = &host.editor->settings;
  }
  return host;
}

std::optional<hdiag::Diagnostic> unloadable(const registry::LoadRequest& request, const Host& host) {
  const std::string what = label(request.plugin) + ": ";
  if (request.plugin.manifest.kind != manifest::Kind::script) {
    return hdiag::make(codes::kCannotLoad, what + "not a script plugin");
  }
  if (host.files == nullptr || host.bridge == nullptr || host.editor == nullptr) {
    return hdiag::make(codes::kCannotLoad, what + "script plugins need a session with a command dispatcher "
                                                  "and a file system; none is attached");
  }
  if (request.plugin.manifest.script_entry.empty()) {
    return hdiag::make(codes::kCannotLoad, what + "the manifest names no entry script");
  }
  return std::nullopt;
}

}  // namespace

hdiag::Outcome<std::unique_ptr<registry::Instance>> make_instance(const registry::LoadRequest& request,
                                                                  const Host& host) {
  Host resolved = resolve_host(request, host);
  if (auto refusal = unloadable(request, resolved)) {
    return std::move(*refusal);
  }
  auto impl = std::make_unique<ScriptPlugin::Impl>();
  impl->plugin = request.plugin;
  impl->granted = request.granted;
  impl->host = std::move(resolved);
  impl->commands = request.commands != nullptr ? request.commands : impl->host.bridge->commands;
  impl->sink = &request.sink;
  impl->limits = resolve_limits(impl->host.settings, request.plugin.manifest.id);
  for (const auto& warning : impl->limits.warnings) {
    request.sink.emit(warning);
  }
  registry::Runtime* runtime = request.commands != nullptr ? registry::runtime_for(*request.commands) : nullptr;
  impl->slot = make_slot(*impl, runtime);
  return std::unique_ptr<registry::Instance>(std::make_unique<ScriptPlugin>(std::move(impl)));
}

registry::InstanceFactory make_factory(Host host) {
  return [host = std::move(host)](const registry::LoadRequest& request) { return make_instance(request, host); };
}

ScriptPlugin* as_script_plugin(registry::Instance* instance) noexcept {
  return dynamic_cast<ScriptPlugin*>(instance);
}

}  // namespace hefesto::plugin::script
