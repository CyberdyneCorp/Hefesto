// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 R7 (SIMLAYOUT): which paint at a point is the node (sim::LayoutSelection
// type and also_on), and sim::segment_sizes, the width and thickness of
// `extresist` resistor segments measured on the layout (simulation-ui-and-
// crossprobe "Data feed to 3D overlays"; the `.res.ext` overlay keeps no
// resistor geometry).
//
// Owner: SIMPROBE (SIMLAYOUT, M9 R7).

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>
#include <vector>

#include "hefesto/sim/probe/probe.hpp"
#include "probe_fixture.hpp"

namespace sim = hefesto::sim;
namespace db = hefesto::db;
using hefesto::test::simprobe::Layout;

namespace {

/// Poly `p` under metal1 `m` at (5,1) (two planes, not connected), and a
/// metal1 strip `m` reaching (50,1) where there is no poly.
db::CellDef& two_paints(Layout& l) {
  db::CellDef& top = l.cell("top");
  l.paint(top, "poly", {0, 0, 10, 2});
  l.label(top, "p", "poly", {1, 1, 1, 1});
  l.paint(top, "metal1", {0, 0, 60, 2});
  l.label(top, "m", "metal1", {55, 1, 55, 1});
  return top;
}

}  // namespace

TEST_CASE("A point with two paints is named on the first plane's without a hint",
          "[cap:irsim-interface][req:Hierarchical node names]") {
  Layout l;
  const db::CellDef& top = two_paints(l);
  CHECK(l.name(l.select(top, {}, {5, 1})) == "p");
}

TEST_CASE("The netlister's layer picks the paint a node is named on",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Layout l;
  const db::CellDef& top = two_paints(l);
  sim::LayoutSelection s = l.select(top, {}, {5, 1});
  s.type = "metal1";
  CHECK(l.name(s) == "m");
  s.type = "nosuchtype";  // unknown: the first paint, as without a hint
  CHECK(l.name(s) == "p");
}

TEST_CASE("Further points of the node pick the paint a node is named on",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Layout l;
  const db::CellDef& top = two_paints(l);
  sim::LayoutSelection s = l.select(top, {}, {5, 1});
  s.also_on = {sim::LayoutPoint{{}, {50, 1}}};
  CHECK(l.name(s) == "m");
  s.also_on = {sim::LayoutPoint{{}, {500, 1}}};  // no paint reaches it: the first paint
  CHECK(l.name(s) == "p");
}

TEST_CASE("Segment sizes are measured across the conductor along the segment",
          "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]") {
  Layout l;
  db::CellDef& top = l.cell("top");
  // An L: a 4-unit east-west wire and a 6-unit north-south wire, a via at
  // the far end (a contact is never the conductor).
  l.paint(top, "metal1", {0, 0, 100, 4});
  l.paint(top, "metal1", {100, 0, 106, 50});
  l.paint(top, "via", {100, 50, 106, 56});
  const sim::LayoutSelection s = l.select(top, {}, {1, 1});
  const std::vector<sim::SegmentEnds> ends{
      {sim::LayoutPoint{{}, {0, 2}}, sim::LayoutPoint{{}, {100, 2}}},     // east-west
      {sim::LayoutPoint{{}, {103, 0}}, sim::LayoutPoint{{}, {103, 50}}},  // north-south
      {sim::LayoutPoint{{}, {103, 51}}, sim::LayoutPoint{{}, {103, 55}}},  // inside the via only
  };
  constexpr double kMicronsPerUnit = 0.01;
  const auto sizes = sim::segment_sizes(s, ends, kMicronsPerUnit);
  REQUIRE(sizes.ok());
  REQUIRE(sizes.value().size() == 3);
  const double thickness = static_cast<double>(l.style->heights[l.type("metal1")].thickness) * kMicronsPerUnit;
  REQUIRE(thickness > 0.0);
  CHECK(sizes.value()[0] == sim::SegmentSize{4 * kMicronsPerUnit, thickness});
  CHECK(sizes.value()[1] == sim::SegmentSize{6 * kMicronsPerUnit, thickness});
  CHECK(sizes.value()[2] == sim::SegmentSize{});
}

TEST_CASE("A segment's thickness is its layer's in the extraction style",
          "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]") {
  Layout l;
  db::CellDef& top = l.cell("top");
  l.paint(top, "poly", {0, 0, 40, 3});
  const auto sizes = sim::segment_sizes(l.select(top, {}, {1, 1}),
                                        {{sim::LayoutPoint{{}, {0, 1}}, sim::LayoutPoint{{}, {40, 1}}}}, 1.0);
  REQUIRE(sizes.ok());
  REQUIRE(sizes.value().size() == 1);
  CHECK(sizes.value()[0].width_um == 3.0);
  // poly has no `height` line: the style's default thickness, when not zero.
  const auto poly = static_cast<double>(l.style->heights[l.type("poly")].thickness);
  CHECK(sizes.value()[0].thickness_um == (poly > 0.0 ? std::optional<double>{poly} : std::nullopt));
}
