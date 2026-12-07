// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// API negotiation (m13-plugins tasks.md 3.3): the manifest check with the
// exact PLUGIN-LOAD-001 text, the provisional build-id check, PLUGIN-LOAD-002
// and PLUGIN-LOAD-003, and that no plugin callback runs after a refusal.
// Owner: ABI.

#include <string>

#include <catch2/catch_test_macros.hpp>

#include "abi/test_slot.hpp"
#include "hefesto/plugin/abi/negotiate.hpp"
#include "hefesto/plugin/abi/struct_reader.hpp"

using namespace hefesto::plugin;

#define VERSION_TAGS "[cap:plugin-api][req:API versioning]"
#define PROVISIONAL_TAGS "[cap:plugin-api][req:Provisional API before Desktop 1.0]"
#define ABI_TAGS "[cap:plugin-api][req:Stable C ABI]"

namespace {

abi::HostVersion host_at(std::uint32_t major, std::uint32_t minor) {
  abi::HostVersion host;
  host.major = major;
  host.minor = minor;
  host.supported = {{major, minor}};
  host.provisional = false;
  return host;
}

hf_plugin_api good_plugin_api(std::uint64_t build_id) {
  hf_plugin_api api{};
  api.struct_size = sizeof(hf_plugin_api);
  api.api_major = HF_API_VERSION_MAJOR;
  api.api_minor = HF_API_VERSION_MINOR;
  api.build_id = build_id;
  return api;
}

// A fake native plugin, in process: counts the callbacks the host makes.
struct FakePlugin {
  static inline int init_calls = 0;
  static inline std::uint64_t build_id = 0;
  static inline std::uint32_t struct_size = sizeof(hf_plugin_api);

  static hf_status init(hf_ctx /*ctx*/, void* /*user*/) {
    ++init_calls;
    return HF_OK;
  }
  static hf_status entry(const hf_host_api* host, hf_plugin_api* out) {
    if (host == nullptr || out == nullptr) {
      return HF_E_INVALID_ARG;
    }
    *out = hf_plugin_api{};
    out->struct_size = struct_size;
    out->api_major = HF_API_VERSION_MAJOR;
    out->api_minor = HF_API_VERSION_MINOR;
    out->build_id = build_id;
    out->init = &init;
    return HF_OK;
  }
};

/// The loader's protocol around negotiation: entry, read within
/// struct_size, negotiate, and init only when accepted.
hefesto::diag::Status load(abi::PluginSlot& slot, hf_plugin_entry_fn entry, const abi::HostVersion& host) {
  const hf_host_api& table = abi::make_host_table(slot, host);
  hf_plugin_api raw{};
  const hf_status status = entry(&table, &raw);
  const auto out = abi::read_struct<hf_plugin_api>(&raw).value_or(hf_plugin_api{});
  auto accepted = abi::negotiate(abi::ManifestApi{1, 0}, status, out, host);
  if (accepted) {
    slot.plugin_api = out;
    (void)out.init(slot.ctx(), out.user);
  }
  return accepted;
}

}  // namespace

TEST_CASE("Minor too new", VERSION_TAGS) {
  const auto r = abi::check_manifest_api(abi::ManifestApi{2, 5}, host_at(2, 3));
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "PLUGIN-LOAD-001");
  CHECK(r.error().text == "plugin requires API 2.5 or later; this Hefesto provides 2.3");
}

TEST_CASE("Previous major still supported", VERSION_TAGS) {
  abi::HostVersion host = host_at(3, 0);
  host.supported = {{3, 0}, {2, 7}};
  CHECK(abi::check_manifest_api(abi::ManifestApi{2, 4}, host).ok());
  CHECK(abi::check_manifest_api(abi::ManifestApi{2, 7}, host).ok());
  CHECK_FALSE(abi::check_manifest_api(abi::ManifestApi{2, 8}, host).ok());
  const auto old = abi::check_manifest_api(abi::ManifestApi{1, 0}, host);
  REQUIRE_FALSE(old.ok());
  CHECK(old.error().text == "plugin requires API 1.0 or later; this Hefesto does not support API major 1 "
                            "(it provides 3.0, 2.7)");
}

TEST_CASE("this host supports exactly API 1.0", VERSION_TAGS) {
  const auto host = abi::HostVersion::current();
  CHECK(host.major == 1);
  CHECK(host.minor == 0);
  CHECK(abi::check_manifest_api(abi::ManifestApi{1, 0}, host).ok());
  CHECK(abi::check_manifest_api(abi::ManifestApi{1, 1}, host).error().text ==
        "plugin requires API 1.1 or later; this Hefesto provides 1.0");
}

TEST_CASE("Plugin built from another provisional header", PROVISIONAL_TAGS "[PLUGIN-PROV-01]") {
  abi::HostVersion host = host_at(1, 0);
  host.provisional = true;
  host.build_id = 0x1a2b3c4d5e6f7081ULL;

  const auto direct = abi::check_plugin_api(HF_OK, good_plugin_api(0x99aabbccddeeff00ULL), host);
  REQUIRE_FALSE(direct.ok());
  CHECK(direct.error().code == "PLUGIN-LOAD-001");
  CHECK(direct.error().text.find("0x1a2b3c4d5e6f7081") != std::string::npos);
  CHECK(direct.error().text.find("0x99aabbccddeeff00") != std::string::npos);
  CHECK(direct.error().text.find("provisional") != std::string::npos);

  // Through the load protocol: no callback after hf_plugin_entry.
  FakePlugin::init_calls = 0;
  FakePlugin::build_id = 0x99aabbccddeeff00ULL;
  FakePlugin::struct_size = sizeof(hf_plugin_api);
  test::TestSlot slot;
  CHECK_FALSE(load(*slot, &FakePlugin::entry, host).ok());
  CHECK(FakePlugin::init_calls == 0);

  FakePlugin::build_id = host.build_id;
  CHECK(load(*slot, &FakePlugin::entry, host).ok());
  CHECK(FakePlugin::init_calls == 1);
}

TEST_CASE("a non-provisional host ignores the build id", PROVISIONAL_TAGS) {
  CHECK(abi::check_plugin_api(HF_OK, good_plugin_api(12345), host_at(1, 0)).ok());
}

TEST_CASE("this build is provisional with the generated build id", PROVISIONAL_TAGS) {
  STATIC_REQUIRE(HF_API_PROVISIONAL == 1);
  const auto host = abi::HostVersion::current();
  CHECK(host.provisional);
  CHECK(host.build_id == HF_API_BUILD_ID);
  CHECK(host.build_id != 0);
  CHECK(abi::check_plugin_api(HF_OK, good_plugin_api(HF_API_BUILD_ID), host).ok());
  CHECK(abi::format_build_id(0x1a2b3c4d5e6f7081ULL) == "0x1a2b3c4d5e6f7081");
  CHECK(abi::format_build_id(1) == "0x0000000000000001");
}

TEST_CASE("a short hf_plugin_api is refused with PLUGIN-LOAD-003", ABI_TAGS) {
  hf_plugin_api api = good_plugin_api(HF_API_BUILD_ID);
  api.struct_size = HF_PLUGIN_API_SIZE_1_0 - 8;
  const auto r = abi::check_plugin_api(HF_OK, api, abi::HostVersion::current());
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "PLUGIN-LOAD-003");
  CHECK(r.error().text == "hf_plugin_api.struct_size is 48 bytes; API 1.0 needs at least 56");

  FakePlugin::init_calls = 0;
  FakePlugin::build_id = HF_API_BUILD_ID;
  FakePlugin::struct_size = 40;
  test::TestSlot slot;
  const auto loaded = load(*slot, &FakePlugin::entry, abi::HostVersion::current());
  REQUIRE_FALSE(loaded.ok());
  CHECK(loaded.error().code == "PLUGIN-LOAD-003");
  CHECK(FakePlugin::init_calls == 0);
  FakePlugin::struct_size = sizeof(hf_plugin_api);
}

TEST_CASE("an error from hf_plugin_entry is PLUGIN-LOAD-002", ABI_TAGS) {
  const auto r = abi::check_plugin_api(HF_E_INTERNAL, good_plugin_api(HF_API_BUILD_ID), abi::HostVersion::current());
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "PLUGIN-LOAD-002");
  CHECK(r.error().text == "hf_plugin_entry returned status -2");
}

TEST_CASE("negotiate checks the manifest before the plugin's table", VERSION_TAGS) {
  const auto r = abi::negotiate(abi::ManifestApi{1, 9}, HF_E_INTERNAL, hf_plugin_api{}, abi::HostVersion::current());
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "PLUGIN-LOAD-001");
}
