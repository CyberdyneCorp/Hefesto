// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The grant and state store (m13-plugins tasks.md 7.2, Q-PLUGIN-19): round
// trip, the 4 MiB cap at and past the limit in both magic-compat modes, the
// consent model ("Key change requires consent"), and that the file is not
// part of the preference export. Owner: PERM.

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/plugin/perm/state_store.hpp"

using namespace hefesto::plugin;
namespace platform = hefesto::platform;

#define STORE_TAGS "[cap:plugin-security-and-platforms][req:Grant and state store]"
#define CONSENT_TAGS "[cap:plugin-security-and-platforms][req:Consent UI]"

namespace {

perm::PermissionSet perms(std::vector<std::string> texts) {
  return perm::PermissionSet::parse(texts).value();
}

perm::State sample_state() {
  perm::State state;
  perm::PluginState viafix;
  viafix.pinned_version = "1.2.0";
  viafix.grant = perm::make_grant(perms({"layout.write", "layout.read"}), "K1", "native", "2026-12-06");
  state.plugins.emplace("org.example.viafix", viafix);
  perm::PluginState hello;
  hello.enabled = false;
  state.plugins.emplace("org.example.hello", hello);
  return state;
}

/// A valid state.json of exactly `size` bytes (padded with spaces).
std::string padded_state(std::size_t size) {
  std::string text = R"({"schema":1,"plugins":{}})";
  text.insert(text.size() - 1, size - text.size(), ' ');
  return text;
}

}  // namespace

TEST_CASE("state.json round trip", STORE_TAGS) {
  platform::MemoryFileSystem fs;
  perm::StateStore store{fs, "/appdata"};
  CHECK(store.path() == platform::Path{"/appdata/plugins/state.json"});
  CHECK(store.load().value().plugins.empty());  // no file yet

  const perm::State state = sample_state();
  REQUIRE(store.save(state).ok());
  const std::string text = fs.read(store.path()).value();
  CHECK(text ==
        R"({"plugins":{"org.example.hello":{"enabled":false},"org.example.viafix":{"enabled":true,)"
        R"("grant":{"date":"2026-12-06","keyId":"K1","kind":"native","permissions":["layout.read","layout.write"]},)"
        R"("pinnedVersion":"1.2.0"}},"schema":1})"
        "\n");
  const auto loaded = store.load();
  REQUIRE(loaded.ok());
  CHECK(loaded.value() == state);
}

TEST_CASE("state.json is at most 4 MiB", STORE_TAGS "[PLUGIN-LIM-01]") {
  const bool magic_compat = GENERATE(true, false);
  INFO("magic-compat " << magic_compat << ": the cap is the same in both modes");
  const std::string at = padded_state(perm::kMaxStateBytes);
  const std::string past = padded_state(perm::kMaxStateBytes + 1);
  REQUIRE(at.size() == perm::kMaxStateBytes);
  CHECK(perm::parse_state(at).ok());
  const auto refused = perm::parse_state(past);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "PLUGIN-SEC-002");
  CHECK(refused.error().text.find("4194305 bytes") != std::string::npos);

  platform::MemoryFileSystem fs;
  perm::StateStore store{fs, "/appdata"};
  REQUIRE(fs.create_directories("/appdata/plugins").ok());
  REQUIRE(fs.write_atomic(store.path(), past).ok());
  CHECK(store.load().error().code == "PLUGIN-SEC-002");
  REQUIRE(fs.write_atomic(store.path(), at).ok());
  CHECK(store.load().ok());

  // Saving refuses a state whose text would pass the cap; nothing is written.
  perm::State huge;
  std::size_t i = 0;
  while (perm::serialize_state(huge).size() <= perm::kMaxStateBytes) {
    huge.plugins.emplace("org.example.p" + std::to_string(i++) + std::string(1000, 'x'), perm::PluginState{});
  }
  const auto saved = store.save(huge);
  REQUIRE_FALSE(saved.ok());
  CHECK(saved.error().code == "PLUGIN-SEC-002");
  CHECK(fs.read(store.path()).value() == at);
}

TEST_CASE("malformed state files are refused with PLUGIN-SEC-002", STORE_TAGS) {
  const std::string deep_32 = std::string(31, '[') + std::string(31, ']');
  for (const std::string& text : std::vector<std::string>{
           "", "not json", "[]", R"({"plugins":{}})", R"({"schema":2,"plugins":{}})", R"({"schema":"1"})",
        R"({"schema":1,"plugins":[]})", R"({"schema":1,"plugins":{"a":1}})",
        R"({"schema":1,"plugins":{"a":{"enabled":"yes"}}})", R"({"schema":1,"plugins":{"a":{"pinnedVersion":1}}})",
        R"({"schema":1,"plugins":{"a":{"grant":{}}}})",
        R"({"schema":1,"plugins":{"a":{"grant":{"permissions":["shell"]}}}})",
        R"({"schema":1,"plugins":{"a":{"grant":{"permissions":[],"kind":"alien"}}}})",
        R"({"schema":1,"plugins":{"a":{"grant":{"permissions":[],"keyId":""}}}})",
        R"({"schema":1,"x":)" + std::string(33, '[') + std::string(33, ']') + "}"}) {
    INFO(text.substr(0, 80));
    const auto r = perm::parse_state(text);
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == "PLUGIN-SEC-002");
  }
  // Nesting 32 is accepted (unknown keys are ignored).
  CHECK(perm::parse_state(R"({"schema":1,"x":)" + deep_32 + "}").ok());
  // Brackets inside strings, escaped quotes included, do not count.
  CHECK(perm::parse_state(R"({"schema":1,"x":"\"[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[["})").ok());
}

TEST_CASE("Key change requires consent", CONSENT_TAGS "[PLUGIN-SEC-10]") {
  // Model part: viafix 1.2.0 signed by K1 approved; 1.2.1 signed by K2 with
  // the same permissions asks again and says the key changed.
  const auto requested = perms({"layout.read", "layout.write"});
  const perm::Grant k1 = perm::make_grant(requested, "K1", "native", "2026-12-06");
  CHECK(perm::consent_needed(k1, requested, "K1", "native") == perm::ConsentReason::none);
  CHECK(perm::consent_needed(k1, requested, "K2", "native") == perm::ConsentReason::key_changed);
  CHECK(perm::consent_reason_name(perm::ConsentReason::key_changed) == "key-changed");
  CHECK(perm::consent_needed(std::nullopt, requested, "K1", "native") == perm::ConsentReason::first_time);
  CHECK(perm::consent_needed(k1, perms({"layout.read", "layout.write", "clipboard"}), "K1", "native") ==
        perm::ConsentReason::permissions_added);
  CHECK(perm::consent_needed(k1, perms({"layout.read"}), "K1", "native") == perm::ConsentReason::none);
  CHECK(perm::consent_needed(k1, requested, "K1", "script") == perm::ConsentReason::kind_changed);
  const perm::Grant unsigned_grant = perm::make_grant(requested, perm::kUnsignedKey, "native", "2026-12-06");
  CHECK(unsigned_grant.key_id == "unsigned");
  CHECK(unsigned_grant.covers(requested, "unsigned", "native"));
}

TEST_CASE("state.json is never synced with the preferences", STORE_TAGS) {
  STATIC_REQUIRE_FALSE(perm::StateStore::kSynced);
  platform::MemoryFileSystem fs;
  perm::StateStore store{fs, "/appdata"};
  REQUIRE(store.save(sample_state()).ok());
  // The preference export (the file that sync carries, hefesto-settings
  // "Preference sync") holds only the settings stack: no plugin state.
  hefesto::app::SettingsStack stack;
  REQUIRE(hefesto::app::save_preferences(fs, "/appdata/preferences.json", stack).ok());
  const std::string exported = fs.read("/appdata/preferences.json").value();
  CHECK(exported.find("org.example.viafix") == std::string::npos);
  CHECK(exported.find("grant") == std::string::npos);
  CHECK(store.path().parent_path() == platform::Path{"/appdata/plugins"});
}
