// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// validate() and request_warnings() (design D4, D13; Q-TAPEOUT-12, -41):
// positivity, grid snapping to the nearest larger on-grid size, `-exact`,
// minimum sizes and the input limits. validate() takes no magic-compat
// input: the rules are the same in both modes by construction; the console
// tests (cmd/command_test.cpp) run each rule once per mode.
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "sealring_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;

namespace {

sr::Recipe recipe(std::string_view name) {
  const auto recipes = sr::recipes_for_name(name);
  REQUIRE(recipes.size() == 1);
  return recipes[0];
}

sr::RingRequest request(std::string_view w, std::string_view h, bool outer = false, bool exact = false) {
  sr::RingRequest r;
  r.width = sr::parse_decimal(w).value();
  r.height = sr::parse_decimal(h).value();
  r.outer = outer;
  r.exact = exact;
  return r;
}

// The error of validating `r` for `name`: code and text.
std::pair<std::string, std::string> error(std::string_view name, const sr::RingRequest& r) {
  const auto checked = sr::validate(recipe(name), r);
  REQUIRE_FALSE(checked.ok());
  return {checked.error().code, checked.error().text};
}

}  // namespace

TEST_CASE("sky130 too small", "[cap:tapeout-seal-ring][req:Seal ring input validation]") {
  // fwidth = W + 12 >= 50 µm (nslots >= 0), so the chip itself >= 38 µm.
  const auto [code, text] = error("sky130A", request("20", "1000"));
  CHECK(code == "TAPEOUT-SEALRING-003");
  CHECK(text == "sky130A seal ring: chip width 20 µm is too small; the minimum chip width is 38 µm");
  CHECK(error("sky130A", request("1000", "37.995")).second ==
        "sky130A seal ring: chip height 37.995 µm is too small; the minimum chip height is 38 µm");
  CHECK(sr::validate(recipe("sky130A"), request("38", "38")).ok());
  // -outer: the outer edge itself >= 50 µm.
  CHECK(error("sky130A", request("49.995", "1000", true)).second ==
        "sky130A seal ring: outer width 49.995 µm is too small; the minimum outer width is 50 µm");
  CHECK(sr::validate(recipe("sky130A"), request("50", "50", true)).ok());
}

TEST_CASE("sizes must be positive", "[cap:tapeout-seal-ring][req:Seal ring input validation]") {
  for (const std::string_view name : {"sky130A", "ihp-sg13g2", "gf180mcuD"}) {
    INFO(name);
    CHECK(error(name, request("0", "100")).second == "invalid size \"0\": must be positive");
    CHECK(error(name, request("100", "-5")).second == "invalid size \"-5\": must be positive");
  }
}

TEST_CASE("off-grid sizes snap to the nearest larger on-grid size", "[cap:tapeout-seal-ring][req:Seal ring input validation]") {
  // The 5 nm grid of every recipe is 5000 units of 10^-6 µm.
  const auto snapped = sr::validate(recipe("sky130A"), request("1000.0049", "1000.001"));
  REQUIRE(snapped.ok());
  CHECK(snapped.value().width.to_string() == "1000.005");
  CHECK(snapped.value().height.to_string() == "1000.005");
  const auto on_grid = sr::validate(recipe("gf180mcuD"), request("3880", "5070.005"));
  REQUIRE(on_grid.ok());
  CHECK(on_grid.value().width.to_string() == "3880");
  CHECK(on_grid.value().height.to_string() == "5070.005");
  // -exact keeps the size as typed (Q-TAPEOUT-12, reference parity).
  const auto exact = sr::validate(recipe("sky130A"), request("1000.0049", "1000", false, true));
  REQUIRE(exact.ok());
  CHECK(exact.value().width.to_string() == "1000.0049");
}

TEST_CASE("Option -exact warns when the sky130 quadrants misalign", "[cap:tapeout-seal-ring][req:Seal ring input validation]") {
  // W = 1000.0075: fwidth = 1012.0075; swidth = round(101200.75) = 101201,
  // dwidth = trunc(202401.5) = 202401 != 2 * 101201 = 202402.
  const auto r = request("1000.0075", "1000", false, true);
  const auto warnings = sr::request_warnings(recipe("sky130A"), r);
  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].code == "TAPEOUT-SEALRING-004");
  CHECK(warnings[0].severity == hefesto::diag::Severity::warning);
  CHECK(warnings[0].text ==
        "-exact size 1000.0075 x 1000 µm: dwidth 202401 != 2*swidth 101201: the mirrored seal ring quadrants are "
        "misaligned by 5 nm (as the reference generator's)");
  // W = 1000.0049 (TAPEOUT-SEAL-03): 101200.49 -> 101200, 202400.98 -> 202400: aligned.
  CHECK(sr::request_warnings(recipe("sky130A"), request("1000.0049", "1000", false, true)).empty());
  // Other recipes never warn.
  CHECK(sr::request_warnings(recipe("gf180mcuD"), request("1000.0075", "1000", false, true)).empty());
}

TEST_CASE("Die too large", "[cap:tapeout-seal-ring][req:Seal ring input limits]") {
  // sky130: W + 12 <= 50 000 µm.
  const auto [code, text] = error("sky130A", request("60000", "1000"));
  CHECK(code == "TAPEOUT-SEALRING-040");
  CHECK(text == "die side 60012 µm exceeds the 50 000 µm limit");
  CHECK(sr::validate(recipe("sky130A"), request("49988", "49988")).ok());
  // Snapping up can cross the limit: 49988.001 -> 49988.005 -> 50000.005.
  CHECK(error("sky130A", request("49988.001", "10")).first == "TAPEOUT-SEALRING-040");
  CHECK(sr::validate(recipe("sky130A"), request("50000", "50000", true)).ok());
  CHECK(error("sky130A", request("50000.005", "1000", true)).second ==
        "die side 50000.005 µm exceeds the 50 000 µm limit");
  // gf180mcu: W + 2 x 26 µm.
  CHECK(sr::validate(recipe("gf180mcuD"), request("49948", "100")).ok());
  CHECK(error("gf180mcuD", request("49948.005", "100")).first == "TAPEOUT-SEALRING-040");
  // ihp-sg13g2: (u2i(W) + u2i(10.8) + 4280) x 5 nm.
  CHECK(sr::validate(recipe("ihp-sg13g2"), request("49967.8", "100")).ok());
  CHECK(error("ihp-sg13g2", request("49967.805", "100")).second ==
        "die side 50000.005 µm exceeds the 50 000 µm limit");
}

TEST_CASE("IHP separation and minimum", "[cap:tapeout-seal-ring][req:Seal ring input validation]") {
  auto r = request("1000", "1000");
  r.separation = sr::parse_decimal("1000").value();
  CHECK(sr::validate(recipe("ihp-sg13g2"), r).ok());
  r.separation = sr::parse_decimal("1000.000001").value();
  CHECK(error("ihp-sg13g2", r).second == "separation 1000.000001 µm is outside 0..1000 µm");
  r.separation = sr::parse_decimal("-1").value();
  CHECK(error("ihp-sg13g2", r).first == "TAPEOUT-SEALRING-040");
  // iwidth = u2i(W) + u2i(10.8) must reach 7001 (iwidth - 7000 > 0, and the
  // outer side iwidth + 4280 at least two corner spans of 5640): W >= 24.205.
  CHECK(error("ihp-sg13g2", request("24.2", "1000")).second ==
        "ihp-sg13g2 seal ring: padframe width 24.2 µm is too small; the minimum padframe width is 24.205 µm");
  CHECK(sr::validate(recipe("ihp-sg13g2"), request("24.205", "24.205")).ok());
}

TEST_CASE("gf180mcu outer size must exceed the ring", "[cap:tapeout-seal-ring][req:Seal ring input validation]") {
  CHECK(error("gf180mcuD", request("52", "100", true)).second == "gf180mcuD seal ring: 52 µm is too small for the ring");
  CHECK(sr::validate(recipe("gf180mcuD"), request("52.005", "100", true)).ok());
}

TEST_CASE("an on-grid size whose quadrants misalign warns too", "[cap:tapeout-seal-ring][req:Seal ring input validation]") {
  // Q-TAPEOUT-71 (a), both modes (request_warnings has no compat input): W =
  // 1000.005 is on the 5 nm grid; fwidth = 1012.005, swidth =
  // round(101200.5) = 101200 (half to even), dwidth = trunc(202401.0) =
  // 202401 != 202400. The geometry stays the reference's.
  const auto warnings = sr::request_warnings(recipe("sky130A"), request("1000.005", "1000"));
  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].code == "TAPEOUT-SEALRING-004");
  CHECK(warnings[0].text ==
        "size 1000.005 x 1000 µm: dwidth 202401 != 2*swidth 101200: the mirrored seal ring quadrants are misaligned "
        "by 5 nm (as the reference generator's)");
  // A size that rounds the same way both times does not warn.
  CHECK(sr::request_warnings(recipe("sky130A"), request("1000.01", "1000")).empty());
}
