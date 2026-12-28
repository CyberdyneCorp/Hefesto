// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-settings "Project files"; hefesto-pdk-manager "Per-project
// version pinning" (the pin as stored).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/app/diag_codes.hpp"
#include "hefesto/app/project_file.hpp"
#include "hefesto/platform/file_system.hpp"
#include "temp_dir.hpp"

namespace app = hefesto::app;

namespace {

app::ProjectFile sample() {
  app::ProjectFile p;
  p.pdk = app::PdkPin{"sky130", "sky130A", "0fe599b2afb6708d281543108caf8310912f54af", {"sky130_fd_sc_hd"}};
  p.cell_search_paths = {"cells", "../shared"};
  p.settings.compat.magic_compat = false;
  p.settings.script_strict = true;
  p.extra_settings = {{"units", "microns"}, {"snap", "lambda"}};
  p.nets.global_nets = std::vector<std::string>{"VGND", "VPWR"};
  p.nets.vdd = "VPWR";
  p.workspace.open_documents = {"cells/inv.mag"};
  p.workspace.window_layout = R"({"panels":["layers"]})";
  return p;
}

}  // namespace

TEST_CASE("project file text is deterministic, sorted JSON", "[cap:hefesto-settings][req:Project files]") {
  // Q-COLLAB-17: open documents and window layout are not in the file.
  const std::string text = app::to_text(sample());
  CHECK(text ==
        "{\n"
        "  \"cellSearchPaths\": [\n    \"cells\",\n    \"../shared\"\n  ],\n"
        "  \"format\": \"hefesto.project\",\n"
        "  \"globalNets\": {\n    \"globalNets\": [\n      \"VGND\",\n      \"VPWR\"\n    ],\n    \"vdd\": \"VPWR\"\n  },\n"
        "  \"pdk\": {\n    \"family\": \"sky130\",\n    \"libraries\": [\n      \"sky130_fd_sc_hd\"\n    ],\n"
        "    \"variant\": \"sky130A\",\n    \"version\": \"0fe599b2afb6708d281543108caf8310912f54af\"\n  },\n"
        "  \"settings\": {\n    \"magic-compat\": false,\n    \"netgen-compat\": true,\n"
        "    \"portable-netlist-paths\": false,\n    \"script-strict\": true,\n"
        "    \"snap\": \"lambda\",\n    \"units\": \"microns\",\n    \"xschem-compat\": true\n  },\n"
        "  \"version\": 1\n"
        "}\n");
  CHECK(app::to_text(sample()) == text);
}

TEST_CASE("Reopen project", "[cap:hefesto-settings][req:Project files]") {
  // The project folder copied to another device (another folder): the same
  // PDK, search paths and settings apply.
  hefesto::test::TempDir dir;
  hefesto::test::TempDir other;
  hefesto::platform::LocalFileSystem fs;
  REQUIRE(app::save_project(fs, dir.path(), sample()).ok());
  const auto copied = fs.read(dir.path() / "hefesto.project");
  REQUIRE(copied.ok());
  REQUIRE(fs.write_atomic(other.path() / "hefesto.project", copied.value()).ok());
  const auto loaded = app::load_project(fs, other.path());
  REQUIRE(loaded.ok());
  CHECK(loaded.value().pdk == sample().pdk);
  CHECK(loaded.value().cell_search_paths == sample().cell_search_paths);
  CHECK(loaded.value().settings == sample().settings);
  CHECK(loaded.value().extra_settings == sample().extra_settings);
  CHECK(loaded.value().nets == sample().nets);
  CHECK(app::to_text(loaded.value()) == app::to_text(sample()));
}

TEST_CASE("Window layout does not change the project file", "[cap:hefesto-settings][req:Project files]") {
  // A committed project: opening two cells and arranging the windows saves
  // only the workspace; hefesto.project keeps its bytes.
  hefesto::test::TempDir dir;
  hefesto::platform::LocalFileSystem fs;
  app::ProjectFile project = sample();
  project.workspace = {};
  REQUIRE(app::save_project(fs, dir.path(), project).ok());
  const auto committed = fs.read(dir.path() / "hefesto.project");
  REQUIRE(committed.ok());
  CHECK_FALSE(fs.exists(dir.path() / ".hefesto/workspace.json"));
  app::Workspace session;
  session.open_documents = {"cells/inv.mag", "cells/nand2.mag"};
  session.window_layout = R"({"split":"vertical","windows":[{"cell":"inv"},{"cell":"nand2"}]})";
  REQUIRE(app::save_workspace(fs, dir.path(), session).ok());
  project.workspace = session;
  REQUIRE(app::save_project(fs, dir.path(), project).ok());  // a later project save changes nothing either
  CHECK(fs.read(dir.path() / "hefesto.project").value() == committed.value());
  const auto workspace = fs.read(dir.path() / ".hefesto/workspace.json");
  REQUIRE(workspace.ok());
  CHECK(workspace.value().starts_with("{\n  \"documents\": [\n    \"cells/inv.mag\",\n    \"cells/nand2.mag\"\n  ],\n"
                                      "  \"format\": \"hefesto.workspace\",\n"));
  const auto loaded = app::load_project(fs, dir.path());
  REQUIRE(loaded.ok());
  CHECK(loaded.value().workspace.open_documents == session.open_documents);
  CHECK(app::parse_workspace(workspace.value()).value().window_layout ==
        R"({"split":"vertical","windows":[{"cell":"inv"},{"cell":"nand2"}]})");
}

TEST_CASE("Old project file migrated", "[cap:hefesto-settings][req:Project files]") {
  // A hefesto.project written before Q-COLLAB-17, with an open-documents
  // list and a window layout.
  hefesto::test::TempDir dir;
  hefesto::platform::LocalFileSystem fs;
  REQUIRE(fs.write_atomic(dir.path() / "hefesto.project",
                          "{\n  \"cellSearchPaths\": [],\n  \"documents\": [\n    \"cells/inv.mag\"\n  ],\n"
                          "  \"format\": \"hefesto.project\",\n  \"version\": 1,\n"
                          "  \"windowLayout\": {\n    \"panels\": [\n      \"layers\"\n    ]\n  }\n}\n")
              .ok());
  auto opened = app::load_project(fs, dir.path());
  REQUIRE(opened.ok());
  CHECK(opened.value().legacy_workspace);
  CHECK(opened.value().workspace.open_documents == std::vector<std::string>{"cells/inv.mag"});  // reopened
  REQUIRE(app::save_project(fs, dir.path(), opened.value()).ok());
  const std::string project = fs.read(dir.path() / "hefesto.project").value();
  CHECK(project.find("documents") == std::string::npos);
  CHECK(project.find("windowLayout") == std::string::npos);
  const auto again = app::load_project(fs, dir.path());
  REQUIRE(again.ok());
  CHECK_FALSE(again.value().legacy_workspace);
  CHECK(again.value().workspace.open_documents == std::vector<std::string>{"cells/inv.mag"});
  CHECK(again.value().workspace.window_layout == R"({"panels":["layers"]})");
}

TEST_CASE("the workspace file wins over the older keys; a malformed one is ignored",
          "[cap:hefesto-settings][req:Project files]") {
  hefesto::test::TempDir dir;
  hefesto::platform::LocalFileSystem fs;
  REQUIRE(fs.write_atomic(dir.path() / "hefesto.project",
                          R"({"format":"hefesto.project","version":1,"documents":["old.mag"]})")
              .ok());
  app::Workspace newer;
  newer.open_documents = {"new.mag"};
  REQUIRE(app::save_workspace(fs, dir.path(), newer).ok());
  CHECK(app::load_project(fs, dir.path()).value().workspace.open_documents == std::vector<std::string>{"new.mag"});
  REQUIRE(fs.write_atomic(dir.path() / ".hefesto/workspace.json", "{\"format\":\"other\"}").ok());
  CHECK(app::load_project(fs, dir.path()).value().workspace.open_documents == std::vector<std::string>{"old.mag"});
  for (const char* bad : {"[]", R"({"format":"hefesto.workspace","version":2})",
                          R"({"format":"hefesto.workspace","version":1,"documents":[1]})"}) {
    INFO(bad);
    CHECK_FALSE(app::parse_workspace(bad).ok());
  }
}

TEST_CASE("the project pins family, variant, full hash and libraries",
          "[cap:hefesto-pdk-manager][req:Per-project version pinning]") {
  const auto parsed = app::parse_project(app::to_text(sample()));
  REQUIRE(parsed.ok());
  REQUIRE(parsed.value().pdk.has_value());
  CHECK(parsed.value().pdk->family == "sky130");
  CHECK(parsed.value().pdk->variant == "sky130A");
  CHECK(parsed.value().pdk->version.size() == 40);
  CHECK(parsed.value().pdk->libraries == std::vector<std::string>{"sky130_fd_sc_hd"});
  const auto partial = app::parse_project(R"({"format":"hefesto.project","version":1,"pdk":{"family":"sky130"}})");
  REQUIRE_FALSE(partial.ok());
  CHECK(partial.error().code == app::codes::kProjectFormat);
}

TEST_CASE("unknown keys are ignored; malformed files are errors", "[cap:hefesto-settings][req:Project files]") {
  const auto future = app::parse_project(R"({"format":"hefesto.project","version":1,"newKey":{"x":1}})");
  REQUIRE(future.ok());
  CHECK_FALSE(future.value().pdk.has_value());
  for (const char* text : {"[]", "{\"format\":\"other\",\"version\":1}", "{\"format\":\"hefesto.project\",\"version\":2}",
                           "{\"format\":\"hefesto.project\",\"version\":1,\"settings\":{\"magic-compat\":\"yes\"}}",
                           "{\"format\":\"hefesto.project\",\"version\":1,\"cellSearchPaths\":[1]}"}) {
    INFO(text);
    const auto r = app::parse_project(text);
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == app::codes::kProjectFormat);
  }
  hefesto::test::TempDir dir;
  hefesto::platform::LocalFileSystem fs;
  const auto missing = app::load_project(fs, dir.path());
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.error().code == app::codes::kProjectIo);
}
