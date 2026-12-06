// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Permissions and require() (m13-plugins tasks.md 7.1): the full table,
// network:<host> rules, the optional marker, "Missing permission" through an
// in-process fake native plugin, and no inheritance through dependencies.
// Owner: PERM.

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "abi/test_slot.hpp"
#include "hefesto/plugin/perm/command_class.hpp"
#include "hefesto/plugin/perm/permission.hpp"
#include "hefesto/plugin/perm/require.hpp"

using namespace hefesto::plugin;

#define PERM_TAGS "[cap:plugin-security-and-platforms][req:Permissions]"
#define TRUST_TAGS "[cap:plugin-security-and-platforms][req:Trust model]"

TEST_CASE("every permission of the table parses and prints back", PERM_TAGS) {
  const std::vector<std::string> table{
      "layout.read",        "layout.write",       "project.read",          "project.write",
      "files.read:user-picked", "files.read:plugin-data", "files.write:user-picked", "files.write:plugin-data",
      "simulation.read",    "simulation.run",     "pdk.read",              "pdk.adapter",
      "ui.panel",           "ui.overlay",         "network:api.example.org", "process.exec",
      "clipboard",          "process.exec?"};
  for (const auto& text : table) {
    INFO(text);
    const auto p = perm::Permission::parse(text);
    REQUIRE(p.ok());
    CHECK(p.value().text() == text);
  }
  const auto set = perm::PermissionSet::parse(table);
  REQUIRE(set.ok());
  CHECK(set.value().covers(perm::Kind::clipboard));
  CHECK(set.value().covers_host("api.example.org"));
  CHECK(perm::PermissionSet::all_fixed().size() == 16);
}

TEST_CASE("malformed permissions are refused with PLUGIN-SEC-006", PERM_TAGS) {
  for (const std::string& text : std::vector<std::string>{
           "layout", "layout.read ", "Layout.read", "files.read", "files.read:anywhere", "layout.read?", "network:",
        "network:*.example.org", "network:API.example.org", "network:-a.example.org", "network:a-.example.org",
        "network:a..b", "network:example.org.", "network:a_b.org", "network:https://a.org", "process.exec??",
        std::string{"network:"} + std::string(64, 'a') + ".org", ""}) {
    INFO(text);
    const auto p = perm::Permission::parse(text);
    REQUIRE_FALSE(p.ok());
    CHECK(p.error().code == "PLUGIN-SEC-006");
  }
  CHECK(perm::valid_network_host(std::string(63, 'a') + ".org"));
  std::string long_host;
  while (long_host.size() < 260) {
    long_host += "abcdefghi.";
  }
  CHECK_FALSE(perm::valid_network_host(long_host + "org"));  // > 253 bytes
  CHECK(perm::valid_network_host(long_host.substr(0, 250) + "org"));  // exactly 253
  CHECK(perm::valid_network_host("localhost"));
  CHECK(perm::valid_network_host("1.2.3.4"));
}

TEST_CASE("Network host not granted", PERM_TAGS "[PLUGIN-SEC-09]") {
  // The model part: the grant names exactly one host (the request itself is
  // CATALOG's http_request, round 4).
  const auto set = perm::PermissionSet::parse(std::vector<std::string>{"network:api.example.org"});
  REQUIRE(set.ok());
  CHECK(set.value().covers_host("api.example.org"));
  CHECK_FALSE(set.value().covers_host("evil.example.net"));
  CHECK_FALSE(set.value().covers_host("sub.api.example.org"));
  CHECK_FALSE(set.value().covers(perm::Kind::network));
}

TEST_CASE("process.exec? is optional and dropped on iPadOS", PERM_TAGS) {
  const auto set = perm::PermissionSet::parse(std::vector<std::string>{"process.exec?", "layout.read"}).value();
  CHECK(set.covers(perm::Kind::process_exec));
  const auto ipad = set.for_platform("ipados-arm64");
  CHECK_FALSE(ipad.covers(perm::Kind::process_exec));
  CHECK(ipad.covers(perm::Kind::layout_read));
  CHECK(set.for_platform("macos-arm64") == set);
  CHECK(set.sorted_texts() == std::vector<std::string>{"layout.read", "process.exec?"});
}

namespace {

// An in-process fake native plugin whose init takes a snapshot.
struct SnapshotPlugin {
  static inline const hf_host_api* host = nullptr;
  static inline hf_status status = HF_OK;
  static hf_status init(hf_ctx ctx, void* /*user*/) {
    hf_snapshot snapshot = nullptr;
    status = host->snapshot_open(ctx, &snapshot);
    return status;
  }
  static hf_status entry(const hf_host_api* h, hf_plugin_api* out) {
    host = h;
    *out = hf_plugin_api{};
    out->struct_size = sizeof(hf_plugin_api);
    out->build_id = HF_API_BUILD_ID;
    out->init = &init;
    return HF_OK;
  }
};

hf_status run_init(test::TestSlot& slot) {
  hf_plugin_api api{};
  REQUIRE(SnapshotPlugin::entry(&slot.host(), &api) == HF_OK);
  slot->plugin_api = api;
  return api.init(slot.ctx(), api.user);
}

}  // namespace

TEST_CASE("Missing permission", PERM_TAGS "[PLUGIN-SEC-07]") {
  // Native variant (the script variant is round 2): a plugin granted nothing
  // calls a layout.read host function.
  test::TestSlot slot;
  CHECK(run_init(slot) == HF_E_PERMISSION);
  REQUIRE(slot.count("PLUGIN-SEC-001") == 1);
  const auto& text = slot.seen->front().diagnostic.text;
  CHECK(text.find("org.example.viafix") != std::string::npos);
  CHECK(text.find("snapshot_open") != std::string::npos);
  CHECK(text.find("layout.read") != std::string::npos);

  // The spec's command form: granted only layout.read, `paint m1` needs
  // layout.write and is refused before it runs.
  slot->granted.add(perm::Permission{perm::Kind::layout_read, {}, false});
  hefesto::cmd::Invocation paint;
  paint.name = "paint";
  paint.args = {"m1"};
  const auto admitted = perm::admit(*slot, paint, "/work/chip");
  REQUIRE_FALSE(admitted.ok());
  CHECK(admitted.error().code == "PLUGIN-SEC-001");
  CHECK(admitted.error().text.find("layout.write") != std::string::npos);
  CHECK(admitted.error().text.find("paint") != std::string::npos);

  // Granted: the check passes and the (unimplemented) function answers.
  slot.seen->clear();
  CHECK(run_init(slot) != HF_E_PERMISSION);
  CHECK(slot.count("PLUGIN-SEC-001") == 0);
}

TEST_CASE("permissions are not inherited through dependencies", PERM_TAGS) {
  // viafix depends on geomlib; only geomlib holds layout.read.
  test::TestSlot geomlib{true, "org.example.geomlib", "geomlib"};
  geomlib->granted.add(perm::Permission{perm::Kind::layout_read, {}, false});
  test::TestSlot viafix;
  CHECK(perm::require(*geomlib, perm::Kind::layout_read, "snapshot_open").ok());
  const auto refused = perm::require(*viafix, perm::Kind::layout_read, "snapshot_open");
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().text == "plugin org.example.viafix: snapshot_open needs permission layout.read");
  CHECK(run_init(viafix) == HF_E_PERMISSION);
  CHECK(run_init(geomlib) != HF_E_PERMISSION);
}

TEST_CASE("Disclosure for native plugins: the host checks every call but claims no containment",
          TRUST_TAGS) {
  // Model part of the trust model: a native plugin's host calls are checked
  // against its grants (require at every trampoline); built-in plugins are
  // app code. The consent text itself is SHELL's (round 4).
  test::TestSlot slot;
  for (std::uint32_t i = 0; i < HF_FN_COUNT_1_0; ++i) {
    const auto permission = abi::host_function_permission(i);
    if (permission) {
      INFO(abi::host_function_name(i));
      CHECK(*permission == perm::Kind::layout_read);
    }
  }
  CHECK(run_init(slot) == HF_E_PERMISSION);
}
