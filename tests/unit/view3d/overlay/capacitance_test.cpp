// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Node and coupling capacitance overlays (task 15.2): "Capacitance heat
// map" on the captured Magic `.ext` of NL-RES-01 and on the same cell
// extracted by Hefesto's extractor, "Coupling markers filtered by
// threshold" on a hand-written `.ext` and on an extracted pair of wires,
// and "Overlay without extraction data". Each runs with magic-compat ON and
// OFF and expects the same (native) result.
//
// Owner: OVERLAY (round 7).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "hefesto/view3d/overlay/capacitance.hpp"
#include "overlay_fixture.hpp"

namespace ov = hefesto::view3d::overlay;
namespace db = hefesto::db;
using Catch::Approx;
using ov::test::OverlaySession;
using ov::test::prisms_of;
using ov::test::value_of;

namespace {

constexpr const char* kTags = "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]";

const char* const kCoupleMag = "magic\ntech restest\ntimestamp 100\n<< metal1 >>\nrect 0 0 20 2\nrect 0 4 20 6\n"
                               "rect 0 8 20 10\n<< end >>\n";

/// The prism of value `v` that covers the point (x, y) (root = mesh units).
const ov::ColoredPrism* prism_at(const ov::OverlayScene& scene, std::size_t v, float x, float y) {
  for (const std::size_t i : prisms_of(scene, v)) {
    const ov::ColoredPrism& p = scene.prisms[i];
    if (p.x0 <= x && x <= p.x1 && p.y0 <= y && y <= p.y1) {
      return &p;
    }
  }
  return nullptr;
}

ov::CapacitanceData read_or_fail(OverlaySession& o, const std::string& cell, bool compat) {
  ov::CapacitanceOptions options;
  options.magic_compat = compat;
  auto data = ov::read_capacitance(o.ctx, cell, options);
  if (!data.ok()) {
    FAIL(data.error().text);
  }
  return data.value();
}

ov::OverlayScene captured_heat_map(bool compat) {
  OverlaySession o(compat);
  o.load_wire();
  o.s.file("wire.ext", ov::test::nl_res01("expected/collected/input/wire.ext"));
  const ov::CapacitanceData data = read_or_fail(o, "wire", compat);
  CHECK(data.nodes.size() == 9);
  CHECK(data.couplings.empty());
  ov::GeometryOptions geo;
  geo.magic_compat = compat;
  ov::OverlayScene scene = ov::capacitance_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"),
                                                 data, geo);
  // Each net at its own layers' heights.
  const hefesto::view3d::LayerStack stack = o.stack(compat);
  const auto height = [&](std::string_view name) {
    hefesto::db::TileView view;
    view.type = o.type(name);
    return stack.tile_height(view);
  };
  const std::size_t out = value_of(scene, "out");
  const ov::ColoredPrism* wire = prism_at(scene, out, 300.0F, 7.0F);  // the 400x2 metal1 wire
  REQUIRE(wire != nullptr);
  CHECK(wire->z_bottom == height("metal1").height);
  CHECK(wire->z_top == height("metal1").height + height("metal1").thickness);
  const ov::ColoredPrism* drain = prism_at(scene, out, 3.0F, 2.0F);  // the nfet's ndiff drain
  REQUIRE(drain != nullptr);
  CHECK(drain->z_bottom == height("ndiff").height);
  CHECK(drain->z_top == height("ndiff").height + height("ndiff").thickness);
  CHECK(drain->z_top != wire->z_top);
  // Regression: the hierarchical search reports some tiles twice; each
  // tile is drawn once (the prisms are read back from the net's paint).
  for (std::size_t i = 0; i < scene.prisms.size(); ++i) {
    for (std::size_t j = i + 1; j < scene.prisms.size(); ++j) {
      CHECK_FALSE(scene.prisms[i] == scene.prisms[j]);
    }
  }
  return scene;
}

}  // namespace

TEST_CASE("Capacitance heat map: each net of the captured Magic .ext colored by its total, legend in fF", kTags) {
  const ov::OverlayScene on = captured_heat_map(true);
  const ov::OverlayScene off = captured_heat_map(false);
  CHECK(on.kind == ov::OverlayKind::node_capacitance);
  CHECK(on.legend.unit == "fF");
  CHECK(on.legend.min == 0.0);
  CHECK(on.legend.max == Approx(94.0));  // node "out" 94000 aF
  CHECK(on.legend.ticks.back().label == "94.0 fF");
  CHECK(on.dataset.values[value_of(on, "in")].value == Approx(3.4));
  CHECK(on.dataset.values[value_of(on, "VDD!")].value == Approx(3.2));
  CHECK(on.dataset.values[value_of(on, "GND!")].value == Approx(2.4));
  const ov::ColorMap heat = ov::heat_map();
  const std::size_t out = value_of(on, "out");
  REQUIRE_FALSE(prisms_of(on, out).empty());
  for (const std::size_t i : prisms_of(on, out)) {
    CHECK(on.prisms[i].rgb == heat.stops.back());
  }
  const std::size_t vdd = value_of(on, "VDD!");
  REQUIRE_FALSE(prisms_of(on, vdd).empty());
  for (const std::size_t i : prisms_of(on, vdd)) {
    CHECK(on.prisms[i].rgb == ov::color_of(heat, 3.2, 0.0, 94.0));
  }
  CHECK(on.prisms.size() == on.prism_values.size());
  CHECK_FALSE(on.truncated);
  // Native: the same scene in both modes.
  CHECK(on.prisms == off.prisms);
  CHECK(on.prism_values == off.prism_values);
  CHECK(on.notice == off.notice);
}

TEST_CASE("Capacitance heat map: a cell extracted by Hefesto, magic-compat ON and OFF", kTags) {
  std::vector<ov::ColoredPrism> prisms[2];
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    REQUIRE(o.s.run("extract all").ok());
    const ov::CapacitanceData data = read_or_fail(o, "wire", compat);
    ov::GeometryOptions geo;
    geo.magic_compat = compat;
    const ov::OverlayScene scene = ov::capacitance_scene(OverlaySession::mesh(), o.s.editor,
                                                         OverlaySession::window("wire"), data, geo);
    CHECK(scene.legend.unit == "fF");
    const std::size_t out = value_of(scene, "out");
    CHECK(scene.dataset.values[out].value == scene.legend.max);  // the longest wire carries the most
    CHECK(scene.legend.max > 0.0);
    REQUIRE_FALSE(prisms_of(scene, out).empty());
    for (const std::size_t i : prisms_of(scene, out)) {
      CHECK(scene.prisms[i].rgb == ov::heat_map().stops.back());
    }
    prisms[compat ? 0 : 1] = scene.prisms;
  }
  CHECK(prisms[0] == prisms[1]);
}

TEST_CASE("Capacitance heat map: mesh units in mask-layer mode and the cut box", kTags) {
  OverlaySession o(true);
  o.load_wire();
  o.s.file("wire.ext", ov::test::nl_res01("expected/collected/input/wire.ext"));
  const ov::CapacitanceData data = read_or_fail(o, "wire", true);
  const ov::OverlayScene unit = ov::capacitance_scene(OverlaySession::mesh(1), o.s.editor,
                                                      OverlaySession::window("wire"), data);
  const ov::OverlayScene scaled = ov::capacitance_scene(OverlaySession::mesh(10), o.s.editor,
                                                        OverlaySession::window("wire"), data);
  REQUIRE(unit.prisms.size() == scaled.prisms.size());
  for (std::size_t i = 0; i < unit.prisms.size(); ++i) {
    CHECK(scaled.prisms[i].x0 == unit.prisms[i].x0 * 10.0F);
    CHECK(scaled.prisms[i].y1 == unit.prisms[i].y1 * 10.0F);
    CHECK(scaled.prisms[i].z_top == unit.prisms[i].z_top);  // heights unscaled (design D1)
  }
  const ov::OverlayScene cut = ov::capacitance_scene(OverlaySession::mesh(), o.s.editor,
                                                     OverlaySession::window("wire", db::Rect{-10, -10, 100, 20}), data);
  REQUIRE_FALSE(cut.prisms.empty());
  for (const ov::ColoredPrism& p : cut.prisms) {
    CHECK(p.x1 <= 100.0F);
    CHECK(p.y1 <= 20.0F);
  }
  CHECK(cut.prisms.size() < unit.prisms.size());
}

TEST_CASE("Coupling markers filtered by threshold: hand-written .ext fixture, magic-compat ON and OFF", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.s.load("couple", kCoupleMag);
    o.s.file("couple.ext", ov::test::data_file("couple.ext"));
    const ov::CapacitanceData data = read_or_fail(o, "couple", compat);
    REQUIRE(data.couplings.size() == 2);
    ov::GeometryOptions geo;
    geo.magic_compat = compat;
    const auto window = OverlaySession::window("couple");

    const ov::OverlayScene one = ov::coupling_scene(OverlaySession::mesh(), o.s.editor, window, data, 1.0, geo);
    REQUIRE(one.edges.size() == 1);
    const ov::OverlayEdge& e = one.edges[0];
    CHECK(e.value == Approx(2.5));
    CHECK(e.label == "2.50 fF");
    hefesto::db::TileView m1;
    m1.type = o.type("metal1");
    const hefesto::view3d::DrawHeight h = o.stack(compat).tile_height(m1);
    const float mid = (h.height + h.height + h.thickness) / 2.0F;
    const auto ends = std::minmax(e.y0, e.y1);
    CHECK(e.x0 == 0.5F);
    CHECK(e.x1 == 0.5F);
    CHECK(ends.first == 0.5F);   // node a at (0, 0)
    CHECK(ends.second == 4.5F);  // node b at (0, 4)
    CHECK(e.z0 == mid);
    CHECK(e.z1 == mid);
    CHECK(one.dataset.threshold == 1.0);
    CHECK(one.notice == "1 coupling capacitors below 1.00 fF are hidden.");
    CHECK(one.legend.unit == "fF");

    CHECK(ov::coupling_scene(OverlaySession::mesh(), o.s.editor, window, data, 0.0, geo).edges.size() == 2);
    CHECK(ov::coupling_scene(OverlaySession::mesh(), o.s.editor, window, data, 0.5, geo).edges.size() == 2);
    CHECK(ov::coupling_scene(OverlaySession::mesh(), o.s.editor, window, data, 3.0, geo).edges.empty());

    // The heat map's totals include the couplings (proposed Q-MISC-94).
    const ov::OverlayScene heat = ov::capacitance_scene(OverlaySession::mesh(), o.s.editor, window, data, geo);
    CHECK(heat.dataset.values[value_of(heat, "a")].value == Approx(7.5));
    CHECK(heat.dataset.values[value_of(heat, "b")].value == Approx(6.0));
    CHECK(heat.dataset.values[value_of(heat, "c")].value == Approx(1.5));
    CHECK(heat.prisms.size() == 3);
  }
}

TEST_CASE("Coupling markers filtered by threshold: two wires extracted with a sidewall rule", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat, ov::test::coupling_tech());
    o.s.load("pair", "magic\ntech restest\ntimestamp 100\n<< metal1 >>\nrect 0 0 40 2\nrect 0 4 40 6\n"
                     "<< labels >>\nrlabel metal1 0 0 0 0 0 left\nrlabel metal1 0 4 0 4 0 right\n<< end >>\n");
    REQUIRE(o.s.run("extract all").ok());
    const ov::CapacitanceData data = read_or_fail(o, "pair", compat);
    REQUIRE(data.couplings.size() == 1);
    const double c = data.couplings[0].cap_fF;
    CHECK(c > 0.0);
    const auto window = OverlaySession::window("pair");
    const ov::OverlayScene shown = ov::coupling_scene(OverlaySession::mesh(), o.s.editor, window, data, c);
    REQUIRE(shown.edges.size() == 1);
    CHECK(shown.edges[0].value == c);
    CHECK(ov::coupling_scene(OverlaySession::mesh(), o.s.editor, window, data, c * 1.01).edges.empty());
  }
}

TEST_CASE("Overlay without extraction data: an empty scene naming the missing file", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    ov::CapacitanceOptions options;
    options.magic_compat = compat;
    const auto data = ov::read_capacitance(o.ctx, "wire", options);
    REQUIRE_FALSE(data.ok());
    CHECK(data.error().code == "VIEW3D-OVERLAY-001");
    CHECK(data.error().native_only);
    CHECK(data.error().text.find("wire.ext") != std::string::npos);
    const ov::OverlayScene scene = ov::missing_data_scene(ov::OverlayKind::node_capacitance, data.error().text);
    CHECK(scene.prisms.empty());
    CHECK(scene.edges.empty());
    CHECK(scene.notice == data.error().text);
    CHECK(scene.legend.title == "Capacitance heat map");
    CHECK(scene.legend.unit == "fF");
    CHECK(scene.legend.ticks.empty());

    // A window whose cell is not loaded draws nothing and says so.
    o.s.file("wire.ext", ov::test::nl_res01("expected/collected/input/wire.ext"));
    const ov::CapacitanceData read = read_or_fail(o, "wire", compat);
    const ov::OverlayScene none = ov::capacitance_scene(OverlaySession::mesh(), o.s.editor,
                                                        OverlaySession::window("nosuch"), read);
    CHECK(none.prisms.empty());
    CHECK(none.notice.find("not loaded") != std::string::npos);
  }
}

TEST_CASE("Coupling markers filtered by threshold: the spec's 0.05 fF and 0.2 fF capacitors at 0.1 fF", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.s.load("couple", kCoupleMag);
    ov::CapacitanceData data;
    data.cell = "couple";
    data.nodes = {{"a", "metal1", db::Point{0, 0}, 1.0, false}, {"b", "metal1", db::Point{0, 4}, 1.0, false},
                  {"c", "metal1", db::Point{0, 8}, 1.0, false}};
    data.couplings = {{"a", "b", 0.05}, {"b", "c", 0.2}};
    ov::GeometryOptions geo;
    geo.magic_compat = compat;
    const ov::OverlayScene scene = ov::coupling_scene(OverlaySession::mesh(), o.s.editor,
                                                      OverlaySession::window("couple"), data, 0.1, geo);
    REQUIRE(scene.edges.size() == 1);  // b-c joined, a-b not
    const auto ends = std::minmax(scene.edges[0].y0, scene.edges[0].y1);
    CHECK(ends.first == 4.5F);
    CHECK(ends.second == 8.5F);
    CHECK(scene.edges[0].label == "0.200 fF");
    CHECK(scene.dataset.values.size() == 1);
  }
}

namespace {

/// restest with a `render` statement giving CM1 (metal1) the physical
/// heights of metal1's extract `height` line (1.0 0.5 lambda at 0.1 µm per
/// unit: 0.1 0.05 µm), so the drawn mask layer and the prisms must meet.
std::string render_tech() {
  std::string tech = ov::test::nl_res01("input/restest.tech");
  const std::string anchor = "    layer CM1 metal1,ndc,pdc,pc,via\n        calma 1 0\n";
  const std::size_t at = tech.find(anchor);
  REQUIRE(at != std::string::npos);
  tech.insert(at + anchor.size(), "    render CM1 metal1 0.1 0.05\n");
  return tech;
}

}  // namespace

// Regression (round 7 review): in mask-layer mode with magic-compat ON the
// prisms kept the layout stack's heights in internal units while the drawn
// mask heights are in µm (and the tab's s_z divides by µm per unit), so the
// overlay floated 1 / (µm per unit) times too high.
TEST_CASE("Capacitance heat map: in mask-layer mode the prisms sit at the drawn mask layer's heights", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat, render_tech());
    o.s.load("couple", kCoupleMag);
    o.s.file("couple.ext", ov::test::data_file("couple.ext"));
    const ov::CapacitanceData data = read_or_fail(o, "couple", compat);
    hefesto::diag::CollectingSink quiet;
    const hefesto::view3d::LayerStack mask = hefesto::view3d::mask_stack(o.s.editor, compat, quiet);
    std::optional<hefesto::view3d::DrawHeight> drawn;
    for (std::size_t i = 0; i < mask.size(); ++i) {
      if (mask.layers()[i].name == "CM1") {
        drawn = mask.draw_height(static_cast<hefesto::view3d::LayerId>(i));
      }
    }
    REQUIRE(drawn.has_value());
    CHECK(drawn->thickness > 0.0F);
    auto window = OverlaySession::window("couple");
    window.mode = hefesto::view3d::Mode::mask_layer;
    ov::GeometryOptions geo;
    geo.magic_compat = compat;
    const ov::OverlayScene scene = ov::capacitance_scene(OverlaySession::mesh(10), o.s.editor, window, data, geo);
    REQUIRE(scene.prisms.size() == 3);
    for (const ov::ColoredPrism& p : scene.prisms) {
      CHECK(p.z_bottom == Approx(drawn->height));
      CHECK(p.z_top == Approx(drawn->height + drawn->thickness));
    }
    // The coupling markers at the middle of the same heights.
    const ov::OverlayScene markers = ov::coupling_scene(OverlaySession::mesh(10), o.s.editor, window, data, 0.0, geo);
    REQUIRE_FALSE(markers.edges.empty());
    CHECK(markers.edges[0].z0 == Approx(drawn->height + drawn->thickness / 2.0F));
    // Layout-layer mode keeps the layout stack's heights (internal units).
    const ov::OverlayScene layout =
        ov::capacitance_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("couple"), data, geo);
    REQUIRE_FALSE(layout.prisms.empty());
    CHECK(layout.prisms[0].z_bottom == Approx(1.0));
    CHECK(layout.prisms[0].z_top == Approx(1.5));
  }
}

// Regression (round 7 review): a node at the largest coordinate made the
// seed rectangle's x + 1 / y + 1 overflow (undefined behaviour, both modes;
// the sanitizer jobs catch it).
TEST_CASE("Capacitance heat map: a crafted .ext node at the largest coordinate", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.s.load("couple", kCoupleMag);
    o.s.file("couple.ext", "timestamp 100\nversion 8.3\ntech restest\nstyle restest\nscale 1000 1 1\n"
                           "node \"a\" 0 5000 0 0 metal1 0 0 0 0 40 44 0 0\n"
                           "node \"far\" 0 3000 2147483647 2147483647 metal1 0 0 0 0 0 0 0 0\n"
                           "node \"edge\" 0 3000 2147483647 4 metal1 0 0 0 0 0 0 0 0\n");
    const ov::CapacitanceData data = read_or_fail(o, "couple", compat);
    ov::GeometryOptions geo;
    geo.magic_compat = compat;
    const ov::OverlayScene scene =
        ov::capacitance_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("couple"), data, geo);
    CHECK(prisms_of(scene, value_of(scene, "a")).size() == 1);
    CHECK(prisms_of(scene, value_of(scene, "far")).empty());  // no material there
    CHECK(prisms_of(scene, value_of(scene, "edge")).empty());
  }
}

// Regression (round 7 review): coupling markers were colored by the signed
// C, so a -5 fF coupling took the smallest color although the threshold
// treats it as the largest.
TEST_CASE("Coupling markers filtered by threshold: a negative coupling is colored by its magnitude", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.s.load("couple", kCoupleMag);
    ov::CapacitanceData data;
    data.cell = "couple";
    data.nodes = {{"a", "metal1", db::Point{0, 0}, 1.0, false}, {"b", "metal1", db::Point{0, 4}, 1.0, false},
                  {"c", "metal1", db::Point{0, 8}, 1.0, false}};
    data.couplings = {{"a", "b", -5.0}, {"b", "c", 1.0}};
    ov::GeometryOptions geo;
    geo.magic_compat = compat;
    const ov::OverlayScene scene = ov::coupling_scene(OverlaySession::mesh(), o.s.editor,
                                                      OverlaySession::window("couple"), data, 0.0, geo);
    REQUIRE(scene.edges.size() == 2);
    const ov::ColorMap heat = ov::heat_map();
    CHECK(scene.edges[0].rgb == heat.stops.back());   // |-5| is the largest
    CHECK(scene.edges[1].rgb == heat.stops.front());  // 1 fF the smallest
    CHECK(scene.edges[0].value == -5.0);              // the value and label stay signed
    CHECK(scene.edges[0].label == "-5.00 fF");
    CHECK(scene.legend.min == 1.0);
    CHECK(scene.legend.max == 5.0);
  }
}
