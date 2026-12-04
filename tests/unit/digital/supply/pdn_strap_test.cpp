// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PDN_MACRO_CONNECTIONS output (tasks.md 5.4; Q-DIGITAL-31; golden
// DF-MS-03, DF-MS-11) and straight supply straps (tasks.md 5.5;
// Q-DIGITAL-34), both of digital-flow-mixed-signal "Supply hookup". Both are
// native: the PDN strings are the same with magic-compat ON and OFF.
// Owner: PLACE.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/db/plane.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/supply/supply.hpp"
#include "place/place_fixture.hpp"

namespace db = hefesto::db;
namespace digital = hefesto::digital;
using digital::test::PlaceSession;
using digital::test::Port;

namespace {

std::vector<Port> two_domain_ports() {
  return {
      {"vccd1", db::PortUse::power, "metal1", db::Rect{0, 900, 100, 1000}},
      {"vccd2", db::PortUse::power, "metal1", db::Rect{200, 900, 300, 1000}},
      {"vssd1", db::PortUse::ground, "metal1", db::Rect{0, 0, 100, 100}},
      {"vssd2", db::PortUse::ground, "metal1", db::Rect{200, 0, 300, 100}},
      {"clk", db::PortUse::signal, "metal2", db::Rect{900, 400, 1000, 500}},
  };
}

std::vector<std::string> pdn_value(PlaceSession& s) {
  return digital::pdn_macro_connections(s.editor, *s.top);
}

/// The metal1 area painted in `def` over `area`.
std::int64_t metal1_area(PlaceSession& s, const db::CellDef& def, const db::Rect& area) {
  const auto plane = s.editor.technology->home_plane(s.type("metal1"));
  REQUIRE(plane);
  std::int64_t total = 0;
  hefesto::tech::TypeMask m1;
  m1.set(s.type("metal1"));
  def.plane(*plane).enumerate(area, m1, [&](const db::TileView& t) {
    const db::Coord x0 = std::max(t.area.x0, area.x0);
    const db::Coord x1 = std::min(t.area.x1, area.x1);
    const db::Coord y0 = std::max(t.area.y0, area.y0);
    const db::Coord y1 = std::min(t.area.y1, area.y1);
    total += std::int64_t{x1 - x0} * (y1 - y0);
    return true;
  });
  return total;
}

}  // namespace

TEST_CASE("PDN_MACRO_CONNECTIONS output",
          "[cap:digital-flow-mixed-signal][req:Supply hookup][golden:DF-MS-03]") {
  PlaceSession s;
  db::CellDef* spm = s.block("pdn_a", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  s.place(*s.top, *spm, db::kIdentity, "u_spm.0");
  REQUIRE(s.run("block supply map u_spm.0 VPWR vccd1 VGND vssd1").ok());
  CHECK(pdn_value(s) == std::vector<std::string>{"^u_spm\\.0$ vccd1 vssd1 VPWR VGND"});
}

TEST_CASE("Two supply domains", "[cap:digital-flow-mixed-signal][req:Supply hookup][golden:DF-MS-11]") {
  PlaceSession s;
  db::CellDef* ctl = s.block("pdn_ctl", db::Rect{0, 0, 1000, 1000}, two_domain_ports());
  s.place(*s.top, *ctl, db::kIdentity, "u_ctl");
  CHECK(pdn_value(s) ==
        std::vector<std::string>{"^u_ctl$ vccd1 vssd1 vccd1 vssd1", "^u_ctl$ vccd2 vssd2 vccd2 vssd2"});
}

TEST_CASE("Unequal power and ground pins pair with the last pin and warn",
          "[cap:digital-flow-mixed-signal][req:Supply hookup][golden:DF-MS-11]") {
  PlaceSession s;
  const std::vector<Port> ports{
      {"vccd1", db::PortUse::power, "metal1", db::Rect{0, 900, 100, 1000}},
      {"vssd1", db::PortUse::ground, "metal1", db::Rect{0, 0, 100, 100}},
      {"vccd2", db::PortUse::power, "metal1", db::Rect{200, 900, 300, 1000}},
  };
  db::CellDef* b = s.block("pdn_odd", db::Rect{0, 0, 1000, 1000}, ports);
  s.place(*s.top, *b, db::kIdentity, "u_odd");
  const digital::PdnOutput out = digital::pdn_output(s.editor, *s.top);
  CHECK(out.entries ==
        std::vector<std::string>{"^u_odd$ vccd1 vssd1 vccd1 vssd1", "^u_odd$ vccd2 vssd1 vccd2 vssd1"});
  REQUIRE(out.warnings.size() == 1);
  CHECK(out.warnings[0].code == digital::codes::kPdnPairing);
  CHECK(out.warnings[0].severity == hefesto::diag::Severity::warning);
  CHECK(out.warnings[0].text.find("u_odd") != std::string::npos);
}

TEST_CASE("Entries are in instance-name byte order and escape the fixed set",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  CHECK(digital::escape_instance_regex(R"(a\.^$*+?()[]{}|z-_/)") ==
        R"(^a\\\.\^\$\*\+\?\(\)\[\]\{\}\|z-_/$)");
  PlaceSession s;
  db::CellDef* spm = s.block("pdn_b", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  s.place(*s.top, *spm, db::translation(0, 0), "u_b");
  s.place(*s.top, *spm, db::translation(2000, 0), "U_a");
  s.place(*s.top, *spm, db::translation(4000, 0), "u_a");
  const auto entries = pdn_value(s);
  REQUIRE(entries.size() == 3);
  CHECK(entries[0].starts_with("^U_a$"));
  CHECK(entries[1].starts_with("^u_a$"));
  CHECK(entries[2].starts_with("^u_b$"));
}

TEST_CASE("PDN output is identical with magic-compat ON and OFF (Q-DIGITAL-31 is native)",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  std::vector<std::vector<std::string>> outputs;
  for (const bool compat : {true, false}) {
    PlaceSession s{compat};
    db::CellDef* ctl = s.block("pdn_c", db::Rect{0, 0, 1000, 1000}, two_domain_ports());
    s.place(*s.top, *ctl, db::kIdentity, "u_ctl(0)");
    REQUIRE(s.run("block supply map u_ctl(0) vccd2 vdda2").ok());
    const auto r = s.run("block pdn");
    REQUIRE(r.ok());
    outputs.push_back(pdn_value(s));
    CHECK(r.value.to_string().find("vdda2") != std::string::npos);
  }
  CHECK(outputs[0] == outputs[1]);
  CHECK(outputs[0][1] == "^u_ctl\\(0\\)$ vdda2 vssd2 vccd2 vssd2");
}

TEST_CASE("block pdn is desktop-only", "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  PlaceSession s;
  digital::BlockStore& store = digital::block_store(s.editor);
  const digital::HostPlatform before = store.platform();
  store.set_platform(digital::HostPlatform::ipados);
  const auto r = s.run("block pdn");
  store.set_platform(before);
  CHECK_FALSE(r.ok());
  CHECK(digital::test::first_error_code(r) == "DIGITAL-BLOCK-011");
}

TEST_CASE("A straight strap from a supply pin to a rail is one undoable edit",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  PlaceSession s;
  db::CellDef* spm = s.block("strap_a", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  s.place(*s.top, *spm, db::translation(5000, 5000), "u_spm");
  s.paint(*s.top, "metal1", db::Rect{4000, 7000, 8000, 7100});  // the rail
  s.settle();
  // VPWR is (5000..5100, 5900..6000); the rail point (5050, 7050) is 0.005 um units: (25.25, 35.25) um.
  const auto r = s.run("block supply strap u_spm VPWR metal1 25.25 35.25");
  INFO(digital::test::texts(r));
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "5000 6000 5100 7050");
  CHECK(metal1_area(s, *s.top, db::Rect{5000, 6000, 5100, 7000}) == 100 * 1000);
  REQUIRE(s.run("undo").ok());
  CHECK(metal1_area(s, *s.top, db::Rect{5000, 6000, 5100, 7000}) == 0);
  CHECK(metal1_area(s, *s.top, db::Rect{4000, 7000, 8000, 7100}) == 4000 * 100);  // the rail stays
}

TEST_CASE("A strap that needs a bend is refused and nothing is drawn",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  PlaceSession s;
  db::CellDef* spm = s.block("strap_b", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  s.place(*s.top, *spm, db::translation(5000, 5000), "u_spm");
  const auto r = s.run("block supply strap u_spm VPWR metal1 30 35.25");  // beside the pin on neither axis
  CHECK_FALSE(r.ok());
  CHECK(digital::test::first_error_code(r) == "DIGITAL-PLACE-034");
  CHECK(metal1_area(s, *s.top, db::Rect{0, 0, 20000, 20000}) == 0);
  const auto inside = s.run("block supply strap u_spm VPWR metal1 25.25 29.75");
  CHECK(digital::test::first_error_code(inside) == "DIGITAL-PLACE-034");
}

TEST_CASE("A strap is at least the layer's minimum width",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  // magic-compat OFF fills the LEF route widths from the DRC rules on a 1:1 grid.
  PlaceSession s{false};
  const std::vector<Port> thin{{"VPWR", db::PortUse::power, "metal1", db::Rect{0, 990, 1, 1000}},
                               {"VGND", db::PortUse::ground, "metal1", db::Rect{0, 0, 100, 100}}};
  db::CellDef* b = s.block("strap_c", db::Rect{0, 0, 1000, 1000}, thin);
  s.place(*s.top, *b, db::translation(5000, 5000), "u_thin");
  const auto r = s.run("block supply strap u_thin VPWR metal1 25 35");
  INFO(digital::test::texts(r));
  REQUIRE(r.ok());
  // The pin is 1 unit wide; the strap grows to the metal1 minimum width (2) about it.
  CHECK(r.value.to_string() == "5000 6000 5002 7000");
}
