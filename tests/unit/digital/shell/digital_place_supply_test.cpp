// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Place Block dialog, the Supply panel and the halo overlay
// (openspec/changes/m10-digital-flow task 7.3; board docs/design/mockups/
// DigitalBlocks.dc.html pins 7-9, 11), headless over a fake service.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "fake_digital_service.hpp"
#include "hefesto/render/camera.hpp"
#include "hefesto/shell/digital_halo_overlay.hpp"
#include "hefesto/shell/digital_place_model.hpp"
#include "hefesto/shell/digital_supply_model.hpp"

using namespace hefesto;
using namespace hefesto::shell::digital;
using hefesto::shell::digital::test::FakeDigitalService;

#define PLACE_REQ "[cap:digital-flow-mixed-signal][req:Placing block instances]"
#define SUPPLY_REQ "[cap:digital-flow-mixed-signal][req:Supply hookup]"
#define HALO_REQ "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]"

namespace {

/// The core's answer of the "Off-grid position" scenario (grid 0.005 µm).
PlacementResult off_grid(const PlacementRequest& r) {
  if (r.x_um != "10.0025") return {};
  PlacementResult out;
  out.result.ok = false;
  out.result.findings = {{"DIGITAL-PLACE-001", Severity::error,
                          "(10.0025, 0) µm is off the 0.005 µm manufacturing grid; nearest: (10.000, 0) and "
                          "(10.005, 0) µm"}};
  out.nearest = {{"10.000", "0"}, {"10.005", "0"}};
  return out;
}

void spm_supply(FakeDigitalService& s) {
  s.supply["u_spm"] = {{"VPWR", "power", "VPWR", true}, {"VGND", "ground", "VGND", true}};
  s.supply["u_ctl"] = {{"vccd1", "power", "vccd1", true}};
}

}  // namespace

TEST_CASE("Place Block defaults, orientation picker and the echoed command", PLACE_REQ) {
  FakeDigitalService s;
  DigitalPlaceModel m(s);
  m.open("spm");
  CHECK(m.request().instance == "u_spm_2");
  CHECK(m.request().orientation == "N");
  m.set_x("100");
  m.set_y("50");
  REQUIRE(m.set_orientation("S"));
  const auto options = m.orientation_options();
  REQUIRE(options.size() == 8);
  CHECK(options[1] == std::pair<std::string, bool>{"S", true});
  CHECK_FALSE(options[0].second);
  CHECK(m.command() == "block place spm 100 50 S -name u_spm_2");
  REQUIRE(m.place().ok);
  REQUIRE(s.place_calls.size() == 1);
  CHECK(s.place_calls[0] == PlacementRequest{"spm", "100", "50", "S", "u_spm_2"});
}

TEST_CASE("MACROS orientation aliases map to their DEF names", PLACE_REQ) {
  FakeDigitalService s;
  DigitalPlaceModel m(s);
  m.open("spm");
  const std::vector<std::pair<std::string, std::string>> aliases{{"R0", "N"},   {"MY", "FN"},  {"R90", "W"},
                                                                 {"MXR90", "FW"}, {"R180", "S"}, {"MX", "FS"},
                                                                 {"R270", "E"}, {"MYR90", "FE"}};
  for (const auto& [alias, def] : aliases) {
    REQUIRE(m.set_orientation(alias));
    CHECK(m.request().orientation == def);
  }
  CHECK_FALSE(m.set_orientation("R45"));
  CHECK(m.request().orientation == "FE");
}

TEST_CASE("an off-grid position is refused with the nearest positions as buttons", PLACE_REQ) {
  FakeDigitalService s;
  s.placer = off_grid;
  DigitalPlaceModel m(s);
  m.open("spm");
  m.set_x("10.0025");
  m.set_y("0");
  CHECK_FALSE(m.place().ok);
  CHECK(m.refusal() ==
        "■ DIGITAL-PLACE-001 (10.0025, 0) µm is off the 0.005 µm manufacturing grid; nearest: (10.000, 0) and "
        "(10.005, 0) µm");
  REQUIRE(m.nearest().size() == 2);
  CHECK(m.nearest()[0].label == "Use (10.000, 0)");
  CHECK(m.nearest()[1].label == "Use (10.005, 0)");
  CHECK_FALSE(m.can_place());
  CHECK_FALSE(m.place().ok);
  CHECK(s.place_calls.size() == 1);  // Place stays disabled until the position changes
  REQUIRE(m.use_nearest(1));
  CHECK(m.request().x_um == "10.005");
  CHECK(m.refusal().empty());
  REQUIRE(m.place().ok);
  CHECK(s.place_calls.size() == 2);
}

TEST_CASE("the position fields accept exact decimals only", PLACE_REQ) {
  CHECK(is_decimal("100"));
  CHECK(is_decimal("-2.5"));
  CHECK(is_decimal("10.0025"));
  CHECK_FALSE(is_decimal("1e3"));
  CHECK_FALSE(is_decimal("1."));
  CHECK_FALSE(is_decimal(".5"));
  CHECK_FALSE(is_decimal(""));
  FakeDigitalService s;
  DigitalPlaceModel m(s);
  m.open("spm");
  m.set_x("1e3");
  CHECK(m.field_error().starts_with("■ Position must be a decimal"));
  CHECK_FALSE(m.place().ok);
  CHECK(s.place_calls.empty());
}

TEST_CASE("supply map edits are one request (one undo group) on Apply", SUPPLY_REQ) {
  FakeDigitalService s;
  spm_supply(s);
  DigitalSupplyModel m(s);
  m.refresh();
  CHECK(m.instances() == std::vector<std::string>{"u_ctl", "u_spm"});
  m.select_instance("u_spm");
  REQUIRE(m.rows().size() == 2);
  CHECK(m.apply().ok);
  CHECK(s.supply_calls.empty());  // nothing staged, nothing sent
  REQUIRE(m.edit("VPWR", "vccd1"));
  REQUIRE(m.edit("VGND", "vssd1"));
  CHECK_FALSE(m.edit("nosuch", "x"));
  CHECK(m.rows()[0].edited);
  CHECK(m.rows()[0].net == "vccd1");
  CHECK(m.map_command() == "block supply map u_spm VPWR vccd1 VGND vssd1");
  REQUIRE(m.apply().ok);
  REQUIRE(s.supply_calls.size() == 1);
  CHECK(s.supply_calls[0] == SupplyEdit{"u_spm", {{"VPWR", "vccd1"}, {"VGND", "vssd1"}}});
  CHECK_FALSE(m.has_edits());
  CHECK(m.rows()[0].net == "vccd1");
  CHECK_FALSE(m.rows()[0].is_default);
  // An edit back to the current net is dropped.
  REQUIRE(m.edit("VPWR", "vdda1"));
  REQUIRE(m.edit("VPWR", "vccd1"));
  CHECK_FALSE(m.has_edits());
}

TEST_CASE("Copy PDN entries gives the PDN_MACRO_CONNECTIONS lines and their warnings", SUPPLY_REQ) {
  FakeDigitalService s;
  DigitalSupplyModel m(s);
  CHECK(m.pdn_text().empty());
  CHECK(m.pdn_lines() == std::vector<std::string>{"◆ No block supply pins to connect in the edit cell."});
  s.pdn = {"u_spm vccd1 vssd1 VPWR VGND", "u_ctl vccd1 vssd1 VPWR VGND"};
  s.pdn_warnings = {Finding{"DIGITAL-PLACE-031", Severity::warning, "u_ctl: 2 power pins, 1 ground pin"}};
  CHECK(m.pdn_text() == "u_spm vccd1 vssd1 VPWR VGND\nu_ctl vccd1 vssd1 VPWR VGND\n");
  CHECK(m.pdn_lines() == std::vector<std::string>{"▲ DIGITAL-PLACE-031 u_ctl: 2 power pins, 1 ground pin",
                                                  "● 2 PDN_MACRO_CONNECTIONS entries copied"});
}

TEST_CASE("canvas picks: the selected block instance and the box centre", SUPPLY_REQ) {
  FakeDigitalService s;
  spm_supply(s);
  DigitalSupplyModel m(s);
  m.refresh();
  CHECK_FALSE(m.use_selection());
  CHECK(m.pdn_lines() == std::vector<std::string>{"◆ Select a block instance on the canvas first."});
  s.picked = "u_spm";
  CHECK(m.use_selection());
  CHECK(m.instance() == std::optional<std::string>{"u_spm"});
  CHECK_FALSE(m.use_box_point());
  s.box_centre = std::pair<std::string, std::string>{"12.5", "-0.005"};
  CHECK(m.use_box_point());
  CHECK(m.strap().x_um == "12.5");
  CHECK(m.strap().y_um == "-0.005");
}

TEST_CASE("supply check results are shown with their codes", SUPPLY_REQ) {
  FakeDigitalService s;
  spm_supply(s);
  s.check_findings = {{"DIGITAL-PLACE-005", Severity::error, "u_spm/VPWR is connected to vdda1 instead of vccd1"},
                      {"DIGITAL-PLACE-004", Severity::warning, "u_ctl/vccd2 is not connected"}};
  DigitalSupplyModel m(s);
  m.refresh();
  m.run_check();
  CHECK(m.check_lines() ==
        std::vector<std::string>{"■ DIGITAL-PLACE-005 u_spm/VPWR is connected to vdda1 instead of vccd1",
                                 "▲ DIGITAL-PLACE-004 u_ctl/vccd2 is not connected"});
}

TEST_CASE("the strap action is one request and shows a bend refusal", SUPPLY_REQ) {
  FakeDigitalService s;
  spm_supply(s);
  DigitalSupplyModel m(s);
  m.refresh();
  m.select_instance("u_spm");
  CHECK_FALSE(m.can_draw_strap());
  m.set_strap_pin("VPWR");
  m.set_strap_layer("met4");
  m.set_strap_point("112.5", "40");
  REQUIRE(m.can_draw_strap());
  CHECK(m.strap_command() == "block supply strap u_spm VPWR met4 112.5 40");
  REQUIRE(m.draw_strap().ok);
  REQUIRE(s.strap_calls.size() == 1);
  CHECK(s.strap_calls[0] == StrapRequest{"u_spm", "VPWR", "met4", "112.5", "40"});
  s.strap_result = {false, {{"DIGITAL-PLACE-034", Severity::error, "a strap from VPWR to (112.5, 46) needs a bend"}}};
  m.set_strap_point("112.5", "46");
  CHECK_FALSE(m.draw_strap().ok);
  CHECK(m.strap_lines() == std::vector<std::string>{"■ DIGITAL-PLACE-034 a strap from VPWR to (112.5, 46) needs a bend"});
  m.set_strap_pin("nosuch");
  CHECK_FALSE(m.draw_strap().ok);
  CHECK(s.strap_calls.size() == 2);
}

TEST_CASE("the halo overlay draws the provider's non-zero halos when shown", HALO_REQ) {
  set_halo_provider([] {
    return std::vector<HaloOutline>{{"u_spm", db::Rect{0, 0, 100, 80}, db::Rect{-10, -10, 110, 90}},
                                    {"u_ctl", db::Rect{200, 0, 300, 80}, db::Rect{200, 0, 300, 80}}};
  });
  set_halo_shown(false);
  render::Camera camera(0.0, 0.0, 1.0);
  CHECK(halo_overlay_pixels(camera, 1.0).empty());
  set_halo_shown(true);
  CHECK(halo_shown());
  const std::vector<HaloPixels> px = halo_overlay_pixels(camera, 1.0);
  REQUIRE(px.size() == 1);  // u_ctl's halo is zero
  CHECK(px[0].instance == "u_spm");
  CHECK(px[0].rect.w == 120.0);
  CHECK(px[0].rect.h == 100.0);
  set_halo_provider(nullptr);
  CHECK(halo_overlay_pixels(camera, 1.0).empty());
  set_halo_shown(false);
}
