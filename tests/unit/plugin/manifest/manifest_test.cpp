// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin.json validation (m13-plugins tasks 5.1 and 5.3): every key rule of
// "Manifest format", the scenarios "Bad prefix", "Future schema" and
// "Duplicate manifest key", and the manifest caps of "Plugin input limits"
// at and one past each cap. The reader has no compat setting: every cap is
// checked under both magic-compat values to pin that it does not depend on
// one. Owner: MANIFEST.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

#include "hefesto/plugin/manifest/codes.hpp"
#include "hefesto/plugin/manifest/manifest.hpp"
#include "manifest/manifest_fixture.hpp"

using namespace hefesto;
using namespace hefesto::plugin::manifest;
using hefesto::plugin::test::kSpecExample;
using hefesto::plugin::test::minimal_manifest;
using Json = nlohmann::ordered_json;

namespace {

constexpr const char* kFormat = "[cap:plugin-packaging-and-distribution][req:Manifest format]";
constexpr const char* kLimits = "[cap:plugin-api][req:Plugin input limits]";

hefesto::diag::Outcome<ParsedManifest> parse(const Json& j, const ParseContext& ctx = {}) {
  return parse_manifest(j.dump(), Limits{}, ctx);
}

// The refusal names `key` with PLUGIN-MAN-002.
void check_refused(const hefesto::diag::Outcome<ParsedManifest>& r, std::string_view key) {
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == codes::kManifestInvalid);
  CHECK(r.error().text.find("`" + std::string{key} + "`") != std::string::npos);
}

void check_json_refused(const Json& j, std::string_view key) {
  INFO(j.dump());
  check_refused(parse(j), key);
}

std::string repeat(std::string_view unit, std::size_t n) {
  std::string s;
  for (std::size_t i = 0; i < n; ++i) {
    s += unit;
  }
  return s;
}

}  // namespace

TEST_CASE("the spec example manifest is read with every key", kFormat) {
  const auto r = parse_manifest(kSpecExample);
  REQUIRE(r.ok());
  const Manifest& m = r.value().manifest;
  CHECK(m.schema == 1);
  CHECK(m.id == "org.example.viafix");
  CHECK(m.name == "Via Fixer");
  CHECK(m.version.to_string() == "1.2.0");
  CHECK(m.prefix == "viafix");
  CHECK(m.kind == Kind::native);
  CHECK(m.api.major == 1);
  CHECK(m.api.minor_min == 2);
  CHECK(m.hefesto_text == "^1.4.0");
  CHECK(m.hefesto.contains(*SemVer::parse("1.5.0")));
  CHECK(m.platforms == std::vector<std::string>{"linux-x86_64", "macos-arm64"});
  CHECK(m.native_entry.at("macos-arm64") == "bin/macos-arm64/libviafix.dylib");
  CHECK(m.provides_point("check"));
  CHECK_FALSE(m.provides_point("overlay"));
  CHECK(m.permissions.size() == 3);
  REQUIRE(m.dependencies.size() == 1);
  CHECK(m.dependencies[0].id == "org.example.geomkit");
  CHECK(m.dependencies[0].range.contains(*SemVer::parse("2.3.1")));
  CHECK(m.license == "Apache-2.0");
  CHECK(m.authors == std::vector<std::string>{"Example Corp"});
  CHECK(m.homepage == "https://example.org/viafix");
  CHECK(r.value().warnings.empty());
}

TEST_CASE("optional keys take their defaults", kFormat) {
  const auto r = parse(minimal_manifest());
  REQUIRE(r.ok());
  const Manifest& m = r.value().manifest;
  CHECK(m.hefesto_text == "*");
  CHECK(m.hefesto.contains(*SemVer::parse("0.1.0")));
  CHECK(m.dependencies.empty());
  CHECK(m.authors.empty());
  CHECK(m.homepage.empty());
  CHECK(m.description.empty());
}

TEST_CASE("Bad prefix", kFormat) {
  auto j = minimal_manifest();
  j["prefix"] = "Via-Fix";
  check_json_refused(j, "prefix");
}

TEST_CASE("Future schema", kFormat) {
  auto j = minimal_manifest();
  j["schema"] = 2;
  const auto r = parse(j);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == codes::kManifestSchema);
  CHECK(r.error().text == "plugin manifest schema 2 requires a newer Hefesto");
}

TEST_CASE("a prefix equal to a built-in command or Tcl namespace is refused (PLUGIN-CMD-04)",
          "[cap:plugin-api][req:Plugin commands in the command API]") {
  const ParseContext ctx{[](std::string_view name) { return name == "box" || name == "paint"; }};
  for (const std::string_view prefix : {"magic", "hefesto", "tcl", "ns", "oo", "box", "paint"}) {
    INFO(prefix);
    auto j = minimal_manifest();
    j["prefix"] = prefix;
    check_refused(parse(j, ctx), "prefix");
  }
  auto j = minimal_manifest();
  j["prefix"] = "viafix";
  CHECK(parse(j, ctx).ok());
}

TEST_CASE("each required key is required", kFormat) {
  for (const std::string_view key :
       {"schema", "id", "name", "version", "prefix", "kind", "api", "entry", "provides", "permissions", "license"}) {
    auto j = minimal_manifest();
    j.erase(std::string{key});
    check_json_refused(j, key);
  }
  auto native = minimal_manifest();
  native.erase("platforms");
  check_json_refused(native, "platforms");
}

TEST_CASE("key rule: schema is a positive integer", kFormat) {
  for (const Json& bad : {Json(0), Json(-1), Json("1"), Json(1.5)}) {
    auto j = minimal_manifest();
    j["schema"] = bad;
    check_json_refused(j, "schema");
  }
}

TEST_CASE("key rule: id is reverse-DNS of at most 128 characters", kFormat) {
  for (const std::string_view bad : {"example", "org.example", "Org.example.x", "org..example.x", "org.example.x.",
                                     "1org.example.x", "org.exa_mple.x", "org.example.x/y"}) {
    auto j = minimal_manifest();
    j["id"] = bad;
    check_json_refused(j, "id");
  }
  auto j = minimal_manifest();
  const std::string head = "org.example.";
  j["id"] = head + std::string(128 - head.size(), 'a');  // at the cap
  CHECK(parse(j).ok());
  j["id"] = head + std::string(129 - head.size(), 'a');  // one past
  check_json_refused(j, "id");
}

TEST_CASE("key rule: name has 1 to 64 characters", kFormat) {
  auto j = minimal_manifest();
  j["name"] = repeat("é", 64);  // 64 characters, 128 bytes
  CHECK(parse(j).ok());
  j["name"] = repeat("é", 65);
  check_json_refused(j, "name");
  j["name"] = "";
  check_json_refused(j, "name");
  j["name"] = 3;
  check_json_refused(j, "name");
}

TEST_CASE("key rule: version is SemVer 2.0.0", kFormat) {
  for (const std::string_view bad : {"1.0", "v1.0.0", "1.0.0-", "01.0.0"}) {
    auto j = minimal_manifest();
    j["version"] = bad;
    check_json_refused(j, "version");
  }
  auto j = minimal_manifest();
  j["version"] = "1.0.0-rc.1+build.5";
  CHECK(parse(j).ok());
}

TEST_CASE("key rule: prefix matches ^[a-z][a-z0-9_]{1,31}$", kFormat) {
  for (const std::string_view bad : {"a", "1abc", "_abc", "ab-c", "abC", "abcdefghijabcdefghijabcdefghijabc"}) {
    auto j = minimal_manifest();
    j["prefix"] = bad;
    check_json_refused(j, "prefix");
  }
  for (const std::string_view good : {"ab", "a_1", "abcdefghijabcdefghijabcdefghijab"}) {
    auto j = minimal_manifest();
    j["prefix"] = good;
    CHECK(parse(j).ok());
  }
}

TEST_CASE("key rule: kind is native or script", kFormat) {
  auto j = minimal_manifest();
  j["kind"] = "wasm";
  check_json_refused(j, "kind");
}

TEST_CASE("key rule: api is {major, minorMin}", kFormat) {
  for (const Json& bad : {Json(1), Json{{"major", 1}}, Json{{"major", -1}, {"minorMin", 0}},
                          Json{{"major", 1}, {"minorMin", 0}, {"x", 1}}, Json{{"major", "1"}, {"minorMin", 0}}}) {
    auto j = minimal_manifest();
    j["api"] = bad;
    check_json_refused(j, "api");
  }
}

TEST_CASE("key rule: hefesto is a SemVer range", kFormat) {
  auto j = minimal_manifest();
  j["hefesto"] = ">=1.0.0 <2.0.0 || ^3.0.0";
  CHECK(parse(j).ok());
  j["hefesto"] = "1.x";
  check_json_refused(j, "hefesto");
}

TEST_CASE("key rule: platforms is a subset of the platform list", kFormat) {
  for (const Json& bad : {Json::array(), Json{"windows-x86_64"}, Json{"macos-arm64", "macos-arm64"}, Json("macos-arm64")}) {
    auto j = minimal_manifest();
    j["platforms"] = bad;
    check_json_refused(j, "platforms");
  }
}

TEST_CASE("key rule: native entry maps each declared platform into bin/<platform>/", kFormat) {
  auto j = minimal_manifest();
  j["entry"]["macos-arm64"] = "lib/libhello.dylib";
  check_json_refused(j, "entry");
  j = minimal_manifest();
  j["entry"]["macos-arm64"] = "bin/macos-arm64/../x.dylib";
  check_json_refused(j, "entry");
  j = minimal_manifest();
  j["entry"].erase("linux-aarch64");
  check_json_refused(j, "entry");
  j = minimal_manifest();
  j["entry"] = "bin/macos-arm64/libhello.dylib";
  check_json_refused(j, "entry");
}

TEST_CASE("key rule: script entry is a relative .tcl path and platforms may be omitted", kFormat) {
  auto j = minimal_manifest();
  j["kind"] = "script";
  j.erase("platforms");
  j["entry"] = "scripts/main.tcl";
  const auto r = parse(j);
  REQUIRE(r.ok());
  CHECK(r.value().manifest.supports_platform("ipados-arm64"));
  for (const std::string_view bad : {"/abs/main.tcl", "scripts/../main.tcl", "scripts/main.py", "a\\b.tcl"}) {
    j["entry"] = bad;
    check_json_refused(j, "entry");
  }
}

TEST_CASE("key rule: provides lists known extension points once", kFormat) {
  auto j = minimal_manifest();
  j["provides"] = {"command", "telepathy"};
  check_json_refused(j, "provides");
  j["provides"] = {"command", "command"};
  check_json_refused(j, "provides");
}

TEST_CASE("key rule: permissions are permission strings", kFormat) {
  auto j = minimal_manifest();
  j["permissions"] = {"layout.read", "network:api.example.org", "files.read:user-picked", "process.exec?"};
  CHECK(parse(j).ok());
  for (const std::string_view bad : {"root", "network:*.example.org", "network:Example.org", "network:localhost",
                                     "files.read:/etc", "network:-a.example.org"}) {
    j["permissions"] = {bad};
    check_json_refused(j, "permissions");
  }
}

TEST_CASE("key rule: dependencies are {id, version range}", kFormat) {
  for (const Json& bad :
       {Json("x"), Json{Json{{"id", "org.example.a"}}}, Json{Json{{"id", "org.example.a"}, {"version", "2.x"}}},
        Json{Json{{"id", "bad"}, {"version", "*"}}},
        Json{Json{{"id", "org.example.a"}, {"version", "*"}}, Json{{"id", "org.example.a"}, {"version", "^1.0.0"}}}}) {
    auto j = minimal_manifest();
    j["dependencies"] = bad;
    check_json_refused(j, "dependencies");
  }
}

TEST_CASE("key rule: license is an SPDX expression", kFormat) {
  auto j = minimal_manifest();
  j["license"] = "(MIT OR Apache-2.0) AND BSD-3-Clause";
  CHECK(parse(j).ok());
  j["license"] = "";
  check_json_refused(j, "license");
  j["license"] = "MIT; rm -rf";
  check_json_refused(j, "license");
}

TEST_CASE("key rule: homepage is an https URL", kFormat) {
  auto j = minimal_manifest();
  j["homepage"] = "http://example.org";
  check_json_refused(j, "homepage");
  j["homepage"] = "https://";
  check_json_refused(j, "homepage");
}

TEST_CASE("key rule: description has at most 1000 characters", kFormat) {
  auto j = minimal_manifest();
  j["description"] = std::string(1000, 'd');
  CHECK(parse(j).ok());
  j["description"] = std::string(1001, 'd');
  check_json_refused(j, "description");
}

TEST_CASE("an unknown top-level key warns and is ignored", kFormat) {
  auto j = minimal_manifest();
  j["futureKey"] = {{"a", 1}};
  const auto r = parse(j);
  REQUIRE(r.ok());
  REQUIRE(r.value().warnings.size() == 1);
  CHECK(r.value().warnings[0].code == codes::kManifestUnknownKey);
  CHECK(r.value().warnings[0].severity == hefesto::diag::Severity::warning);
  CHECK(r.value().warnings[0].text.find("futureKey") != std::string::npos);
}

TEST_CASE("malformed JSON and a non-object are refused", kFormat) {
  check_refused(parse_manifest("{\"schema\": 1,"), "plugin.json");
  check_refused(parse_manifest("[1]"), "plugin.json");
  check_refused(parse_manifest("{\"schema\": 1, \"name\": \"\xff\"}"), "plugin.json");
}

TEST_CASE("Duplicate manifest key", kLimits) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    std::string text = minimal_manifest().dump();
    text.insert(1, R"("prefix": "dup", )");
    check_refused(parse_manifest(text), "prefix");
  }
  // Nested: named under its top-level key.
  std::string text = minimal_manifest().dump();
  text.replace(text.find("\"minorMin\""), 0, R"("major": 1, )");
  check_refused(parse_manifest(text), "api");
}

TEST_CASE("manifest cap: 1 MiB, at and one past", kLimits) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    std::string text = minimal_manifest().dump();
    text.pop_back();
    text += ",\"pad\":\"\"}";
    const std::size_t cap = Limits{}.max_bytes;
    text.insert(text.size() - 2, cap - text.size(), 'p');
    REQUIRE(text.size() == cap);
    CHECK(parse_manifest(text).ok());
    text.insert(text.size() - 2, "p");
    check_refused(parse_manifest(text), "plugin.json");
  }
}

TEST_CASE("manifest cap: JSON nesting 32, at and one past", kLimits) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    // The root object is level 1; `x` adds 31 arrays (32 levels in all).
    auto build = [](std::size_t levels) {
      auto j = minimal_manifest();
      std::string text = j.dump();
      text.pop_back();
      return text + ",\"x\":" + repeat("[", levels - 1) + repeat("]", levels - 1) + "}";
    };
    CHECK(parse_manifest(build(32)).ok());
    check_refused(parse_manifest(build(33)), "x");
  }
}

TEST_CASE("manifest cap: provides 7 unique, at and one past", kLimits) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    auto j = minimal_manifest();
    j["provides"] = {"command", "panel", "importer", "exporter", "check", "overlay", "pdk-adapter"};
    CHECK(parse(j).ok());
    j["provides"].push_back("command");
    check_json_refused(j, "provides");
  }
}

TEST_CASE("manifest cap: permissions 64, at and one past", kLimits) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    auto j = minimal_manifest();
    j["permissions"] = Json::array();
    for (int i = 0; i < 64; ++i) {
      j["permissions"].push_back("network:h" + std::to_string(i) + ".example.org");
    }
    CHECK(parse(j).ok());
    j["permissions"].push_back("layout.read");
    check_json_refused(j, "permissions");
  }
}

TEST_CASE("manifest cap: dependencies 64, at and one past", kLimits) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    auto j = minimal_manifest();
    j["dependencies"] = Json::array();
    for (int i = 0; i < 64; ++i) {
      j["dependencies"].push_back({{"id", "org.example.d" + std::to_string(i)}, {"version", "*"}});
    }
    CHECK(parse(j).ok());
    j["dependencies"].push_back({{"id", "org.example.d64"}, {"version", "*"}});
    check_json_refused(j, "dependencies");
  }
}

TEST_CASE("manifest cap: authors 32 of 256 characters, at and one past", kLimits) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    auto j = minimal_manifest();
    j["authors"] = Json::array();
    for (int i = 0; i < 32; ++i) {
      j["authors"].push_back(repeat("ä", 256));
    }
    CHECK(parse(j).ok());
    j["authors"].push_back("one more");
    check_json_refused(j, "authors");
    j["authors"] = {repeat("ä", 257)};
    check_json_refused(j, "authors");
  }
}

TEST_CASE("every sample and fixture manifest of the repository is valid", kFormat) {
  namespace fs = std::filesystem;
  std::size_t read = 0;
  for (const char* dir : {"plugins/samples", "tests/unit/plugin/fixtures"}) {
    const fs::path root = fs::path{HEFESTO_SOURCE_DIR} / dir;
    if (!fs::exists(root)) {
      continue;
    }
    for (const auto& entry : fs::directory_iterator(root)) {
      const fs::path file = entry.path() / "plugin.json";
      if (!fs::exists(file)) {
        continue;
      }
      std::ifstream in(file, std::ios::binary);
      std::stringstream text;
      text << in.rdbuf();
      INFO(file.string());
      const auto parsed = parse_manifest(text.str());
      CHECK(parsed.ok());
      ++read;
    }
  }
  CHECK(read > 0);
}
