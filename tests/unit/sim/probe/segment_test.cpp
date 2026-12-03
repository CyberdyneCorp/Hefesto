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

#include <chrono>
#include <ctime>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/sim/probe/probe.hpp"
#include "probe_fixture.hpp"
#include "sanitizers.hpp"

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

/// A comb of `fingers` metal1 fingers 2 units wide and 100 tall under a bar:
/// one tile per finger, and one north-south segment along each.
std::vector<sim::SegmentEnds> comb(Layout& l, db::CellDef& top, int fingers) {
  l.paint(top, "metal1", {0, 100, fingers * 4, 104});
  std::vector<sim::SegmentEnds> ends;
  for (int i = 0; i < fingers; ++i) {
    l.paint(top, "metal1", {i * 4, 0, i * 4 + 2, 100});
    ends.push_back({sim::LayoutPoint{{}, {i * 4 + 1, 0}}, sim::LayoutPoint{{}, {i * 4 + 1, 100}}});
  }
  return ends;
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

// M9 R7 fix pass: each segment scanned every tile of the net, so a
// resistance-extracted net of N tiles (about one segment per tile) cost
// N^2 fit checks. The tiles are indexed by a grid now.
TEST_CASE("Segment sizes of a net with many tiles without a quadratic search",
          "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]") {
  // 15000 fingers (was 30000, which took 10-11.5 s of processor time on
  // loaded CI runners): about 1-2 s in a Debug build; the quadratic search it
  // guards against makes about N^2 = 2.25e8 fit checks at this size.
  constexpr int kFingers = 15'000;
  Layout l;
  db::CellDef& top = l.cell("top");
  const std::vector<sim::SegmentEnds> ends = comb(l, top, kFingers);
  const sim::LayoutSelection s = l.select(top, {}, {1, 102});
  HEFESTO_SKIP_UNDER_TSAN();
  // Processor time, not wall-clock time: under a parallel ctest on a loaded
  // runner the wall clock of this 4-5 s search reached 10.1 s (M9 R9 CI);
  // a quadratic search still exceeds the bound by orders of magnitude.
  const std::clock_t start = std::clock();
  const auto sizes = sim::segment_sizes(s, ends, 1.0);
  const auto elapsed = std::chrono::duration<double>(static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC);
  REQUIRE(sizes.ok());
  REQUIRE(sizes.value().size() == ends.size());
  CHECK(sizes.value().front().width_um == 2.0);
  CHECK(sizes.value().back().width_um == 2.0);
  CHECK(elapsed < hefesto::test::kLinearTimeBound);
}

// The crafted-input limit (standing rule of 2026-11-25): the search stops
// after `search_limit` steps; the segments left have no size.
TEST_CASE("Segment measurement stops at its search limit",
          "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]") {
  Layout l;
  db::CellDef& top = l.cell("top");
  const std::vector<sim::SegmentEnds> ends = comb(l, top, 50);
  const sim::LayoutSelection s = l.select(top, {}, {1, 102});
  const auto all = sim::segment_sizes(s, ends, 1.0);
  REQUIRE(all.ok());
  CHECK(all.value().back().width_um == 2.0);
  const auto cut = sim::segment_sizes(s, ends, 1.0, 40);  // the first two fit
  REQUIRE(cut.ok());
  REQUIRE(cut.value().size() == ends.size());
  CHECK(cut.value().front().width_um == 2.0);
  CHECK(cut.value().back() == sim::SegmentSize{});
  CHECK(sim::kSegmentSearchLimit == 10'000'000);
}

// The conductor is searched among the tiles that meet the segment's
// bounding box widened across it by its length: a nearby wire (an rnode on
// a device terminal beside it) is found, a tile farther away is not.
TEST_CASE("A tile farther across than the segment is long is not its conductor",
          "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]") {
  Layout l;
  db::CellDef& top = l.cell("top");
  l.paint(top, "metal1", {0, 0, 100, 4});
  l.paint(top, "metal1", {0, 4, 2, 500});
  l.paint(top, "metal1", {0, 500, 100, 508});
  const sim::LayoutSelection s = l.select(top, {}, {1, 1});
  const auto sizes = sim::segment_sizes(s,
                                        {{sim::LayoutPoint{{}, {40, 200}}, sim::LayoutPoint{{}, {60, 200}}},   // apart
                                         {sim::LayoutPoint{{}, {40, 10}}, sim::LayoutPoint{{}, {60, 10}}}},  // 7 above
                                        1.0);
  REQUIRE(sizes.ok());
  CHECK(sizes.value()[0] == sim::SegmentSize{});
  CHECK(sizes.value()[1].width_um == 4.0);
}
