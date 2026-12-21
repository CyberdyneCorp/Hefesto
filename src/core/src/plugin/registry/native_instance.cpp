// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The default Instance factory: native plugins mapped through the host's
// NativeLoader after the Q-PLUGIN-10 plan, built-ins taken from the static
// table, both adapted over the C ABI (an abi::PluginSlot per plugin; entry,
// negotiation, init and shutdown). Owner: LOADER (m13-plugins design D3, D7,
// D8).

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/abi/negotiate.hpp"
#include "hefesto/plugin/bridge/invoke.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/loader/codes.hpp"
#include "hefesto/plugin/loader/entry.hpp"
#include "hefesto/plugin/registry/codes.hpp"
#include "hefesto/plugin/registry/runtime.hpp"
#include "hefesto/plugin/thread/threads.hpp"

namespace hefesto::plugin::registry {

namespace {

std::string label(const Discovered& d) {
  return d.manifest.id + " " + d.manifest.version.to_string();
}

/// Removes every command of `prefix` from the registry (`<prefix>::<name>`
/// in any client table): disabling a plugin makes them unknown commands.
void remove_commands(hefesto::cmd::CommandRegistry& registry, const std::string& prefix) {
  const std::string head = prefix + "::";
  for (const auto& client : registry.clients()) {
    std::vector<std::string> names;
    for (const auto* spec : registry.table(client)) {
      if (spec->name.starts_with(head)) {
        names.push_back(spec->name);
      }
    }
    for (const auto& name : names) {
      (void)registry.remove(name, client);
    }
  }
}

class NativeInstance final : public Instance {
 public:
  NativeInstance(std::unique_ptr<abi::PluginSlot> slot, hefesto::cmd::CommandRegistry* commands)
      : slot_(std::move(slot)), commands_(commands) {}
  NativeInstance(const NativeInstance&) = delete;
  NativeInstance& operator=(const NativeInstance&) = delete;
  NativeInstance(NativeInstance&&) = delete;
  NativeInstance& operator=(NativeInstance&&) = delete;
  ~NativeInstance() override { bridge::bind(*slot_, nullptr); }

  hefesto::diag::Status init() override {
    abi::PluginSlot& s = *slot_;
    s.state = abi::SlotState::loaded;
    s.faults.reset();  // enabling again starts the fault counter at 0 (Q-PLUGIN-20)
    if (thread::Threads* threads = threads_of(s); threads != nullptr) {
      threads->resume(s);
    }
    hf_status status = HF_OK;
    if (s.plugin_api.init != nullptr) {
      s.in_init = true;
      s.emitter.begin_callback();
      status = bridge::invoke(s, fault::CallbackKind::init, [&s] { return s.plugin_api.init(s.ctx(), s.plugin_api.user); });
      (void)s.emitter.end_callback();
      s.in_init = false;
    }
    if (status != HF_OK) {
      // Tasks init submitted run (cancelled) while the plugin may still call the host, then it is marked.
      stop_threads(s);
      s.state = abi::SlotState::failed;
      return hefesto::diag::make(codes::kLoadInitFailed, "init of " + s.id + " " + s.version + " returned status " +
                                                             std::to_string(status));
    }
    initialized_ = true;
    s.state = abi::SlotState::active;
    return hefesto::diag::Done{};
  }

  void shutdown() override {
    abi::PluginSlot& s = *slot_;
    stop_threads(s);  // its tasks cancelled and joined, posted commands dropped, before its shutdown
    if (initialized_ && s.plugin_api.shutdown != nullptr) {
      s.emitter.begin_callback();
      (void)bridge::invoke(s, fault::CallbackKind::shutdown,
                           [&s] { return s.plugin_api.shutdown(s.ctx(), s.plugin_api.user); });
      (void)s.emitter.end_callback();
    }
    initialized_ = false;
    if (commands_ != nullptr) {
      remove_commands(*commands_, s.prefix);
    }
    if (const bridge::Services* services = bridge::services_of(s); services != nullptr && services->formats != nullptr) {
      services->formats->remove(s.prefix);
    }
    s.registrations = {};
    s.allocations.release_all();
    s.state = abi::SlotState::disabled;
  }

 private:
  static thread::Threads* threads_of(const abi::PluginSlot& s) {
    const bridge::Services* services = bridge::services_of(s);
    return services == nullptr ? nullptr : services->threads;
  }
  static void stop_threads(abi::PluginSlot& s) {
    if (thread::Threads* threads = threads_of(s); threads != nullptr) {
      threads->stop(s);
    }
  }

  std::unique_ptr<abi::PluginSlot> slot_;
  hefesto::cmd::CommandRegistry* commands_;
  bool initialized_ = false;
};

std::unique_ptr<abi::PluginSlot> make_slot(const LoadRequest& request, Runtime* runtime) {
  const auto& m = request.plugin.manifest;
  auto slot = std::make_unique<abi::PluginSlot>();
  slot->id = m.id;
  slot->version = m.version.to_string();
  slot->prefix = m.prefix;
  slot->api_major = static_cast<std::uint32_t>(m.api.major);
  slot->api_minor_min = static_cast<std::uint32_t>(m.api.minor_min);
  for (const auto& point : m.provides) {
    if (const auto kind = abi::parse_extension_kind(point)) {
      slot->declare(*kind);
    }
  }
  if (auto granted = perm::PermissionSet::parse(request.granted)) {
    slot->granted = std::move(granted).value();
  }
  slot->runtime = runtime;
  if (runtime != nullptr) {
    bridge::bind(*slot, &runtime->bridge_services());  // CMD/IO host functions (design D4)
  }
  slot->emitter.bind(slot->id, slot->version, slot->prefix);
  hefesto::diag::DiagnosticSink* sink = &request.sink;
  slot->emitter.set_sink([sink](const diag::PluginDiagnostic& d) { sink->emit(diag::with_origin(d)); });
  (void)abi::make_host_table(*slot);
  return slot;
}

// The entry of a mapped library. A struct, not the bare function pointer:
// GCC's -Wshadow flags Outcome<T>'s constructor parameter `value` against
// value() when T is a function pointer type.
struct MappedEntry {
  loader::EntryFunction entry = nullptr;
};

// Maps the library (local dependencies first) and finds its entry.
hefesto::diag::Outcome<MappedEntry> map_native(const LoadRequest& request, platform::FileSystem& files,
                                                         NativeLoader& native) {
  const auto& m = request.plugin.manifest;
  const auto entry = m.native_entry.find(native.platform());
  if (entry == m.native_entry.end()) {
    return hefesto::diag::make(codes::kLoadPlatform, label(request.plugin) + " has no library for " + native.platform());
  }
  auto plan = loader::plan_native_load(files, request.plugin.dir / entry->second, native.platform());
  if (!plan) {
    return plan.error();
  }
  LibraryHandle last;
  for (const auto& library : plan.value()) {
    auto handle = native.open(library);
    if (!handle) {
      return handle.error();
    }
    last = handle.value();
  }
  auto symbol = native.symbol(last, loader::kEntrySymbol);
  if (!symbol) {
    return symbol.error();
  }
  return MappedEntry{reinterpret_cast<loader::EntryFunction>(symbol.value())};  // NOLINT: dlsym's object-to-function cast
}

// A script plugin goes to the SCRIPT workstream's factory (design "As landed
// (R2): THREAD and FAULT"); without one this host has no script plugins.
hefesto::diag::Outcome<std::unique_ptr<Instance>> load_script(const LoadRequest& request, const Runtime* runtime) {
  const InstanceFactory& factory = runtime->script_factory();
  if (!factory) {
    return hefesto::diag::make(codes::kLoadNoScripts, label(request.plugin) +
                                                          " is a script plugin; script plugins are not available on "
                                                          "this host");
  }
  return factory(request);
}

}  // namespace

InstanceFactory Runtime::default_factory() const {
  platform::FileSystem* files = services_.files;
  NativeLoader* native = services_.loader;
  auto* self = const_cast<Runtime*>(this);  // NOLINT(cppcoreguidelines-pro-type-const-cast): the slot's back pointer
  return [files, native, self](const LoadRequest& request) -> hefesto::diag::Outcome<std::unique_ptr<Instance>> {
    loader::EntryFunction entry = nullptr;
    if (request.plugin.builtin == nullptr && request.plugin.manifest.kind == manifest::Kind::script) {
      return load_script(request, self);
    }
    if (request.plugin.builtin != nullptr) {
      entry = request.plugin.builtin->entry;
    } else if (native != nullptr && files != nullptr && request.plugin.manifest.kind == manifest::Kind::native) {
      auto mapped = map_native(request, *files, *native);
      if (!mapped) {
        return mapped.error();
      }
      entry = mapped.value().entry;
    }
    if (entry == nullptr) {
      return hefesto::diag::make(loader::codes::kLoadNoLoader,
                                 label(request.plugin) + ": this host cannot load this kind of plugin");
    }
    auto slot = make_slot(request, self);
    hf_plugin_api out{};
    const hf_status status = entry(&slot->host_api, &out);
    const abi::ManifestApi api{slot->api_major, slot->api_minor_min};
    if (auto agreed = abi::negotiate(api, status, out, abi::HostVersion::current()); !agreed) {
      return agreed.error();
    }
    slot->plugin_api = out;
    slot->state = abi::SlotState::loaded;
    return std::unique_ptr<Instance>(std::make_unique<NativeInstance>(std::move(slot), request.commands));
  };
}

}  // namespace hefesto::plugin::registry
