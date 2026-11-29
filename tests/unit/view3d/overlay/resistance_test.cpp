// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The resistance-network overlay (task 15.3): "Resistance network edges
// with values" on the captured Magic `.res.ext` of NL-RES-01 (the extracted
// inverter-and-wire cell) and NL-SIM-05, magic-compat ON and OFF.
//
// Owner: OVERLAY (round 7).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/view3d/overlay/resistance.hpp"
#include "overlay_fixture.hpp"

namespace ov = hefesto::view3d::overlay;
namespace ef = hefesto::extflat;
using Catch::Approx;
using ov::test::OverlaySession;

namespace {

constexpr const char* kTags = "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]";

ef::OverlayRecord record(std::vector<std::string> tokens) {
  return ef::OverlayRecord{std::move(tokens), 1};
}

}  // namespace

TEST_CASE("Resistance network edges with values: every resistor of NL-RES-01's .res.ext", kTags) {
  std::vector<ov::OverlayEdge> edges[2];
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    o.s.file("wire.res.ext", ov::test::nl_res01("expected/collected/wire.res.ext"));
    ov::ResistanceOptions options;
    options.magic_compat = compat;
    const auto read = ov::read_resistance(o.ctx, "wire", options);
    REQUIRE(read.ok());
    const ov::ResistanceNetwork& net = read.value();
    CHECK(net.resist_scale == 1000.0);
    REQUIRE(net.nodes.size() == 4);
    CHECK(net.nodes[0].name == "out.t2");
    CHECK(net.nodes[0].location == hefesto::db::Point{402, 21});
    CHECK(net.nodes[0].cap_fF == Approx(13.0505));
    REQUIRE(net.edges.size() == 3);
    CHECK(net.malformed == 0);

    ov::GeometryOptions geo;
    geo.magic_compat = compat;
    const ov::OverlayScene scene = ov::resistance_scene(OverlaySession::mesh(), o.s.editor,
                                                        OverlaySession::window("wire"), net, nullptr, geo);
    CHECK(scene.kind == ov::OverlayKind::resistance_network);
    REQUIRE(scene.edges.size() == 3);  // every network edge is shown
    CHECK(scene.edges[0].value == Approx(1.125));
    CHECK(scene.edges[1].value == Approx(9.63333));
    CHECK(scene.edges[2].value == Approx(22.3667));
    CHECK(scene.edges[0].label == "1.12 Ω");
    CHECK(scene.edges[1].label == "9.63 Ω");
    CHECK(scene.edges[2].label == "22.4 Ω");
    // out.t0 (2, 12) to out.t1 (8, 7), at the node centres.
    CHECK(scene.edges[0].x0 == 2.5F);
    CHECK(scene.edges[0].y0 == 12.5F);
    CHECK(scene.edges[0].x1 == 8.5F);
    CHECK(scene.edges[0].y1 == 7.5F);
    CHECK(scene.edges[0].z0 == scene.edges[0].z1);  // Magic's type 0: both at the top of the stack
    CHECK(scene.legend.unit == "Ω");
    CHECK(scene.legend.min == Approx(1.125));
    CHECK(scene.legend.max == Approx(22.3667));
    CHECK(scene.edges[2].rgb == ov::heat_map().stops.back());
    CHECK(scene.edge_values == std::vector<std::size_t>{0, 1, 2});
    CHECK(scene.notice.empty());
    edges[compat ? 0 : 1] = scene.edges;
  }
  CHECK(edges[0] == edges[1]);
}

TEST_CASE("Resistance network edges with values: an endpoint that kept the net's name is placed by the .ext", kTags) {
  OverlaySession o(true);
  o.load_wire();
  o.s.file("inv.res.ext", extcmd_test::read_source("tests/golden/NETLIST/cases/NL-SIM-05/input/inv.res.ext"));
  const auto read = ov::read_resistance(o.ctx, "inv");
  REQUIRE(read.ok());
  REQUIRE(read.value().edges.size() == 1);
  CHECK(read.value().edges[0].ohms == Approx(12.3));  // scale 1000: R x 1000 mohm
  const auto window = OverlaySession::window("wire");
  const ov::OverlayScene unplaced = ov::resistance_scene(OverlaySession::mesh(), o.s.editor, window, read.value());
  CHECK(unplaced.edges.empty());
  CHECK(unplaced.notice == "1 resistors name a node with no position.");
  ov::CapacitanceData ext;
  ext.nodes.push_back(ov::CapNode{"out", "metal1", hefesto::db::Point{4, 6}, 1.0, false});
  const ov::OverlayScene placed = ov::resistance_scene(OverlaySession::mesh(), o.s.editor, window, read.value(), &ext);
  REQUIRE(placed.edges.size() == 1);
  CHECK(placed.edges[0].x0 == 4.5F);
  CHECK(placed.edges[0].y0 == 6.5F);
  CHECK(placed.edges[0].x1 == 10.5F);
  CHECK(placed.edges[0].label == "12.3 Ω");
  CHECK(placed.edges[0].z0 != placed.edges[0].z1);  // metal1's middle against the top of the stack
}

TEST_CASE("Resistance network edges with values: record parsing", kTags) {
  const std::vector<ef::OverlayRecord> records{
      record({"scale", "1", "1", "1"}),
      record({"killnode", "a"}),
      record({"rnode", "a.t0", "0", "1000", "0", "0", "0"}),
      record({"rnode", "a.n0", "0", "500", "50", "0", "metal1"}),
      record({"resist", "a.t0", "a.n0", "2000"}),
      record({"device", "mosfet", "nfet", "0", "0", "1", "1"}),
  };
  const ov::ResistanceNetwork net = ov::parse_resistance(records);
  REQUIRE(net.nodes.size() == 2);
  CHECK(net.nodes[1].layer == "metal1");
  CHECK(net.nodes[1].cap_fF == Approx(0.5));
  REQUIRE(net.edges.size() == 1);
  CHECK(net.edges[0].ohms == Approx(2.0));  // resistScale 1: 2000 mohm
  CHECK(net.malformed == 0);
  CHECK_FALSE(net.truncated);
}
