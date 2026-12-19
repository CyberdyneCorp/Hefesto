// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The lifecycle through the C ABI (m13-plugins task 6.3): in-process fake
// plugins (hand-built hf_plugin_api tables) reached through a fake
// NativeLoader over an in-memory plugin folder, so the default factory runs
// the Q-PLUGIN-10 plan, the entry, negotiation, init and shutdown exactly as
// for a mapped library. "Failing init does not block startup"
// (PLUGIN-LIFE-01), the registration window of init (registrations outside
// init are refused by the slot state), the declared extension kinds, the
// provisional build-id refusal, built-ins through the static table, and the
// library kept mapped across disable / enable. Owner: LOADER.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <map>
#include <string>
#include <thread>

#include "hefesto/platform/task_executor.hpp"
#include "hefesto/plugin/abi/plugin_slot.hpp"
#include "hefesto/plugin/registry/codes.hpp"
#include "loader/binary_builders.hpp"
#include "registry/runtime_fixture.hpp"

using namespace hefesto;
using namespace hefesto::plugin;
using namespace hefesto::plugin::test;

namespace {

constexpr const char* kLife = "[cap:plugin-api][req:Plugin lifecycle]";
constexpr const char* kBuiltin = "[cap:plugin-security-and-platforms][req:Built-in plugin table]";

/// What a fake plugin saw; one per fake entry.
struct Probe {
  hf_status init_status = HF_OK;
  bool submit_in_init = false;  // init submits a task holding the only worker, then a task queued behind it
  const hf_host_api* host = nullptr;
  int queued_runs = 0;  // written on the worker, read after the join (Tasks' mutex orders them)
  bool queued_saw_cancelled = false;
  std::uint64_t build_id = HF_API_BUILD_ID;
  int inits = 0;
  int shutdowns = 0;
  bool in_init_during_init = false;
  bool may_call_during_init = false;
  bool declares_command = false;
  bool declares_overlay = false;
  abi::PluginSlot* slot = nullptr;
};

Probe g_a;
Probe g_b;

// Holds a worker until the host cancels it (or stops answering).
hf_status holding_task(hf_ctx ctx, void* user, hf_task task) {
  const auto& p = *static_cast<const Probe*>(user);
  for (;;) {
    bool stop = false;
    if (p.host->task_cancelled(ctx, task, &stop) != HF_OK || stop) {
      return HF_E_CANCELLED;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

hf_status queued_task(hf_ctx ctx, void* user, hf_task task) {
  auto& p = *static_cast<Probe*>(user);
  ++p.queued_runs;
  bool cancelled = false;
  p.queued_saw_cancelled = p.host->task_cancelled(ctx, task, &cancelled) == HF_OK && cancelled;
  return HF_E_CANCELLED;
}

template <Probe* P>
hf_status probe_init(hf_ctx ctx, void* /*user*/) {
  ++P->inits;
  if (P->submit_in_init) {
    (void)P->host->submit_task(ctx, &holding_task, P, hf_str{"holds", 5});
    (void)P->host->submit_task(ctx, &queued_task, P, hf_str{"queued", 6});
  }
  P->slot = abi::slot_of(ctx);
  P->in_init_during_init = P->slot->in_init;
  P->may_call_during_init = abi::may_call_host(P->slot->state);
  P->declares_command = P->slot->declares(abi::ExtensionKind::command);
  P->declares_overlay = P->slot->declares(abi::ExtensionKind::overlay);
  return P->init_status;
}

template <Probe* P>
hf_status probe_shutdown(hf_ctx /*ctx*/, void* /*user*/) {
  ++P->shutdowns;
  return HF_OK;
}

template <Probe* P>
hf_status probe_entry(const hf_host_api* host, hf_plugin_api* out) {
  P->host = host;
  out->struct_size = sizeof(hf_plugin_api);
  out->api_major = HF_API_VERSION_MAJOR;
  out->api_minor = HF_API_VERSION_MINOR;
  out->build_id = P->build_id;
  out->user = P;
  out->init = &probe_init<P>;
  out->shutdown = &probe_shutdown<P>;
  return HF_OK;
}

/// Maps nothing: each "library" path answers the entry registered for it.
class FakeNativeLoader final : public NativeLoader {
 public:
  std::map<std::string, loader::EntryFunction> entries;  // library file name -> entry
  std::vector<platform::Path> opened;

  hefesto::diag::Outcome<LibraryHandle> open(const platform::Path& path) override {
    opened.push_back(path);
    return LibraryHandle{opened.size()};
  }
  hefesto::diag::Outcome<void*> symbol(LibraryHandle handle, std::string_view name) override {
    const auto found = entries.find(opened.at(handle.value - 1).filename().string());
    if (name != loader::kEntrySymbol || found == entries.end()) {
      return hefesto::diag::make("PLUGIN-LOAD-103", "no entry");
    }
    return reinterpret_cast<void*>(found->second);  // NOLINT: the dlsym convention
  }
  std::string platform() const override { return "linux-x86_64"; }
};

// A native plugin whose linux-x86_64 library is lib<prefix>.so with a valid
// ELF header (needing libc only).
void install_native(RuntimeFixture& f, FakeNativeLoader& native, std::string_view id, std::string_view prefix,
                    loader::EntryFunction entry, std::vector<std::pair<std::string, std::string>> deps = {}) {
  auto m = RuntimeFixture::plugin(id, "1.0.0", prefix, std::move(deps));
  m["platforms"] = {"linux-x86_64"};
  const std::string lib = "lib" + std::string{prefix} + ".so";
  m["entry"] = {{"linux-x86_64", "bin/linux-x86_64/" + lib}};
  f.install(kUserRoot, m);
  (void)f.files.write_atomic(kUserRoot / std::string{id} / "1.0.0" / "bin" / "linux-x86_64" / lib,
                             build_elf({{"libc.so.6"}}));
  native.entries[lib] = entry;
}

}  // namespace

TEST_CASE("Failing init does not block startup (through the C ABI)", kLife) {
  g_a = Probe{};
  g_b = Probe{};
  g_a.init_status = HF_E_INTERNAL;
  RuntimeFixture f;
  FakeNativeLoader native;
  install_native(f, native, "org.example.a", "aaa", &probe_entry<&g_a>);
  install_native(f, native, "org.example.b", "bbb", &probe_entry<&g_b>, {{"org.example.a", "*"}});
  auto runtime = f.make(RuntimeFixture::default_options(), &native);
  runtime->start();
  CHECK(runtime->state("org.example.a") == State::failed);
  CHECK(runtime->state("org.example.b") == State::verified);
  CHECK(g_b.inits == 0);
  const hefesto::diag::Diagnostic* skipped = f.find_code(registry::codes::kLoadDependentSkipped);
  REQUIRE(skipped != nullptr);
  CHECK(skipped->text.find("org.example.a") != std::string::npos);
  // After the failure the slot is not callable: no later host call succeeds.
  REQUIRE(g_a.slot != nullptr);
  CHECK_FALSE(abi::may_call_host(g_a.slot->state));
}

// Regression (PR #207's linux-asan leg): the tasks a failing init submitted
// were stopped only after the slot was marked failed, so a queued task was
// dropped without its run (leaking the plugin's `user`) and a running one
// could not see its cancellation (task_cancelled answered HF_E_STATE).
TEST_CASE("Tasks submitted by a failing init run once, cancelled, before the plugin is marked failed", kLife) {
  g_a = Probe{};
  g_a.init_status = HF_E_INTERNAL;
  g_a.submit_in_init = true;
  platform::ThreadPoolExecutor one_worker{1};
  RuntimeFixture f;
  f.tasks = &one_worker;
  FakeNativeLoader native;
  install_native(f, native, "org.example.a", "aaa", &probe_entry<&g_a>);
  auto runtime = f.make(RuntimeFixture::default_options(), &native);
  runtime->start();
  CHECK(runtime->state("org.example.a") == State::failed);
  CHECK(g_a.queued_runs == 1);
  CHECK(g_a.queued_saw_cancelled);
  CHECK(runtime->threads().tasks().running(*g_a.slot) == 0);
}

TEST_CASE("registrations are accepted only inside init; the slot carries the declared kinds", kLife) {
  g_a = Probe{};
  RuntimeFixture f;
  FakeNativeLoader native;
  install_native(f, native, "org.example.a", "aaa", &probe_entry<&g_a>);
  auto runtime = f.make(RuntimeFixture::default_options(), &native);
  runtime->start();
  REQUIRE(runtime->state("org.example.a") == State::active);
  CHECK(g_a.in_init_during_init);
  CHECK(g_a.may_call_during_init);
  CHECK(g_a.declares_command);
  CHECK_FALSE(g_a.declares_overlay);  // an overlay registration is HF_E_UNDECLARED (PLUGIN-REG-001)
  REQUIRE(g_a.slot != nullptr);
  CHECK_FALSE(g_a.slot->in_init);  // after init: a registration gets HF_E_STATE (PLUGIN-REG-003)
  CHECK(g_a.slot->runtime == runtime.get());
  CHECK(native.opened == std::vector<platform::Path>{kUserRoot / "org.example.a" / "1.0.0" / "bin" / "linux-x86_64" /
                                                    "libaaa.so"});
}

TEST_CASE("disable keeps the library mapped; enable re-runs init in the same process", kLife) {
  g_a = Probe{};
  RuntimeFixture f;
  FakeNativeLoader native;
  install_native(f, native, "org.example.a", "aaa", &probe_entry<&g_a>);
  auto runtime = f.make(RuntimeFixture::default_options(), &native);
  runtime->start();
  REQUIRE(runtime->disable("org.example.a").ok());
  CHECK(g_a.shutdowns == 1);
  REQUIRE(runtime->enable("org.example.a").ok());
  CHECK(g_a.inits == 2);
  CHECK(native.opened.size() == 1);  // mapped once, never closed
}

TEST_CASE("a plugin built from another provisional header is refused after its entry", kLife) {
  g_a = Probe{};
  g_a.build_id = HF_API_BUILD_ID ^ 0xFFULL;
  RuntimeFixture f;
  FakeNativeLoader native;
  install_native(f, native, "org.example.a", "aaa", &probe_entry<&g_a>);
  auto runtime = f.make(RuntimeFixture::default_options(), &native);
  runtime->start();
  CHECK(runtime->state("org.example.a") == State::failed);
  CHECK(g_a.inits == 0);  // no callback after hf_plugin_entry
  const hefesto::diag::Diagnostic* d = f.find_code("PLUGIN-LOAD-001");
  REQUIRE(d != nullptr);
  CHECK(d->text.find("provisional") != std::string::npos);
}

TEST_CASE("a missing entry symbol fails the plugin with PLUGIN-LOAD-103", kLife) {
  RuntimeFixture f;
  FakeNativeLoader native;
  install_native(f, native, "org.example.a", "aaa", &probe_entry<&g_a>);
  native.entries.clear();
  auto runtime = f.make(RuntimeFixture::default_options(), &native);
  runtime->start();
  CHECK(runtime->state("org.example.a") == State::failed);
  CHECK(f.has_code("PLUGIN-LOAD-103"));
}

TEST_CASE("built-ins load from the static table with trust hefesto, outside developer mode and in safe mode",
          kBuiltin) {
  g_a = Probe{};
  g_b = Probe{};
  RuntimeFixture f;
  f.builtin_abi = true;
  const std::string ma = RuntimeFixture::plugin("org.hefesto.alpha", "1.0.0", "alpha").dump();
  const std::string mb = RuntimeFixture::plugin("org.hefesto.beta", "1.0.0", "beta").dump();
  f.builtins = {{"alpha", ma, &probe_entry<&g_a>}, {"beta", mb, &probe_entry<&g_b>}};
  Options options;  // no developer mode, no --yes-permissions
  options.safe_mode = true;
  options.yes_permissions = std::vector<std::string>{};
  auto runtime = f.make(options);
  runtime->start();
  CHECK(runtime->state("org.hefesto.alpha") == State::active);
  CHECK(runtime->state("org.hefesto.beta") == State::active);
  CHECK(runtime->info("org.hefesto.alpha")->trust == registry::Trust::hefesto);
  CHECK(runtime->info("org.hefesto.alpha")->root == registry::RootKind::builtin);
  CHECK(g_a.inits == 1);
  CHECK(g_b.inits == 1);
}
