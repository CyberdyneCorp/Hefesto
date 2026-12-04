// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Consistency checks 1-5, the GDS structure scan and pin mapping
// (openspec/changes/m10-digital-flow tasks.md 4.3, 4.5; Q-DIGITAL-6;
// unit replays of DF-IMP-06 and DF-IMP-08 on edited fixture copies).
//
// Owner: IMPORT (core workstream).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <vector>

#include "block_fixture.hpp"
#include "hefesto/digital/block/check/check.hpp"
#include "hefesto/digital/block/pins/pins.hpp"
#include "hefesto/gds/stream/io.hpp"

namespace digital = hefesto::digital;
using hefesto::digital::test::data;
using hefesto::digital::test::read_file;

#define CHECKS "[cap:digital-flow-block-import][req:Name and geometry consistency checks]"
#define PINS "[cap:digital-flow-block-import][req:Pin mapping]"

namespace {

constexpr std::int64_t kUm = 1'000'000;  // picometres per micron

digital::LefSummary spm_lef() {
  auto lef = digital::scan_lef(read_file(data("spm_final/lef/spm.lef")), {});
  REQUIRE(lef.ok());
  return lef.value();
}

digital::GdsSummary spm_gds() {
  hefesto::platform::LocalFileSystem fs;
  auto source = hefesto::gds::open_source(fs, data("spm_final/gds/spm.gds"));
  REQUIRE(source.ok());
  auto summary = digital::scan_gds(*source.value());
  REQUIRE(summary.ok());
  return summary.value();
}

// A one-structure GDS summary whose box is `box` (picometres).
digital::GdsSummary box_gds(const std::string& name, digital::PicoRect box) {
  digital::GdsSummary gds;
  digital::GdsStructure top;
  top.name = name;
  top.sha256 = std::string(64, '0');
  top.own_box = box;
  gds.structures.push_back(top);
  return gds;
}

}  // namespace

TEST_CASE("the LEF summary reads macros, pins, directions, uses and ports", PINS) {
  const digital::LefSummary lef = spm_lef();
  REQUIRE(lef.macros.size() == 1);
  const digital::LefMacro& m = lef.macros.front();
  CHECK(m.name == "spm");
  CHECK(m.has_size);
  CHECK(m.size_x == 100 * kUm);
  CHECK(m.size_y == 80 * kUm);
  REQUIRE(m.pins.size() == 6);
  CHECK(m.pins[0].name == "a");
  CHECK(m.pins[0].direction == digital::PinDirection::input);
  CHECK(m.pins[0].use == digital::PinUse::signal);
  CHECK(m.pins[0].ports.front().layer == "metal1");
  CHECK(m.pins[0].ports.front().rect == digital::PicoRect{0, 10 * kUm, 2 * kUm, 12 * kUm});
  CHECK(m.pins[2].direction == digital::PinDirection::output);
  CHECK(m.pins[3].name == "data[3]");
  CHECK(m.pins[4].use == digital::PinUse::power);
  CHECK(m.pins[5].use == digital::PinUse::ground);
  CHECK(m.obs.size() == 1);
  auto tristate = digital::scan_lef("MACRO t\n PIN z\n  DIRECTION OUTPUT TRISTATE ;\n  USE CLOCK ;\n END z\nEND t\n", {});
  REQUIRE(tristate.ok());
  CHECK(tristate.value().macros.front().pins.front().direction == digital::PinDirection::output_tristate);
  CHECK(tristate.value().macros.front().pins.front().use == digital::PinUse::clock);
}

TEST_CASE("the GDS scan finds tops, hashes structures and labels", CHECKS) {
  const digital::GdsSummary gds = spm_gds();
  CHECK(gds.db_unit_pm == 1000);
  REQUIRE(gds.find("spm") != nullptr);
  REQUIRE(gds.find("cell_a") != nullptr);
  CHECK(gds.is_top("spm"));
  CHECK_FALSE(gds.is_top("cell_a"));
  CHECK(gds.hierarchy("spm") == std::vector<std::string>{"spm", "cell_a"});
  CHECK(gds.find("spm")->sha256.size() == 64);
  CHECK(gds.find("spm")->labels.size() == 3);
  const auto box = gds.bbox("spm");
  REQUIRE(box.has_value());
  CHECK(*box == digital::PicoRect{0, 0, 100 * kUm, 80 * kUm});
  // Identical structures in another file hash the same (Q-DIGITAL-16).
  hefesto::platform::LocalFileSystem fs;
  auto ctrl_source = hefesto::gds::open_source(fs, data("ctrl_final/gds/ctrl.gds"));
  auto clash_source = hefesto::gds::open_source(fs, data("ctrl_clash/gds/ctrl.gds"));
  REQUIRE(ctrl_source.ok());
  REQUIRE(clash_source.ok());
  const auto ctrl = digital::scan_gds(*ctrl_source.value());
  const auto clash = digital::scan_gds(*clash_source.value());
  REQUIRE(ctrl.ok());
  REQUIRE(clash.ok());
  CHECK(ctrl.value().find("cell_a")->sha256 == gds.find("cell_a")->sha256);
  CHECK(clash.value().find("cell_a")->sha256 != gds.find("cell_a")->sha256);
}

TEST_CASE("GDS larger than the LEF box", CHECKS) {
  auto lef = digital::scan_lef("MACRO spm\n  ORIGIN 0 0 ;\n  SIZE 100 BY 80 ;\nEND spm\n", {});
  REQUIRE(lef.ok());
  const digital::GdsSummary gds = box_gds("spm", {0, 0, 100'200'000, 80 * kUm});
  digital::CheckInputs in{"spm", &lef.value(), &gds, {}, 5};
  const auto findings = digital::run_checks(in);
  REQUIRE(findings.size() == 1);
  CHECK(findings.front().check == 4);
  CHECK_FALSE(findings.front().error);  // the user MAY continue
  CHECK(findings.front().message == "the GDS extends 0.2 \xC2\xB5m beyond the LEF box on the right side");
  // One manufacturing grid of tolerance on each side.
  const digital::GdsSummary inside = box_gds("spm", {-5'000, 0, 100'005'000, 80 * kUm});
  in.gds = &inside;
  CHECK(digital::run_checks(in).empty());
}

TEST_CASE("Netlist module name differs", CHECKS) {
  const digital::LefSummary lef = spm_lef();
  digital::CheckInputs in{"spm", &lef, nullptr, {}, 5};
  in.texts["pnl"] = "module spm_top (a, b);\n  input a;\n  input b;\nendmodule\n";
  const auto findings = digital::run_checks(in);
  REQUIRE_FALSE(findings.empty());
  CHECK(findings.front().check == 3);
  CHECK_FALSE(findings.front().error);
  CHECK(findings.front().message.find("pnl") != std::string::npos);
  CHECK(findings.front().message.find("spm_top") != std::string::npos);
  const auto diagnostics = digital::check_diagnostics(findings);
  CHECK(diagnostics.front().code == "DIGITAL-BLOCK-007");
}

TEST_CASE("missing LEF macro and GDS top stop the import (checks 1 and 2, DF-IMP-06)", CHECKS) {
  const digital::LefSummary lef = spm_lef();
  const digital::GdsSummary gds = spm_gds();
  digital::CheckInputs in{"other", &lef, &gds, {}, 5};
  const auto findings = digital::run_checks(in);
  REQUIRE(findings.size() >= 2);
  CHECK(findings[0].check == 1);
  CHECK(findings[0].error);
  CHECK(findings[0].message.find("(it has spm)") != std::string::npos);
  CHECK(findings[1].check == 2);
  CHECK(findings[1].error);
  const auto diagnostics = digital::check_diagnostics(findings);
  CHECK(diagnostics[0].code == "DIGITAL-BLOCK-005");
  CHECK(diagnostics[1].code == "DIGITAL-BLOCK-006");
  digital::CheckInputs sub{"cell_a", &lef, &gds, {}, 5};
  const auto not_top = digital::run_checks(sub);
  REQUIRE(not_top.size() >= 2);
  CHECK(not_top[1].message.find("not a top") != std::string::npos);
}

TEST_CASE("every LEF pin must be a netlist port in canonical name[i] form (check 5)", CHECKS) {
  const digital::LefSummary lef = spm_lef();
  digital::CheckInputs in{"spm", &lef, nullptr, {}, 5};
  in.texts["pnl"] = read_file(data("spm_final/pnl/spm.pnl.v"));
  CHECK(digital::run_checks(in).empty());  // data[3] matches `input [3:3] data`
  in.texts["spice"] = ".subckt spm a b\n+ y data<3>\n.ends\n";
  const auto findings = digital::run_checks(in);
  REQUIRE(findings.size() == 1);
  CHECK(findings.front().check == 5);
  CHECK(findings.front().message == "LEF pins VPWR, VGND are not ports of spm in view spice");
  CHECK(digital::netlist_ports("vh", "`ifdef USE_POWER_PINS\nmodule spm(input [1:0] d, inout VPWR);\nendmodule\n",
                               "spm") == std::vector<std::string>{"d[1]", "d[0]", "VPWR"});
  CHECK(digital::declared_design("def", read_file(data("spm_final/def/spm.def"))) == "spm");
}

TEST_CASE("Bus pin with angle-bracket GDS label", PINS) {
  const digital::LefSummary lef = spm_lef();
  const digital::GdsSummary gds = spm_gds();
  const digital::PinMap map = digital::map_pins(lef.macros.front(), gds.find("spm")->labels, /*full=*/true);
  const digital::PinMapEntry* bus = map.find("data[3]");
  REQUIRE(bus != nullptr);
  CHECK(bus->port_name == "data<3>");
  CHECK(bus->labelled);
  CHECK(bus->index == 4);  // LEF PIN order, from 1
  CHECK(bus->direction == digital::PinDirection::input);
  CHECK(map.find("a")->labelled);
  CHECK(map.stray_labels == std::vector<std::string>{"stray"});  // stays a plain label
  CHECK(digital::canonical_pin_name("data<3>") == "data[3]");
  CHECK(digital::canonical_pin_name("\\data[3] ") == "data[3]");
  CHECK(digital::swap_brackets("data[3]") == "data<3>");
  CHECK(digital::swap_brackets("data<3>") == "data[3]");
  CHECK(digital::swap_brackets("a[1][2]") == "a[1][2]");  // only a single pair is swapped
}

TEST_CASE("Supply pins", PINS) {
  const digital::LefSummary lef = spm_lef();
  const digital::PinMap map = digital::map_pins(lef.macros.front(), {}, /*full=*/false);
  CHECK(map.supply_pins == std::vector<std::string>{"VPWR", "VGND"});
  CHECK(map.warnings.empty());  // the abstract representation builds every port from LEF geometry
}

TEST_CASE("a LEF pin without a GDS label is reported (DIGITAL-BLOCK-015, DF-IMP-08)", PINS) {
  const digital::LefSummary lef = spm_lef();
  const digital::GdsSummary gds = spm_gds();
  const digital::PinMap map = digital::map_pins(lef.macros.front(), gds.find("spm")->labels, /*full=*/true);
  REQUIRE(map.warnings.size() == 4);  // b, y, VPWR, VGND
  CHECK(map.warnings.front().code == "DIGITAL-BLOCK-015");
  CHECK(map.warnings.front().text.find("LEF pin b") != std::string::npos);
  CHECK(map.find("b")->port_name == "b");
  CHECK_FALSE(map.find("b")->labelled);
}

namespace {

std::vector<std::uint8_t> record(std::uint8_t type, std::uint8_t data_type, const std::vector<std::uint8_t>& payload) {
  std::vector<std::uint8_t> out{static_cast<std::uint8_t>((payload.size() + 4) >> 8U),
                                static_cast<std::uint8_t>((payload.size() + 4) & 0xFFU), type, data_type};
  out.insert(out.end(), payload.begin(), payload.end());
  return out;
}

std::vector<std::uint8_t> int4s(std::initializer_list<std::int32_t> values) {
  std::vector<std::uint8_t> out;
  for (const std::int32_t v : values) {
    const auto u = static_cast<std::uint32_t>(v);
    out.insert(out.end(), {static_cast<std::uint8_t>(u >> 24U), static_cast<std::uint8_t>(u >> 16U),
                           static_cast<std::uint8_t>(u >> 8U), static_cast<std::uint8_t>(u)});
  }
  return out;
}

}  // namespace

// Regression (fuzz_block_import, CI 47272171627): a huge UNITS database unit
// times a large coordinate overflowed int64 (UBSan); the unit is clamped to
// [1 pm, 1 um] and AREF offsets are scaled without overflow.
TEST_CASE("the GDS scan bounds the database unit and AREF arithmetic", CHECKS) {
  constexpr std::int32_t kMax = 2147483647;
  std::vector<std::uint8_t> gds;
  const auto add = [&](const std::vector<std::uint8_t>& r) { gds.insert(gds.end(), r.begin(), r.end()); };
  // UNITS: user unit 1e-3, database unit about 1e30 m.
  add(record(0x03, 5, {0x3E, 0x41, 0x89, 0x37, 0x4B, 0xC6, 0xA7, 0xF0, 0x5F, 0x0C, 0x9F, 0x2C, 0x9C, 0xD0, 0x46, 0x75}));
  add(record(0x05, 2, std::vector<std::uint8_t>(24, 0)));
  add(record(0x06, 6, {'l', 'f'}));
  add(record(0x08, 0, {}));
  add(record(0x10, 3, int4s({0, 0, kMax, 0, kMax, kMax, 0, kMax, 0, 0})));
  add(record(0x11, 0, {}));
  add(record(0x07, 0, {}));
  add(record(0x05, 2, std::vector<std::uint8_t>(24, 0)));
  add(record(0x06, 6, {'t', 'p'}));
  add(record(0x0B, 0, {}));
  add(record(0x12, 6, {'l', 'f'}));
  add(record(0x13, 2, {0x7F, 0xFF, 0x7F, 0xFF}));
  add(record(0x10, 3, int4s({-kMax, -kMax, kMax, -kMax, -kMax, kMax})));
  add(record(0x11, 0, {}));
  add(record(0x07, 0, {}));
  add(record(0x04, 0, {}));
  std::vector<std::byte> bytes(gds.size());
  std::transform(gds.begin(), gds.end(), bytes.begin(), [](std::uint8_t b) { return std::byte{b}; });
  hefesto::gds::MemorySource source{std::move(bytes)};
  auto summary = digital::scan_gds(source);
  REQUIRE(summary.ok());
  CHECK(summary.value().db_unit_pm == 1'000'000);
  CHECK(summary.value().bbox("tp").has_value());
}
