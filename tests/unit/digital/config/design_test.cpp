// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Flow design folders, new flow designs and MACROS entries
// (openspec/changes/m10-digital-flow tasks.md 8.3, 8.4; Q-DIGITAL-57, -58,
// -61, -64). The DF-RUN-02 and DF-RUN-04 oracles are the RUN workstream's;
// these tests check the same scenarios in the core.
//
// Owner: CONFIG.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "digital_fixture.hpp"
#include "hefesto/digital/config/design.hpp"
#include "hefesto/platform/file_system.hpp"

namespace cfg = hefesto::digital::config;
namespace digital = hefesto::digital;
using hefesto::platform::MemoryFileSystem;
using hefesto::platform::Path;

#define DESIGN "[cap:digital-flow-run][req:Design directory and configuration file]"
#define MACROS "[cap:digital-flow-run][req:Macros in the configuration]"

namespace {

std::string text_of(MemoryFileSystem& fs, const Path& path) {
  auto read = fs.read(path);
  REQUIRE(read.ok());
  return read.value();
}

digital::Manifest spm_manifest() {
  digital::Manifest m;
  m.name = "spm";
  m.views["gds"].files.push_back({"gds/spm.gds", std::string(64, '0'), 1});
  m.views["lef"].files.push_back({"lef/spm.lef", std::string(64, '0'), 1});
  m.views["spef"].cornered = true;
  m.views["spef"].corners["nom_*"].push_back({"spef/nom/spm.spef", std::string(64, '0'), 1});
  m.views["def"].files.push_back({"def/spm.def", std::string(64, '0'), 1});  // not a MACROS field
  return m;
}

}  // namespace

TEST_CASE("New flow design", DESIGN) {
  MemoryFileSystem fs;
  cfg::NewDesignRequest request;
  request.dir = "/w/counter";
  request.verilog = {"src/counter.v"};
  request.clock_port = "clk";
  request.clock_period = "10";
  auto file = cfg::new_design(fs, request);
  REQUIRE(file.ok());
  CHECK(file.value() == Path{"/w/counter/config.json"});
  CHECK(text_of(fs, file.value()) ==
        "{\n    \"DESIGN_NAME\": \"counter\",\n    \"VERILOG_FILES\": [\n        \"dir::src/counter.v\"\n    ],\n"
        "    \"CLOCK_PORT\": \"clk\",\n    \"CLOCK_PERIOD\": 10\n}\n");
}

TEST_CASE("a new YAML design and the defaults of Q-DIGITAL-58", DESIGN) {
  MemoryFileSystem fs;
  cfg::NewDesignRequest request;
  request.dir = "/w/alu";
  request.format = cfg::ConfigFormat::yaml;
  request.verilog = {"/w/alu/rtl/alu.v", "/elsewhere/lib.v"};
  auto file = cfg::new_design(fs, request);
  REQUIRE(file.ok());
  CHECK(text_of(fs, file.value()) ==
        "DESIGN_NAME: alu\nVERILOG_FILES: [dir::rtl/alu.v, /elsewhere/lib.v]\nCLOCK_PORT: clk\nCLOCK_PERIOD: 10\n");
  cfg::NewDesignRequest bare;
  bare.dir = "/w/top";
  REQUIRE(cfg::new_design(fs, bare).ok());
  CHECK(text_of(fs, "/w/top/config.json").find("\"dir::src/top.v\"") != std::string::npos);
}

TEST_CASE("a new flow design never replaces a configuration", DESIGN) {
  MemoryFileSystem fs;
  REQUIRE(fs.create_directories("/w/d").ok());
  REQUIRE(fs.write_atomic("/w/d/config.tcl", "set x 1\n").ok());
  cfg::NewDesignRequest request;
  request.dir = "/w/d";
  auto refused = cfg::new_design(fs, request);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-CONFIG-058");
  CHECK_FALSE(fs.exists("/w/d/config.json"));
  request.dir = "/w/e";
  request.clock_period = "fast";
  auto bad = cfg::new_design(fs, request);
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.error().code == "DIGITAL-CONFIG-003");
  CHECK_FALSE(fs.exists("/w/e/config.json"));
}

TEST_CASE("one configuration file per design; several need a pick", DESIGN) {
  MemoryFileSystem fs;
  REQUIRE(fs.create_directories("/w/a").ok());
  CHECK(cfg::find_design_config(fs, "/w/a").error().code == "DIGITAL-CONFIG-001");
  REQUIRE(fs.write_atomic("/w/a/config.yaml", "A: 1\n").ok());
  auto one = cfg::find_design_config(fs, "/w/a");
  REQUIRE(one.ok());
  CHECK(one.value().chosen == Path{"/w/a/config.yaml"});
  CHECK(one.value().notes.empty());
  // A Tcl configuration next to it counts (Q-DIGITAL-61).
  REQUIRE(fs.write_atomic("/w/a/config.tcl", "set x 1\n").ok());
  REQUIRE(fs.write_atomic("/w/a/config.json", "{}\n").ok());
  auto several = cfg::find_design_config(fs, "/w/a");
  REQUIRE(several.ok());
  CHECK_FALSE(several.value().chosen.has_value());
  CHECK(several.value().candidates ==
        std::vector<Path>{"/w/a/config.json", "/w/a/config.yaml", "/w/a/config.tcl"});
  REQUIRE(several.value().notes.size() == 1);
  CHECK(several.value().notes.front().code == "DIGITAL-CONFIG-002");
  // Tcl alone: chosen, read-only and launchable.
  REQUIRE(fs.create_directories("/w/t").ok());
  REQUIRE(fs.write_atomic("/w/t/config.tcl", "set x 1\n").ok());
  auto tcl = cfg::find_design_config(fs, "/w/t");
  REQUIRE(tcl.ok());
  CHECK(tcl.value().chosen == Path{"/w/t/config.tcl"});
  REQUIRE(tcl.value().notes.size() == 1);
  CHECK(tcl.value().notes.front().code == "DIGITAL-CONFIG-028");
}

TEST_CASE("Add a block to MACROS", MACROS) {
  const std::vector<digital::MacroInstance> instances{{"u_spm", "10", "20", "N"}};
  digital::Manifest m = spm_manifest();
  m.views.erase("spef");
  auto text = cfg::macros_entry(m, "/w/top/blocks/spm", "/w/top", instances);
  REQUIRE(text.ok());
  CHECK(text.value() ==
        "\"spm\": {\"instances\": {\"u_spm\": {\"location\": [10, 20], \"orientation\": \"N\"}}, "
        "\"gds\": [\"dir::blocks/spm/gds/spm.gds\"], \"lef\": [\"dir::blocks/spm/lef/spm.lef\"]}");
}

TEST_CASE("MACROS paths outside the design are absolute; corners and instances optional", MACROS) {
  auto entry = cfg::macros_entry(spm_manifest(), "/store/spm", "/w/top", {});
  REQUIRE(entry.ok());
  CHECK(entry.value() == "\"spm\": {\"gds\": [\"/store/spm/gds/spm.gds\"], \"lef\": [\"/store/spm/lef/spm.lef\"], "
                         "\"spef\": {\"nom_*\": [\"/store/spm/spef/nom/spm.spef\"]}}");
  CHECK(cfg::design_path("/w/top/../top/x.v", "/w/top") == "dir::x.v");
  CHECK(cfg::design_path("/w/topper/x.v", "/w/top") == "/w/topper/x.v");
  CHECK(cfg::design_path("../x.v", "/w/top") == "/w/x.v");
  const std::vector<digital::MacroInstance> bad_orientation{{"u", "1", "2", "R0"}};
  CHECK(cfg::macros_entry_value(spm_manifest(), "/w/top/blocks/spm", "/w/top", bad_orientation).error().code ==
        "DIGITAL-PLACE-002");
  const std::vector<digital::MacroInstance> bad_location{{"u", "1um", "2", "N"}};
  CHECK(cfg::macros_entry_value(spm_manifest(), "/w/top/blocks/spm", "/w/top", bad_location).error().code ==
        "DIGITAL-CONFIG-003");
}

TEST_CASE("add_macro creates MACROS or replaces the entry in place", MACROS) {
  const std::vector<digital::MacroInstance> none;
  digital::Manifest m = spm_manifest();
  m.views.erase("spef");
  auto entry = cfg::macros_entry_value(m, "/w/top/blocks/spm", "/w/top", none);
  REQUIRE(entry.ok());
  auto yaml = cfg::ConfigDocument::parse("DESIGN_NAME: top # name\n", cfg::ConfigFormat::yaml);
  REQUIRE(yaml.ok());
  REQUIRE(cfg::add_macro(yaml.value(), "spm", entry.value()).ok());
  CHECK(yaml.value().to_text() == "DESIGN_NAME: top # name\nMACROS:\n  spm:\n    gds: [dir::blocks/spm/gds/spm.gds]\n"
                                  "    lef: [dir::blocks/spm/lef/spm.lef]\n");
  const std::vector<digital::MacroInstance> placed{{"u_spm", "10", "20.5", "FN"}};
  auto again = cfg::macros_entry_value(m, "/w/top/blocks/spm", "/w/top", placed);
  REQUIRE(again.ok());
  REQUIRE(cfg::add_macro(yaml.value(), "spm", again.value()).ok());
  const cfg::ConfigNode* location = yaml.value().get({"MACROS", "spm", "instances", "u_spm", "location"});
  REQUIRE(location != nullptr);
  CHECK(location->items[1].text == "20.5");
  CHECK_FALSE(yaml.value().read_only());
  auto json = cfg::ConfigDocument::parse("{\"MACROS\": {\"other\": {}}}", cfg::ConfigFormat::json);
  REQUIRE(json.ok());
  REQUIRE(cfg::add_macro(json.value(), "spm", entry.value()).ok());
  CHECK(json.value().get({"MACROS", "other"}) != nullptr);
  CHECK(json.value().get({"MACROS", "spm", "lef"})->items.front().text == "dir::blocks/spm/lef/spm.lef");
  auto scalar = cfg::ConfigDocument::parse("MACROS: none\n", cfg::ConfigFormat::yaml);
  CHECK(cfg::add_macro(scalar.value(), "spm", entry.value()).error().code == "DIGITAL-CONFIG-003");
}
