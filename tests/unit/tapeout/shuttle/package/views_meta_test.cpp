// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Companion views and IHP metadata (openspec/changes/m13-tapeout-shuttle
// tasks.md 7.4, 8.1-8.4): the black-box Verilog (Q-TAPEOUT-29, -157), the
// gate-level power-pin check (TAPEOUT-SHUTTLE-10's input, Q-TAPEOUT-160),
// doc/info.json merged as gen_structure.py writes it (TAPEOUT-SHUTTLE-13's
// capture), its validation and limits, the sign-off mapping and the
// readiness summary.
//
// Owner: PACKAGE.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/tapeout/shuttle/meta/ihp/info_json.hpp"
#include "hefesto/tapeout/shuttle/package/validate/checks.hpp"
#include "hefesto/tapeout/shuttle/package/validate/readiness.hpp"
#include "hefesto/tapeout/shuttle/package/views/layout.hpp"
#include "hefesto/tapeout/shuttle/package/views/verilog.hpp"
#include "hefesto/tapeout/shuttle/ports/scripted_ports.hpp"
#include "package_fixture.hpp"

using namespace shuttle_package_test;
namespace ihp = hefesto::tapeout::shuttle::ihp;

namespace {

std::vector<shuttle::LayoutPort> analog_ports() {
  std::vector<shuttle::LayoutPort> ports;
  ports.push_back({"VDPWR", shuttle::PortDirection::inout, true});
  ports.push_back({"ua[0]", shuttle::PortDirection::inout, false});
  for (int i = 7; i >= 0; --i) {
    ports.push_back({"uo_out[" + std::to_string(i) + "]", shuttle::PortDirection::output, false});
    ports.push_back({"ui_in[" + std::to_string(i) + "]", shuttle::PortDirection::input, false});
  }
  ports.push_back({"VGND", shuttle::PortDirection::inout, true});
  return ports;
}

const std::vector<std::string> kOrder{"ui_in", "uo_out", "uio_in", "uio_out", "uio_oe", "ua",
                                      "ena",   "clk",    "rst_n",  "VGND",    "VDPWR",  "VAPWR"};

std::string golden(const std::string& rel) {
  return read_file(fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/TAPEOUT/cases" / rel);
}

}  // namespace

TEST_CASE("Black-box Verilog", "[cap:tapeout-shuttle-packages][req:Generated companion views]") {
  auto v = shuttle::write_verilog_blackbox("tt_um_x", analog_ports(), kOrder);
  REQUIRE(v.ok());
  CHECK(v.value().warnings.empty());
  CHECK(v.value().text ==
        "// Black-box module written by Hefesto shuttle export (Q-TAPEOUT-29).\n`default_nettype none\n\n"
        "module tt_um_x (\n"
        "    input  wire [7:0] ui_in,\n"
        "    output wire [7:0] uo_out,\n"
        "    inout  wire [0:0] ua,\n"
        "    inout  wire       VGND,\n"
        "    inout  wire       VDPWR\n"
        ");\nendmodule\n");
  // Without a template order: signals by name, then power pins.
  auto plain = shuttle::write_verilog_blackbox("m", analog_ports(), {});
  REQUIRE(plain.ok());
  CHECK(plain.value().text.find("[0:0] ua,\n    input  wire [7:0] ui_in,\n    output wire [7:0] uo_out,\n"
                                "    inout  wire       VDPWR,\n    inout  wire       VGND\n") != std::string::npos);
}

TEST_CASE("a bus with a missing bit stops the black box", "[cap:tapeout-shuttle-packages][req:Generated companion views]") {
  std::vector<shuttle::LayoutPort> ports{{"ui_in[0]", shuttle::PortDirection::input, false},
                                         {"ui_in[2]", shuttle::PortDirection::input, false}};
  auto v = shuttle::write_verilog_blackbox("tt_um_x", ports, kOrder);
  REQUIRE_FALSE(v.ok());
  CHECK(v.error().code == "TAPEOUT-SHUTTLE-317");
  CHECK(v.error().text.find("ui_in[1]") != std::string::npos);
  // Bits count from 0 (Q-TAPEOUT-158): a lone ua[1] misses ua[0].
  std::vector<shuttle::LayoutPort> lone{{"ua[1]", shuttle::PortDirection::inout, false}};
  CHECK(shuttle::write_verilog_blackbox("tt_um_x", lone, kOrder).error().text.find("ua[0]") != std::string::npos);
}

TEST_CASE("a port without class is written inout with a warning", "[cap:tapeout-shuttle-packages][req:Generated companion views]") {
  std::vector<shuttle::LayoutPort> ports{{"clk", std::nullopt, false}};
  auto v = shuttle::write_verilog_blackbox("tt_um_x", ports, kOrder);
  REQUIRE(v.ok());
  REQUIRE(v.value().warnings.size() == 1);
  CHECK(v.value().warnings.front().code == "TAPEOUT-SHUTTLE-316");
  CHECK(v.value().text.find("inout  wire       clk\n") != std::string::npos);
}

TEST_CASE("layout_ports reads the port labels with their classes", "[cap:tapeout-shuttle-packages][req:Generated companion views]") {
  Session session;
  db::CellDef& top = session.tt_top("tt_um_x");
  const auto ports = shuttle::layout_ports(top, builtin("tinytapeout-sky130A").layers.power_pins);
  REQUIRE(ports.size() == 45);
  CHECK(ports.front().name == "ui_in[0]");
  CHECK(ports.front().direction == shuttle::PortDirection::input);
  CHECK(ports.back().name == "VDPWR");
  CHECK(ports.back().power);
}

TEST_CASE("the package LEF marks only the power pins and copies the rest unchanged",
          "[cap:tapeout-shuttle-packages][req:Generated companion views]") {
  const std::vector<shuttle::PowerPin> pins{{"VGND", shuttle::PinUse::ground, false},
                                            {"VDPWR", shuttle::PinUse::power, false}};
  // USE after DIRECTION is replaced; a pin without USE gets it before its
  // first other statement; other pins, "PIN" inside a line and the text
  // between pins (D15: copied whole) are left as they are.
  const std::string lef =
      "MACRO tt_um_x\n  CLASS BLOCK ;\n"
      "  PIN VGND\n    DIRECTION INOUT ;\n    USE SIGNAL ;\n    PORT\n    END\n  END VGND\n"
      "  PIN ui_in[0]\n    DIRECTION INPUT ;\n    USE SIGNAL ;\n  END ui_in[0]\n"
      "  # a PIN VDPWR in a comment\n"
      "\tPIN VDPWR\n\t  DIRECTION INOUT ;\n\t  PORT\n\t  END\n\tEND VDPWR\n"
      "  OBS\n    LAYER met1 ;\n      RECT 0 0 1 1 ;\n  END\nEND tt_um_x";
  const std::string expected =
      "MACRO tt_um_x\n  CLASS BLOCK ;\n"
      "  PIN VGND\n    DIRECTION INOUT ;\n    USE GROUND ;\n    PORT\n    END\n  END VGND\n"
      "  PIN ui_in[0]\n    DIRECTION INPUT ;\n    USE SIGNAL ;\n  END ui_in[0]\n"
      "  # a PIN VDPWR in a comment\n"
      "\tPIN VDPWR\n\t  DIRECTION INOUT ;\n\t  USE POWER ;\n\t  PORT\n\t  END\n\tEND VDPWR\n"
      "  OBS\n    LAYER met1 ;\n      RECT 0 0 1 1 ;\n  END\nEND tt_um_x";
  CHECK(shuttle::mark_power_pins(lef, pins) == expected);
  CHECK(shuttle::mark_power_pins(lef + "\n", pins) == expected + "\n");
  CHECK(shuttle::mark_power_pins(lef, {}) == lef);
  CHECK(shuttle::mark_power_pins("", pins).empty());
  // USE before DIRECTION (the TAPEOUT-SHUTTLE-06 replay order) is replaced in place.
  CHECK(shuttle::mark_power_pins("PIN VGND\n  USE SIGNAL ;\n  DIRECTION INOUT ;\nEND VGND\n", pins) ==
        "PIN VGND\n  USE GROUND ;\n  DIRECTION INOUT ;\nEND VGND\n");
}

TEST_CASE("the gate-level netlist must carry the power pins", "[cap:tapeout-shuttle-packages][req:Generated companion views]") {
  const auto profile = builtin("chipfoundry-caravel");
  const std::string without = golden("TAPEOUT-SHUTTLE-10/input/verilog/gl/user_project_wrapper.v");
  REQUIRE_FALSE(without.empty());
  auto r = shuttle::check_gl_power_pins(without, "user_project_wrapper", profile.layers.power_pins);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "TAPEOUT-SHUTTLE-318");
  // TAPEOUT-SHUTTLE-10's hand oracle: exactly vccd1 and vssd1 (Q-TAPEOUT-160).
  CHECK(r.error().text.ends_with("lacks power pins: vccd1, vssd1"));
  const std::string with =
      "module user_project_wrapper (\n`ifdef USE_POWER_PINS\n    inout vccd1,\n    inout vssd1,\n`endif\n"
      "    input wb_clk_i\n);\nendmodule\n";
  CHECK(shuttle::check_gl_power_pins(with, "user_project_wrapper", profile.layers.power_pins).ok());
  CHECK(shuttle::check_gl_power_pins(with, "other_top", profile.layers.power_pins).error().code ==
        "TAPEOUT-SHUTTLE-319");
}

TEST_CASE("doc/info.json is merged as the program's generator writes it", "[cap:tapeout-shuttle-packages][req:IHP Open-Silicon-MPW metadata]") {
  const auto profile = builtin("ihp-openmpw");
  auto merged = ihp::merge("", ihp::MergeInput{"OPA", "1234", "A", "", ""}, profile);
  REQUIRE(merged.ok());
  CHECK(merged.value().text == golden("TAPEOUT-SHUTTLE-13/expected/program/info.json"));
  // pdk_version from the pin; existing values and unknown keys win (setdefault).
  const std::string existing = R"({"name": "OPA1234", "license": "MIT", "custom": {"x": 1}, "release": {"version": "v.2.0.0"}})";
  auto again = ihp::merge(existing, ihp::MergeInput{"OPA", "1234", "A", "abc123", ""}, profile);
  REQUIRE(again.ok());
  CHECK(again.value().text.starts_with("{\n  \"name\": \"OPA1234\",\n  \"license\": \"MIT\",\n  \"custom\": {"));
  CHECK(ihp::get(again.value(), "pdk_version") == "abc123");
  CHECK(ihp::get(again.value(), "license") == "MIT");
  CHECK(again.value().release_version == "v.2.0.0");
  CHECK(again.value().release.at("gds") == "release/v.2.0.0/gds");
  auto set = ihp::set(again.value().text, "trl", "3");
  REQUIRE(set.ok());
  CHECK(set.value().text.find("\"trl\": 3,") != std::string::npos);
  CHECK(ihp::propose_digits([n = 0U]() mutable { return n++ * 7U; }) == "0741");
}

TEST_CASE("Top cell mismatch", "[cap:tapeout-shuttle-packages][req:IHP Open-Silicon-MPW metadata]") {
  const auto profile = builtin("ihp-openmpw");
  auto info = ihp::merge(R"({"top_cell_name": "OPA4532"})", ihp::MergeInput{"OPA", "4532", "A", "", ""}, profile);
  REQUIRE(info.ok());
  const auto messages = ihp::validate(info.value(), "IHP__OPA4532", "opamp_top", profile);
  REQUIRE(messages.size() == 1);
  CHECK(messages.front().code == "TAPEOUT-SHUTTLE-243");
  CHECK(messages.front().text.find("OPA4532") != std::string::npos);
  CHECK(messages.front().text.find("opamp_top") != std::string::npos);
  CHECK(ihp::validate(info.value(), "IHP__OPA4532", "OPA4532", profile).empty());
}

TEST_CASE("IHP repository name, design type and release rules", "[cap:tapeout-shuttle-packages][req:IHP Open-Silicon-MPW metadata]") {
  const auto profile = builtin("ihp-openmpw");
  auto info = ihp::merge("", ihp::MergeInput{"OPA", "1234", "A", "", ""}, profile);
  REQUIRE(info.ok());
  for (const char* bad : {"IHP__XYZ1234", "OPA1234", "IHP__OPA12", "IHP__OPA12a4"}) {
    INFO(bad);
    const auto m = ihp::validate(info.value(), bad, "", profile);
    REQUIRE(m.size() == 1);
    CHECK(m.front().code == "TAPEOUT-SHUTTLE-242");
  }
  auto photonic = ihp::set(info.value().text, "design_type", "P");
  REQUIRE(photonic.ok());
  CHECK(ihp::validate(photonic.value(), "IHP__OPA1234", "", profile).front().code == "TAPEOUT-SHUTTLE-245");
  auto moved = ihp::set(info.value().text, "release.gds", "elsewhere");
  REQUIRE(moved.ok());
  CHECK(ihp::validate(moved.value(), "IHP__OPA1234", "", profile).front().code == "TAPEOUT-SHUTTLE-244");
  auto partial = ihp::read(R"({"name": "OPA1234"})");
  REQUIRE(partial.ok());
  CHECK_FALSE(partial.value().missing.empty());
}

TEST_CASE("doc/info.json over its limits is refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);  // both modes
    std::string deep(33, '[');
    deep += std::string(33, ']');
    CHECK(ihp::read("{\"a\": " + deep + "}").error().code == "TAPEOUT-SHUTTLE-240");
    CHECK(ihp::read("{\"a\": \"" + std::string(256 * 1024, 'x') + "\"}").error().code == "TAPEOUT-SHUTTLE-240");
    CHECK(ihp::read("[1, 2]").error().code == "TAPEOUT-SHUTTLE-241");
    CHECK(ihp::read("{\"a\": \"[[[[\"}").ok());  // brackets in strings do not nest
  }
}

TEST_CASE("Same names as the program", "[cap:tapeout-shuttle-packages][req:Reproduced program prechecks]") {
  const auto profile = builtin("tinytapeout-sky130A");
  // The port answers in another order and under its own ids.
  shuttle::SignoffSummary port;
  port.ready = true;
  for (auto it = profile.checks.rbegin(); it != profile.checks.rend(); ++it) {
    port.items.push_back(shuttle::SignoffItem{it->id, it->program_name, it->program_name, shuttle::CheckResult::pass,
                                              it->severity, false, {}});
  }
  shuttle::ScriptedSignoffPort scripted{port};
  auto ran = scripted.run(shuttle::SignoffRequest{}, shuttle::CancelToken{});
  REQUIRE(ran.ok());
  const auto mapped = shuttle::map_signoff(profile, ran.value(), "sky130A");
  REQUIRE(mapped.items.size() == profile.checks.size());
  CHECK(mapped.items[0].program_name == "Magic DRC");
  CHECK(mapped.items[1].program_name == "KLayout FEOL");
  CHECK(mapped.items[2].program_name == "KLayout BEOL");
  for (std::size_t i = 0; i < profile.checks.size(); ++i) {
    CHECK(mapped.items[i].program_name == profile.checks[i].program_name);
  }
  CHECK(mapped.ready);
  // ChipFoundry: pdnmulti does not apply to sky130A; external items are external.
  const auto cf = builtin("chipfoundry-caravel");
  const auto cf_mapped = shuttle::map_signoff(cf, shuttle::SignoffSummary{}, "sky130A");
  bool has_pdnmulti = false;
  for (const auto& item : cf_mapped.items) {
    has_pdnmulti = has_pdnmulti || item.program_name == "pdnmulti";
    if (item.program_name == "gpio_defines" || item.program_name == "oeb") {
      CHECK(item.result == shuttle::CheckResult::external);
      CHECK_FALSE(item.messages.empty());
    }
  }
  CHECK_FALSE(has_pdnmulti);
  CHECK(cf_mapped.items.back().program_name == "oeb");
}

TEST_CASE("Not ready summary", "[cap:tapeout-shuttle-packages][req:Submission readiness summary]") {
  const auto profile = builtin("tinytapeout-ihp-sg13g2");
  shuttle::SignoffSummary port;
  port.ready = true;
  for (const auto& c : profile.checks) {
    const bool drc = c.klayout.has_value() && c.program_name.find("DRC") != std::string::npos;
    port.items.push_back(shuttle::SignoffItem{c.id, c.program_name, c.program_name,
                                              drc ? shuttle::CheckResult::not_run : shuttle::CheckResult::pass,
                                              c.severity, false, {}});
  }
  const auto mapped = shuttle::map_signoff(profile, port, "ihp-sg13g2");
  CHECK_FALSE(mapped.ready);
  auto r = shuttle::build_readiness(profile, shuttle::ValidationReport{}, mapped, false, true);
  REQUIRE(r.ok());
  CHECK_FALSE(r.value().ready);
  CHECK(r.value().exit_status == shuttle::kExitNotReady);
  const auto lines = shuttle::summary_lines(profile, r.value(), mapped, "out", "abc");
  std::string text;
  for (const auto& l : lines) {
    text += l + "\n";
  }
  CHECK(text.find("ready: no, the package is not ready") != std::string::npos);
  CHECK(text.find("KLayout SG13G2 DRC (not-run): the program's CI runs it after the push") != std::string::npos);
}

TEST_CASE("Sign-off checklist not available", "[cap:tapeout-shuttle-packages][req:Submission readiness summary]") {
  for (const char* id : {"tinytapeout-sky130A", "tinytapeout-gf180mcuD", "tinytapeout-ihp-sg13g2",
                         "tinytapeout-ihp-sg13cmos5l", "chipfoundry-caravel", "waferspace-gf180mcu", "ihp-openmpw"}) {
    INFO(id);
    const auto profile = builtin(id);
    shuttle::StubSignoffPort stub;
    auto ran = stub.run(shuttle::SignoffRequest{"x.gds", "", "", profile, {}}, shuttle::CancelToken{});
    REQUIRE(ran.ok());
    const auto mapped = shuttle::map_signoff(profile, ran.value(), "");
    auto r = shuttle::build_readiness(profile, shuttle::ValidationReport{}, mapped, false, true);
    REQUIRE(r.ok());
    CHECK_FALSE(r.value().ready);
    const auto lines = shuttle::summary_lines(profile, r.value(), mapped, "out", "abc");
    bool said = false;
    for (const auto& l : lines) {
      said = said || l.find("sign-off checklist not available in this build") != std::string::npos;
    }
    CHECK(said);
  }
}

TEST_CASE("Unverified IHP area", "[cap:tapeout-shuttle-packages][req:Program sources and verification]") {
  const auto profile = builtin("ihp-openmpw");
  shuttle::SignoffSummary ready;
  ready.ready = true;
  auto r = shuttle::build_readiness(profile, shuttle::ValidationReport{}, ready, false, true);
  REQUIRE(r.ok());
  CHECK(r.value().ready);  // an unverified fact never blocks by itself
  CHECK(r.value().exit_status == shuttle::kExitReady);
  std::string text;
  for (const auto& l : shuttle::summary_lines(profile, r.value(), ready, "out", "abc")) {
    text += l + "\n";
  }
  CHECK(text.find("unverified: die-area limit (check against https://github.com/IHP-GmbH/Open-Silicon-MPW)") !=
        std::string::npos);
  // A draft is never ready; nothing written is exit status 2.
  CHECK_FALSE(shuttle::build_readiness(profile, {}, ready, true, true).value().ready);
  CHECK(shuttle::build_readiness(profile, {}, ready, false, false).value().exit_status == shuttle::kExitNothingWritten);
}
