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

#include <map>
#include <string>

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

template <Probe* P>
hf_status probe_init(hf_ctx ctx, void* /*user*/) {
  ++P->inits;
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
hf_status probe_entry(const hf_host_api* /*host*/, hf_plugin_api* out) {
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
