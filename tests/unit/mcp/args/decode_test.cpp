// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Argument decoding (m11-agent-mcp-server tasks.md 4.4; design D10;
// Q-AGENT-15).

#include <catch2/catch_test_macros.hpp>

#include "../../db/db_fixture.hpp"
#include "hefesto/cmd/coordinates.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/args/decode.hpp"
#include "server/server_fixture.hpp"

using namespace hefesto;
using namespace hefesto::mcp;

namespace {

#define UNITS_TAGS "[cap:agent-mcp-server][req:Argument units and coordinates]"

// An internal grid of 5 nm: one internal unit is s/e = 1/2 centimicron.
cmd::CoordinateUnits five_nm() {
  cmd::CoordinateUnits u;
  u.cif_scale = std::array<std::int64_t, 2>{1, 2};
  u.internal_per = 1;
  u.lambda_per = 1;
  return u;
}

Json args(std::string_view text) {
  return test::parse(text);
}

}  // namespace

TEST_CASE("Decimal read exactly", UNITS_TAGS) {
  const cmd::CoordinateUnits u = five_nm();
  const auto rect = tools::decode_rect(args("[0, 0, 0.1, 0.46]"), u);
  REQUIRE(rect.ok());
  CHECK(rect.value() == db::Rect{0, 0, 20, 92});
  // As `box values 0um 0um 0.1um 0.46um` gives.
  const cmd::DistanceRequest x{cmd::Axis::x, false, 1};
  CHECK(cmd::parse_distance("0.1um", u, x).value() == 20);
  CHECK(cmd::parse_distance("0.46um", u, x).value() == 92);
  // Values a double cannot hold exactly stay exact.
  CHECK(tools::decode_length(args("0.005"), u).value() == 1);
  CHECK(tools::decode_length(args("1.115"), u).value() == 223);
  CHECK(tools::decode_length(args("-2.5e-1"), u).value() == -50);
  CHECK(tools::decode_length(args("3"), u).value() == 600);
  CHECK(tools::decode_length(args("0.0050000000000000000001e3"), u).ok() == false);
}

TEST_CASE("Off-grid value refused", UNITS_TAGS) {
  const cmd::CoordinateUnits u = five_nm();
  const auto rect = tools::decode_rect(args("[0, 0, 0.0012, 0.46]"), u);
  REQUIRE_FALSE(rect.ok());
  CHECK(rect.error().code == codes::kOffGrid);
  CHECK(tools::decode_length(args("0.0025"), u).error().code == codes::kOffGrid);
  CHECK(tools::decode_length(args(R"("2.5nm")"), u).error().code == codes::kOffGrid);
  CHECK(tools::decode_length(args(R"("1.5i")"), u).error().code == codes::kOffGrid);
}

TEST_CASE("Unit strings", UNITS_TAGS) {
  cmd::CoordinateUnits u = five_nm();
  u.internal_per = 3;
  u.lambda_per = 2;
  CHECK(tools::decode_length(args(R"("10nm")"), u).value() == 2);
  CHECK(tools::decode_length(args(R"("0.46um")"), u).value() == 92);
  CHECK(tools::decode_length(args(R"(".5um")"), u).value() == 100);
  CHECK(tools::decode_length(args(R"("+1um")"), u).value() == 200);
  CHECK(tools::decode_length(args(R"("7i")"), u).value() == 7);
  CHECK(tools::decode_length(args(R"("4l")"), u).value() == 6);
  CHECK(tools::decode_length(args(R"("0.001mm")"), u).value() == 200);
  CHECK(tools::decode_length(args(R"("0.0001cm")"), u).value() == 200);
  CHECK(tools::decode_length(args(R"("3l")"), u).error().code == codes::kOffGrid);
  for (const char* bad : {R"("1")", R"("um")", R"("1 um")", R"("1+2um")", R"("1xx")", "true", "null", "[1]"}) {
    INFO(bad);
    CHECK(tools::decode_length(args(bad), u).error().code == codes::kOffGrid);
  }
  CHECK(tools::decode_length(args(R"("2g")"), u).error().code == codes::kOffGrid);  // no window grid
  u.grid = std::array<std::int64_t, 4>{0, 0, 10, 10};
  CHECK(tools::decode_length(args(R"("2g")"), u).value() == 20);
}

TEST_CASE("Out-of-range coordinates", UNITS_TAGS) {
  const cmd::CoordinateUnits u = five_nm();
  CHECK(tools::decode_length(args("6000000"), u).error().code == codes::kOutOfRange);
  CHECK(tools::decode_length(args("1e30"), u).error().code == codes::kOutOfRange);
  CHECK(tools::decode_length(args(R"("2000000000i")"), u).error().code == codes::kOutOfRange);
  CHECK(tools::decode_length(args("1e-40"), u).error().code == codes::kOffGrid);
  cmd::CoordinateUnits no_style;
  CHECK(tools::decode_length(args("1"), no_style).error().code == codes::kOffGrid);
}

TEST_CASE("Rectangles and points", UNITS_TAGS) {
  const cmd::CoordinateUnits u = five_nm();
  CHECK(tools::decode_rect(args("[2, 2, 0, 0]"), u).value() == db::Rect{0, 0, 400, 400});
  CHECK(tools::decode_rect(args("[0, 0, 0, 1]"), u).error().code == codes::kOffGrid);  // empty
  CHECK_FALSE(tools::decode_rect(args("[0, 0, 1]"), u).ok());
  CHECK(tools::decode_point(args(R"([1, "4i"])"), u).value() == db::Point{200, 4});
  CHECK_FALSE(tools::decode_point(args("{}"), u).ok());
}

TEST_CASE("Unknown layer", UNITS_TAGS) {
  const db::test::MtTech mt = *db::test::build_mt();
  CHECK(tools::decode_layers(args(R"("metal1")"), *mt.tech).value() == std::vector<std::string>{"metal1"});
  CHECK(tools::decode_layers(args(R"(["ndiff","via1"])"), *mt.tech).ok());
  CHECK(tools::decode_layers(args(R"("metal9")"), *mt.tech).error().code == codes::kUnknownLayer);
  CHECK(tools::decode_layers(args(R"(["metal1", 3])"), *mt.tech).error().code == codes::kUnknownLayer);
  CHECK(tools::decode_layers(args("5"), *mt.tech).error().code == codes::kUnknownLayer);
}

TEST_CASE("Cells, limits and cursors", "[cap:agent-mcp-server][req:MCP input limits]") {
  const db::test::MtTech mt = *db::test::build_mt();
  db::CellLibrary library;
  REQUIRE(library.create("inv", mt.tech->plane_count()).ok());
  CHECK(tools::decode_cell(args(R"("inv")"), &library).value() == "inv");
  CHECK(tools::decode_cell(args(R"("nand")"), &library).error().code == codes::kNoSuchCell);
  CHECK(tools::decode_cell(args(R"("nand")")).ok());
  CHECK(tools::decode_cell(args(R"("a b")")).error().code == codes::kOffGrid);
  CHECK(tools::decode_cell(args(R"("")")).error().code == codes::kOffGrid);
  CHECK(tools::decode_limit(Json(nullptr)).value() == 1000);
  CHECK(tools::decode_limit(args("10000")).value() == 10000);
  CHECK(tools::decode_limit(args("10001")).error().code == codes::kOutOfRange);
  CHECK(tools::decode_limit(args("0")).error().code == codes::kOutOfRange);
  CHECK(tools::decode_limit(args("2.5")).error().code == codes::kOutOfRange);
  const std::string cursor = Cursor{CursorKind::cells, "inv"}.encode();
  CHECK(tools::decode_cursor(Json(cursor), CursorKind::cells).value()->last_key == "inv");
  CHECK_FALSE(tools::decode_cursor(Json(nullptr), CursorKind::cells).value().has_value());
  CHECK(tools::decode_cursor(Json(cursor), CursorKind::labels).error().code == codes::kInvalidParams);
}

TEST_CASE("Structured coordinates are exact decimals", UNITS_TAGS) {
  const cmd::CoordinateUnits u = five_nm();
  CHECK(tools::format_microns(92, u) == "0.46");
  CHECK(tools::format_microns(-201, u) == "-1.005");
  CHECK(tools::format_microns(600, u) == "3");
  CHECK(tools::format_microns(0, u) == "0");
  CHECK(tools::coordinate_json(92, u) == Json{{"um", "0.46"}, {"iu", 92}});
  CHECK(tools::format_microns(7, cmd::CoordinateUnits{}) == "7i");
}
