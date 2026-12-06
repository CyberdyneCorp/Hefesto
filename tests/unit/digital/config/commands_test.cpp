// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `flow design new`, `flow config get|set` and `flow macro add`
// (openspec/changes/m10-digital-flow tasks.md 8.3, 8.4; Q-DIGITAL-11, -57,
// -58, -59): Tcl results and coded errors, in both magic-compat modes (the
// configuration code has no compat branch, design D5).
//
// Owner: CONFIG.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "block/block_fixture.hpp"

namespace fs = std::filesystem;
using hefesto::digital::test::BlockSession;
using hefesto::digital::test::first_error_code;
using hefesto::digital::test::read_file;
using hefesto::digital::test::Session;
using hefesto::digital::test::write_file;

#define COMMANDS "[cap:digital-flow-run][req:Flow commands]"

TEST_CASE("flow design new and flow config get|set", COMMANDS) {
  for (const bool compat : {true, false}) {
    INFO(compat);
    BlockSession s{compat};
    const fs::path dir = s.scratch.dir / "counter";
    const auto made = s.session.run("flow design new " + dir.string() + " -verilog src/counter.v -clock-period 25");
    REQUIRE(made.ok());
    CHECK(made.value.to_string() == (dir / "config.json").string());
    const std::string design = " -design " + dir.string();
    CHECK(s.session.run("flow config get VERILOG_FILES" + design).value.to_string() == "dir::src/counter.v");
    CHECK(s.session.run("flow config get CLOCK_PERIOD" + design).value.to_string() == "25");
    const auto set = s.session.run("flow config set CLOCK_PERIOD 12.5" + design);
    REQUIRE(set.ok());
    CHECK(set.value.to_string() == "12.5");
    CHECK(read_file(dir / "config.json").find("\"CLOCK_PERIOD\": 12.5\n") != std::string::npos);
    // A wrong type changes nothing; an unknown key is set with a warning.
    const std::string before = read_file(dir / "config.json");
    CHECK(first_error_code(s.session.run("flow config set CLOCK_PERIOD fast" + design)) == "DIGITAL-CONFIG-003");
    CHECK(read_file(dir / "config.json") == before);
    const auto unknown = s.session.run("flow config set MY_NOTE \"two words\"" + design);
    REQUIRE(unknown.ok());
    CHECK(std::any_of(unknown.diagnostics.begin(), unknown.diagnostics.end(),
                      [](const auto& d) { return d.code == "DIGITAL-CONFIG-004"; }));
    CHECK(s.session.run("flow config get MY_NOTE" + design).value.to_string() == "two words");
    // An untested version has no catalogue: no check, no warning.
    const auto untested = s.session.run("flow config set CLOCK_PERIOD slow -version 9.9.9" + design);
    REQUIRE(untested.ok());
    CHECK(untested.diagnostics.empty());
    CHECK(first_error_code(s.session.run("flow config get NOPE" + design)) == "DIGITAL-CONFIG-057");
    CHECK(first_error_code(s.session.run("flow design new " + dir.string())) == "DIGITAL-CONFIG-058");
    CHECK(first_error_code(s.session.run("flow config")) == "CMD-USAGE-001");
    CHECK(first_error_code(s.session.run("flow config get A -bogus 1")) == "CMD-USAGE-001");
    CHECK(first_error_code(s.session.run("flow design")) == "CMD-USAGE-001");
  }
}

TEST_CASE("flow config needs -config when the design has several files", COMMANDS) {
  BlockSession s;
  const fs::path dir = s.scratch.dir / "two";
  write_file(dir / "config.json", "{\"A\": 1}\n");
  write_file(dir / "config.yaml", "A: 2 # yaml\n");
  const auto several = s.session.run("flow config get A -design " + dir.string());
  CHECK(first_error_code(several) == "DIGITAL-CONFIG-002");
  CHECK(s.session.run("flow config get A -config " + (dir / "config.yaml").string()).value.to_string() == "2");
  REQUIRE(s.session.run("flow config set A \"x y\" -config " + (dir / "config.yaml").string()).ok());
  CHECK(read_file(dir / "config.yaml") == "A: x y # yaml\n");
  write_file(s.scratch.dir / "tcl" / "config.tcl", "set ::env(A) 1\n");
  CHECK(first_error_code(s.session.run("flow config get A -design " + (s.scratch.dir / "tcl").string())) ==
        "DIGITAL-CONFIG-028");
}

// Regression (round 2 integration, DF-RUN-03): the key word was always one
// top-level key, so a value in a `pdk::` section could not be read or edited.
TEST_CASE("flow config get|set a key in a pdk:: section (Q-DIGITAL-72)", COMMANDS) {
  for (const bool compat : {true, false}) {
    INFO(compat);
    BlockSession s{compat};
    const fs::path file = s.scratch.dir / "spm" / "config.yaml";
    const std::string source =
        "DESIGN_NAME: spm\nFP_CORE_UTIL: 50\npdk::sky130*:\n  FP_CORE_UTIL: 45 # sky130\n  CLOCK_PERIOD: 10.0\n";
    write_file(file, source);
    const std::string config = " -config " + file.string();
    CHECK(s.session.run("flow config get pdk::sky130*.FP_CORE_UTIL" + config).value.to_string() == "45");
    const auto set = s.session.run("flow config set pdk::sky130*.FP_CORE_UTIL 40" + config);
    REQUIRE(set.ok());
    CHECK(set.value.to_string() == "40");
    std::string expected = source;
    expected.replace(expected.find("45 # sky130"), 2, "40");
    CHECK(read_file(file) == expected);
    // The section's variable is checked against its catalogue type.
    CHECK(first_error_code(s.session.run("flow config set pdk::sky130*.CLOCK_PERIOD fast" + config)) ==
          "DIGITAL-CONFIG-003");
    CHECK(first_error_code(s.session.run("flow config get pdk::gf180*.FP_CORE_UTIL" + config)) ==
          "DIGITAL-CONFIG-057");
  }
}

TEST_CASE("flow macro add writes the block's MACROS entry", COMMANDS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  write_file(s.project / "config.yaml", "DESIGN_NAME: top\n");
  const auto added = s.session.run("flow macro add spm u_spm 10 20 N -design " + s.project.string());
  REQUIRE(added.ok());
  const std::string entry = added.value.to_string();
  CHECK(entry.find("\"instances\": {\"u_spm\": {\"location\": [10, 20], \"orientation\": \"N\"}}") !=
        std::string::npos);
  CHECK(entry.find("\"dir::blocks/spm/gds/spm.gds\"") != std::string::npos);
  const std::string yaml = read_file(s.project / "config.yaml");
  CHECK(yaml.starts_with("DESIGN_NAME: top\nMACROS:\n  spm:\n    instances:\n      u_spm:\n"
                         "        location: [10, 20]\n        orientation: N\n    gds: [dir::blocks/spm/gds/spm.gds]\n"));
  CHECK(first_error_code(s.session.run("flow macro add nope -design " + s.project.string())) == "DIGITAL-BLOCK-013");
  CHECK(first_error_code(s.session.run("flow macro add spm u 1 2 R0 -design " + s.project.string())) ==
        "DIGITAL-PLACE-002");
  CHECK(first_error_code(s.session.run("flow macro add spm u 1")) == "CMD-USAGE-001");
}
