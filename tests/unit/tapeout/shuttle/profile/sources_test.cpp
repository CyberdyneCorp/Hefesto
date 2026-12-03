// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tapeout-shuttle-packages: profile sources and the registry (Q-TAPEOUT-22):
// project profiles overriding built-in ones, the 64-file limit, failing
// profiles reported once and never listed, aliases.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "hefesto/tapeout/shuttle/profile/codes.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/registry.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"
#include "profile_test_support.hpp"

namespace fs = std::filesystem;
namespace shuttle = hefesto::tapeout::shuttle;
namespace codes = hefesto::tapeout::shuttle::profile_codes;
using shuttle::test::builtin_json;
using shuttle::test::in_both_modes;
using shuttle::test::read_text;

namespace {

/// A temporary project folder with a shuttle/profiles/ subfolder.
struct Project {
  fs::path dir;
  Project() {
    std::random_device rd;
    dir = fs::temp_directory_path() / ("hefesto-shuttle-profile-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(dir / "shuttle" / "profiles");
  }
  ~Project() {
    std::error_code ec;
    fs::remove_all(dir, ec);
  }
  Project(const Project&) = delete;
  Project& operator=(const Project&) = delete;
  Project(Project&&) = delete;
  Project& operator=(Project&&) = delete;

  void write(const std::string& name, const std::string& text) const {
    std::ofstream out(dir / "shuttle" / "profiles" / name, std::ios::binary);
    out << text;
  }
};

/// The built-in sky130A Tiny Tapeout profile with another version and title.
std::string sky130_version(int version, const std::string& title) {
  std::string json = builtin_json("tinytapeout-sky130A");
  const std::string from = "\"version\": 1,";
  json.replace(json.find(from), from.size(), "\"version\": " + std::to_string(version) + ",");
  const std::string title_from = "\"title\": \"Tiny Tapeout (sky130A)\"";
  json.replace(json.find(title_from), title_from.size(), "\"title\": \"" + title + "\"");
  return json;
}

std::string minimal(const std::string& id, int version = 1, const std::string& extra = {}) {
  return R"({"id": ")" + id + R"(", "version": )" + std::to_string(version) +
         R"(, "pdk": {"family": "sky130", "variants": ["sky130A"]}, "top": {"literal": "chip_top"})" + extra + "}";
}

std::vector<std::string> ids(const std::vector<shuttle::ProfileRef>& refs) {
  std::vector<std::string> out;
  for (const auto& ref : refs) {
    out.push_back(ref.id);
  }
  return out;
}

std::vector<std::string> codes_of(const std::vector<hefesto::diag::Diagnostic>& diagnostics) {
  std::vector<std::string> out;
  for (const auto& d : diagnostics) {
    out.push_back(d.code);
  }
  return out;
}

}  // namespace

TEST_CASE("a project profile with a higher version overrides the built-in one",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const Project project;
  project.write("tt.json", sky130_version(2, "Tiny Tapeout (sky130A, project)"));
  const shuttle::ProfileRegistry registry = shuttle::default_registry(project.dir);
  CHECK(registry.diagnostics().empty());
  const auto found = registry.find("tinytapeout-sky130A");
  REQUIRE(found);
  CHECK(found.value().profile.version == 2);
  CHECK(found.value().profile.title == "Tiny Tapeout (sky130A, project)");
  CHECK(found.value().ref.origin == shuttle::ProfileOrigin::project);
  CHECK(shuttle::origin_name(found.value().ref.origin) == "project");
  CHECK(found.value().ref.location == (project.dir / "shuttle" / "profiles" / "tt.json").generic_string());
  // Still one entry per id in the listing.
  const auto listed = registry.list();
  CHECK(std::count(listed.begin(), listed.end(), found.value().ref) == 1);
  CHECK(listed.size() == 7);
}

TEST_CASE("the highest version wins whatever the source; equal versions prefer the project",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  {
    const Project project;
    project.write("old.json", sky130_version(1, "Project copy"));
    const auto found = shuttle::default_registry(project.dir).find("tinytapeout-sky130A");
    REQUIRE(found);
    CHECK(found.value().ref.origin == shuttle::ProfileOrigin::project);
    CHECK(found.value().profile.title == "Project copy");
  }
  {
    shuttle::ProfileRegistry registry;
    const Project project;
    project.write("older.json", minimal("tinytapeout-sky130A", 1));
    registry.add(std::make_unique<shuttle::ProjectProfileSource>(project.dir));
    const Project newer;
    newer.write("newer.json", sky130_version(5, "Newer"));
    registry.add(std::make_unique<shuttle::ProjectProfileSource>(newer.dir));
    registry.add(std::make_unique<shuttle::BuiltinProfileSource>());
    const auto found = registry.find("tinytapeout-sky130A");
    REQUIRE(found);
    CHECK(found.value().profile.version == 5);
  }
}

TEST_CASE("Path traversal in a profile: a refused project profile is reported once and not listed",
          "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const Project project;
  project.write("evil.json", read_text(shuttle::test::data_dir() / "shuttle01" / "traversal.json"));
  project.write("good.json", minimal("my-program"));
  in_both_modes([&](const auto& /*settings*/) {
    const shuttle::ProfileRegistry registry = shuttle::default_registry(project.dir);
    const auto diagnostics = registry.diagnostics();
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics[0].code == codes::kPackagePath);
    CHECK(diagnostics[0].text.find("../../.ssh/config") != std::string::npos);
    const auto listed = ids(registry.list());
    CHECK(std::find(listed.begin(), listed.end(), "test-traversal") == listed.end());
    CHECK(std::find(listed.begin(), listed.end(), "my-program") != listed.end());
    CHECK_FALSE(registry.find("test-traversal"));
    CHECK(registry.find("test-traversal").error().code == codes::kNotFound);
  });
}

TEST_CASE("project profile limit: 64 files, the rest ignored with one warning, in both modes",
          "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const Project project;
  for (int i = 0; i < 66; ++i) {
    const std::string n = (i < 10 ? "0" : "") + std::to_string(i);
    project.write("p" + n + ".json", minimal("p" + n));
  }
  in_both_modes([&](const auto& /*settings*/) {
    const shuttle::ProjectProfileSource source(project.dir);
    CHECK(source.list().size() == 64);
    CHECK(codes_of(source.diagnostics()) == std::vector<std::string>{std::string{codes::kProjectFileLimit}});
    CHECK(source.list().back().id == "p63");
  });
}

TEST_CASE("an oversized project profile is refused without being read in full",
          "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const Project project;
  std::string big = minimal("big");
  big += std::string((std::size_t{1} << 20U) + 1 - big.size(), ' ');
  project.write("big.json", big);
  const shuttle::ProjectProfileSource source(project.dir);
  CHECK(source.list().empty());
  CHECK(codes_of(source.diagnostics()) == std::vector<std::string>{std::string{codes::kSizeLimit}});
}

TEST_CASE("project sources skip non-JSON files and a missing folder",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const Project project;
  project.write("notes.txt", "not a profile");
  project.write("a.json", minimal("a"));
  const shuttle::ProjectProfileSource source(project.dir);
  CHECK(ids(source.list()) == std::vector<std::string>{"a"});
  const shuttle::ProjectProfileSource none(project.dir / "missing");
  CHECK(none.list().empty());
  CHECK(none.diagnostics().empty());
}

// Regression (round-1 review): inside one project folder the file first in
// name order won, so a.json at v1 shadowed b.json at v2 (Q-TAPEOUT-22, -106).
TEST_CASE("Two project profiles with the same id: the higher version wins, in both modes",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const Project project;
  project.write("a.json", minimal("same", 1));
  project.write("b.json", minimal("same", 2));
  in_both_modes([&](const auto& /*settings*/) {
    const shuttle::ProjectProfileSource source(project.dir);
    REQUIRE(source.list().size() == 1);
    CHECK(source.list()[0].version == 2);
    CHECK(source.list()[0].location == (project.dir / "shuttle" / "profiles" / "b.json").generic_string());
    REQUIRE(source.diagnostics().size() == 1);
    CHECK(source.diagnostics()[0].code == codes::kShadowed);
    const std::string dir = (project.dir / "shuttle" / "profiles").generic_string();
    CHECK(source.diagnostics()[0].text ==
          "profile same version 1 in " + dir + "/a.json is ignored: version 2 in " + dir + "/b.json is used");
  });
  // A lower version read later is the one ignored; equal versions keep the
  // first file.
  const Project later;
  later.write("a.json", minimal("same", 3));
  later.write("b.json", minimal("same", 2));
  later.write("c.json", minimal("same", 3, R"(, "title": "c")"));
  const shuttle::ProjectProfileSource source(later.dir);
  REQUIRE(source.list().size() == 1);
  CHECK(source.list()[0].version == 3);
  CHECK(source.list()[0].location == (later.dir / "shuttle" / "profiles" / "a.json").generic_string());
  CHECK(codes_of(source.diagnostics()) ==
        std::vector<std::string>{std::string{codes::kShadowed}, std::string{codes::kShadowed}});
}

TEST_CASE("the project folder listing is bounded at 4096 JSON files",
          "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const Project project;
  for (std::size_t i = 0; i < shuttle::ProjectProfileSource::kMaxListed + 3; ++i) {
    project.write("p" + std::to_string(10000 + i) + ".json", "{}");
  }
  const shuttle::ProjectProfileSource source(project.dir, nullptr, 1);
  REQUIRE_FALSE(source.diagnostics().empty());
  const auto& last = source.diagnostics().back();
  CHECK(last.code == codes::kProjectFileLimit);
  CHECK(last.text.starts_with("project profile limit exceeded: more than 4096 files in "));
}

TEST_CASE("aliases: lookup, and an alias that names another profile is ignored",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const Project project;
  project.write("x.json", minimal("x-program", 1, R"(, "aliases": ["chipfoundry-caravel", "x-old"])"));
  const shuttle::ProfileRegistry registry = shuttle::default_registry(project.dir);
  CHECK(registry.find("x-old").value().profile.id == "x-program");
  // The id wins over another profile's alias.
  CHECK(registry.find("chipfoundry-caravel").value().profile.id == "chipfoundry-caravel");
  CHECK(registry.find("caravel-user-project").value().profile.id == "chipfoundry-caravel");
  const auto diagnostics = registry.diagnostics();
  REQUIRE(diagnostics.size() == 1);
  CHECK(diagnostics[0].code == codes::kAliasIgnored);
  CHECK(diagnostics[0].text ==
        "alias \"chipfoundry-caravel\" of profile x-program is ignored: the name is already taken");
  const auto unknown = registry.find("no-such-program");
  REQUIRE_FALSE(unknown);
  CHECK(unknown.error().text == "no program profile \"no-such-program\"");
}

TEST_CASE("the listing shows id, version, title, PDK, source and verification date",
          "[cap:tapeout-shuttle-packages][req:Program sources and verification]") {
  const auto listed = shuttle::default_registry().list();
  const auto ihp = std::find_if(listed.begin(), listed.end(), [](const auto& r) { return r.id == "ihp-openmpw"; });
  REQUIRE(ihp != listed.end());
  CHECK(ihp->version == 1);
  CHECK(ihp->title == "IHP Open-Silicon MPW (SG13G2)");
  CHECK(ihp->pdk == "ihp-sg13g2");
  CHECK(shuttle::origin_name(ihp->origin) == "built-in");
  CHECK(ihp->location == "built-in:ihp-openmpw.json");
  CHECK(ihp->verified == "2026-12-02");
}
