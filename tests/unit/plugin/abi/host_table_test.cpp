// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The per-plugin host table (m13-plugins tasks.md 3.2): trampolines,
// release routing by allocator side, has_fn and host_version, the state
// check, an implementation that throws, and the permission check at entry.
// Owner: ABI.

#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "abi/test_slot.hpp"
#include "hefesto/version.hpp"

using namespace hefesto::plugin;

#define ABI_TAGS "[cap:plugin-api][req:Stable C ABI]"
#define VERSION_TAGS "[cap:plugin-api][req:API versioning]"

TEST_CASE("host buffers are released through the host, once", ABI_TAGS) {
  test::TestSlot slot;
  int freed = 0;
  static int dummy = 0;
  slot->allocations.adopt(&dummy, [&freed] { ++freed; });
  CHECK(slot->allocations.live() == 1);
  CHECK(slot.host().release(slot.ctx(), &dummy) == HF_OK);
  CHECK(freed == 1);
  CHECK(slot.host().release(slot.ctx(), &dummy) == HF_E_INVALID_ARG);  // already released
  int foreign = 0;
  CHECK(slot.host().release(slot.ctx(), &foreign) == HF_E_INVALID_ARG);  // never given
  CHECK(slot.host().release(slot.ctx(), nullptr) == HF_OK);
  CHECK(freed == 1);
}

TEST_CASE("buffers the host still holds are freed when the slot goes", ABI_TAGS) {
  int freed = 0;
  {
    test::TestSlot slot;
    static int a = 0;
    static int b = 0;
    slot->allocations.adopt(&a, [&freed] { ++freed; });
    slot->allocations.adopt(&b, [&freed] { ++freed; });
  }
  CHECK(freed == 2);
}

namespace {
struct ReleasingPlugin {
  static inline void* released = nullptr;
  static inline void* user = nullptr;
  static hf_status release(void* u, void* ptr) {
    user = u;
    released = ptr;
    return HF_OK;
  }
};
}  // namespace

TEST_CASE("plugin buffers go back through the plugin's release", ABI_TAGS) {
  using Plugin = ReleasingPlugin;
  test::TestSlot slot;
  int token = 0;
  int user = 0;
  slot->plugin_api.user = &user;
  abi::release_plugin_buffer(*slot, &token);  // no release callback yet: no-op
  CHECK(Plugin::released == nullptr);
  slot->plugin_api.release = &Plugin::release;
  abi::release_plugin_buffer(*slot, nullptr);
  CHECK(Plugin::released == nullptr);
  abi::release_plugin_buffer(*slot, &token);
  CHECK(Plugin::released == &token);
  CHECK(Plugin::user == &user);
}

TEST_CASE("has_fn answers which functions are implemented; host_version the API", VERSION_TAGS) {
  test::TestSlot slot;
  bool has = false;
  CHECK(slot.host().has_fn(slot.ctx(), HF_FN_RELEASE, &has) == HF_OK);
  CHECK(has);
  CHECK(slot.host().has_fn(slot.ctx(), HF_FN_EMIT_DIAGNOSTIC, &has) == HF_OK);
  CHECK(has);
  CHECK(slot.host().has_fn(slot.ctx(), HF_FN_COUNT_1_0, &has) == HF_OK);
  CHECK_FALSE(has);
  CHECK(slot.host().has_fn(slot.ctx(), HF_FN_RELEASE, nullptr) == HF_E_INVALID_ARG);

  std::uint32_t major = 0;
  std::uint32_t minor = 9;
  hf_str product{};
  CHECK(slot.host().host_version(slot.ctx(), &major, &minor, &product) == HF_OK);
  CHECK(major == 1);
  CHECK(minor == 0);
  CHECK(std::string(product.data, product.len) == hefesto::kVersion);
}

TEST_CASE("a plugin that is not loaded gets HF_E_STATE", ABI_TAGS) {
  test::TestSlot slot;
  for (const auto state : {abi::SlotState::discovered, abi::SlotState::failed, abi::SlotState::disabled,
                           abi::SlotState::unloaded}) {
    INFO(abi::state_name(state));
    slot->state = state;
    bool has = false;
    CHECK(slot.host().has_fn(slot.ctx(), HF_FN_RELEASE, &has) == HF_E_STATE);
  }
  slot->state = abi::SlotState::loaded;
  bool has = false;
  CHECK(slot.host().has_fn(slot.ctx(), HF_FN_RELEASE, &has) == HF_OK);
}

TEST_CASE("an implementation that throws becomes HF_E_INTERNAL", ABI_TAGS) {
  test::TestSlot slot;
  slot->functions.set<HF_FN_ISTREAM_SIZE>(
      [](hf_ctx, hf_istream, std::uint64_t*) -> hf_status { throw std::runtime_error("boom"); });
  std::uint64_t size = 0;
  CHECK(slot.host().istream_size(slot.ctx(), nullptr, &size) == HF_E_INTERNAL);
  CHECK(slot.count("CMD-INTERNAL-001") == 1);
}

TEST_CASE("host function names and permissions follow plugin.h", ABI_TAGS) {
  CHECK(abi::host_function_name(HF_FN_RUN_COMMAND) == "run_command");
  CHECK(abi::host_function_name(HF_FN_OSTREAM_WRITE) == "ostream_write");
  CHECK(abi::host_function_name(HF_FN_COUNT_1_0).empty());
  CHECK(abi::host_function_permission(HF_FN_SNAPSHOT_OPEN) == perm::Kind::layout_read);
  CHECK(abi::host_function_permission(HF_FN_PAINT_ITER_NEXT) == perm::Kind::layout_read);
  CHECK_FALSE(abi::host_function_permission(HF_FN_RUN_COMMAND).has_value());  // by command class
  CHECK_FALSE(abi::host_function_permission(HF_FN_RELEASE).has_value());
}

TEST_CASE("extension kinds and states have their spec names", ABI_TAGS) {
  CHECK(abi::extension_kind_id(abi::ExtensionKind::pdk_adapter) == "pdk-adapter");
  CHECK(abi::parse_extension_kind("overlay") == abi::ExtensionKind::overlay);
  CHECK_FALSE(abi::parse_extension_kind("Overlay").has_value());
  CHECK(abi::state_name(abi::SlotState::initialized) == "initialized");
}
