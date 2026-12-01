// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The field-overlay binding (task 15.4, round 8): current density from a
// simulation feed (SimFieldSource over NL-RES-01's captured `wire.res.ext`
// network) and the reliability datasets (DatasetFieldSource), each case
// with magic-compat ON and OFF ("Field dataset shown unrecomputed").
//
// Owner: OVERLAY (round 8).

#include "hefesto/view3d/overlay/sim_field.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/sim/engine/job.hpp"
#include "hefesto/sim/probe/overlay_feed.hpp"
#include "hefesto/view3d/overlay/field.hpp"
#include "hefesto/view3d/overlay/reliability_source.hpp"
#include "hefesto/view3d/overlay/resistance.hpp"
#include "hefesto/view3d/stack/layer_stack.hpp"
#include "overlay_fixture.hpp"

namespace ov = hefesto::view3d::overlay;
namespace db = hefesto::db;
namespace sim = hefesto::sim;
using Catch::Approx;
using ov::test::OverlaySession;

namespace {

constexpr const char* kTags = "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]";

/// NL-RES-01's captured network of `wire` (rnodes out.t0..t3, Magic's
/// layer 0), or with every rnode on `layer`.
ov::ResistanceNetwork wire_network(OverlaySession& o, bool compat, const std::string& layer = "0") {
  std::string text = ov::test::nl_res01("expected/collected/wire.res.ext");
  if (layer != "0") {
    for (std::size_t at = text.find(" 0\n"); at != std::string::npos; at = text.find(" 0\n", at)) {
      text.replace(at, 3, " " + layer + "\n");
    }
  }
  o.s.file("wire.res.ext", text);
  ov::ResistanceOptions options;
  options.magic_compat = compat;
  const auto read = ov::read_resistance(o.ctx, "wire", options);
  if (!read.ok()) {
    FAIL(read.error().text);
  }
  return read.value();
}

/// A feed that records the time it was asked for.
ov::EdgeCurrentFeed fixed_feed(std::vector<sim::EdgeCurrent> edges, double* asked = nullptr) {
  return [edges = std::move(edges), asked](double time) -> hefesto::diag::Outcome<std::vector<sim::EdgeCurrent>> {
    if (asked != nullptr) {
      *asked = time;
    }
    return edges;
  };
}

sim::EdgeCurrent edge(const std::string& a, const std::string& b, std::optional<double> jw, double amps = 1e-3) {
  return sim::EdgeCurrent{"out", a, b, amps, jw, std::nullopt};
}

ov::GeometryOptions geometry(bool compat) {
  ov::GeometryOptions geo;
  geo.magic_compat = compat;
  return geo;
}

bool same_bits(double a, double b) { return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b); }

ov::SimFieldOptions run_options(std::optional<double> time = 2.5e-9) {
  ov::SimFieldOptions options;
  options.run_id = "sim-0042";
  options.qualifier = "estimated";
  options.time = time;
  return options;
}

}  // namespace

TEST_CASE(
    "Field dataset shown unrecomputed: current density from a simulation "
    "feed on a small cell",
    kTags) {
  const std::vector<double> jw{0.7319427713, 1.208377119, 2.441873102};
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    const ov::ResistanceNetwork net = wire_network(o, compat);
    double asked = -1.0;
    // amps chosen so that amps / any width differs from Jw: nothing is
    // recomputed.
    const ov::SimFieldSource source(
        fixed_feed({edge("out.t0", "out.t1", jw[0], 3e-3), edge("out.t1", "out.t3", jw[1], 5e-3),
                    edge("out.t3", "out.t2", jw[2], 7e-3)},
                   &asked),
        net, o.s.editor.technology.get(), run_options());
    CHECK(source.quantities() == std::vector<ov::FieldQuantity>{ov::FieldQuantity::current_density});
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    CHECK(asked == 2.5e-9);
    const ov::FieldSet& fs = set.value();
    CHECK(fs.run_id == "sim-0042");
    CHECK(fs.qualifier == "estimated");
    CHECK(fs.unit == ov::default_unit(ov::FieldQuantity::current_density));
    CHECK(fs.time == 2.5e-9);
    CHECK(fs.no_value == 0);
    CHECK(fs.no_position == 0);
    REQUIRE(fs.samples.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
      CHECK(same_bits(fs.samples[i].value, jw[i]));
      CHECK_FALSE(fs.samples[i].type.has_value());  // Magic's rnode layer 0
    }
    CHECK(fs.samples[0].key == "out:out.t0-out.t1");
    CHECK(fs.samples[0].area == db::Rect{2, 7, 8, 12});  // out.t0 (2,12), out.t1 (8,7)
    CHECK(fs.samples[2].area == db::Rect{202, 10, 402, 21});

    const ov::OverlayScene scene =
        ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"), fs, geometry(compat));
    CHECK(scene.kind == ov::OverlayKind::current_density);
    REQUIRE(scene.dataset.values.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
      CHECK(same_bits(scene.dataset.values[i].value, jw[i]));
    }
    CHECK(scene.dataset.run_id == "sim-0042");
    CHECK(scene.dataset.qualifier == "estimated");
    REQUIRE(scene.prisms.size() == 3);
    CHECK(scene.prisms[0].rgb == ov::heat_map().stops.front());
    CHECK(scene.prisms[2].rgb == ov::heat_map().stops.back());
    CHECK(scene.legend.title == "current.density");
    CHECK(scene.legend.unit == "mA/µm");
    CHECK(same_bits(scene.legend.min, jw[0]));
    CHECK(same_bits(scene.legend.max, jw[2]));
    CHECK(scene.legend.notice == "Run sim-0042. Values are estimated. At t = 2.50e-09 s.");
    // No `.ext` data and Magic's untyped rnodes: no net to clip to
    // (Q-MISC-119), so each edge keeps its box and is counted.
    CHECK(scene.notice == "3 items have no net geometry in their area and are drawn over the whole area.");
  }
}

TEST_CASE("Field dataset shown unrecomputed: an operating point has no time point", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    double asked = -1.0;
    const ov::SimFieldSource source(fixed_feed({edge("out.t0", "out.t1", 0.5)}, &asked), wire_network(o, compat),
                                    o.s.editor.technology.get(), run_options(std::nullopt));
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    CHECK(asked == 0.0);
    CHECK_FALSE(set.value().time.has_value());
    const ov::OverlayScene scene = ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"),
                                                   set.value(), geometry(compat));
    CHECK(scene.legend.notice.find("At t") == std::string::npos);
  }
}

TEST_CASE(
    "Field dataset shown unrecomputed: edges without density or position "
    "are not given a value",
    kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    const ov::SimFieldSource source(
        fixed_feed({edge("out.t0", "out.t1", 0.25, 9.0), edge("out.t1", "out.t3", std::nullopt, 9.0),
                    edge("out.t3", "nowhere", 0.75), edge("ghost", "out.t2", 1.0)}),
        wire_network(o, compat), o.s.editor.technology.get(), run_options());
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    const ov::FieldSet& fs = set.value();
    CHECK(fs.no_value == 1);
    CHECK(fs.no_position == 2);
    REQUIRE(fs.samples.size() == 2);
    CHECK(std::isnan(fs.samples[1].value));  // never amps / width
    const ov::OverlayScene scene =
        ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"), fs, geometry(compat));
    // The edges without positions are not drawn; the one without a density is grey.
    REQUIRE(scene.prisms.size() == 2);
    CHECK(scene.prisms[1].rgb == ov::kNoDataColor);
    CHECK(scene.legend.min == 0.25);
    CHECK(scene.legend.max == 0.25);
    CHECK(scene.notice.find("1 items have no current.density value") != std::string::npos);
    CHECK(scene.notice.find("2 items have no position") != std::string::npos);
  }
}

TEST_CASE(
    "Field dataset shown unrecomputed: a non-finite density from the feed "
    "is no value",
    kTags) {
  // Regression (round 8 review): only a missing density was counted, so a
  // NaN or inf density was drawn grey without the notice counting it.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const ov::SimFieldSource source(
        fixed_feed({edge("out.t0", "out.t1", 0.25), edge("out.t1", "out.t3", nan), edge("out.t3", "out.t2", inf)}),
        wire_network(o, compat), o.s.editor.technology.get(), run_options());
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    CHECK(set.value().no_value == 2);
    const ov::OverlayScene scene = ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"),
                                                   set.value(), geometry(compat));
    REQUIRE(scene.prisms.size() == 3);
    CHECK(scene.prisms[1].rgb == ov::kNoDataColor);
    CHECK(scene.prisms[2].rgb == ov::kNoDataColor);
    CHECK(scene.notice.find("2 items have no current.density value") != std::string::npos);
  }
}

TEST_CASE(
    "Field dataset shown unrecomputed: signed current density is colored "
    "by magnitude",
    kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    const ov::SimFieldSource source(
        fixed_feed({edge("out.t0", "out.t1", -3.5), edge("out.t1", "out.t3", 1.25), edge("out.t3", "out.t2", 2.0)}),
        wire_network(o, compat), o.s.editor.technology.get(), run_options());
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    const ov::OverlayScene scene = ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"),
                                                   set.value(), geometry(compat));
    REQUIRE(scene.prisms.size() == 3);
    CHECK(scene.dataset.values[0].value == -3.5);  // the sign is kept
    CHECK(scene.legend.min == 1.25);               // the range of |value|
    CHECK(scene.legend.max == 3.5);
    CHECK(scene.prisms[0].rgb == ov::heat_map().stops.back());  // |-3.5| is the largest
    CHECK(scene.prisms[1].rgb == ov::heat_map().stops.front());
    CHECK(ov::format_with_unit(scene.dataset.values[0].value, scene.dataset.unit) == "-3.50 mA/µm");
  }
}

TEST_CASE(
    "Field dataset shown unrecomputed: a failing simulation feed is "
    "VIEW3D-OVERLAY-005",
    kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    const ov::ResistanceNetwork net = wire_network(o, compat);
    // M9's feed (a stub returning CORE-NOTIMPL-009 until M9 task 14.2 lands).
    const sim::OverlayFeed feed;
    sim::Job job;
    job.dut = "wire";
    const ov::SimFieldSource source(ov::overlay_feed_currents(feed, job), net, o.s.editor.technology.get(),
                                    run_options());
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE_FALSE(set.ok());
    CHECK(set.error().code == "VIEW3D-OVERLAY-005");
    CHECK(set.error().severity == hefesto::diag::Severity::warning);
    CHECK(set.error().text.find("run sim-0042") != std::string::npos);
    const auto direct = feed.currents(job, 0.0);
    REQUIRE_FALSE(direct.ok());
    CHECK(set.error().text.find(direct.error().code) != std::string::npos);
    CHECK(set.error().text.find(direct.error().text) != std::string::npos);

    // Another quantity, or no feed at all: the same warning, nothing thrown.
    CHECK(source.load(ov::FieldQuantity::ir_drop).error().code == "VIEW3D-OVERLAY-005");
    const ov::SimFieldSource none(ov::EdgeCurrentFeed{}, net, nullptr, run_options());
    CHECK(none.load(ov::FieldQuantity::current_density).error().code == "VIEW3D-OVERLAY-005");

  }
}

TEST_CASE(
    "Field dataset shown unrecomputed: an oversized edge-current feed is "
    "cut at the cap",
    kTags) {
  CHECK(ov::kMaxFieldEdges == ov::kMaxDatasetValues);  // E3
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    std::vector<sim::EdgeCurrent> edges(10, edge("out.t0", "out.t1", 1.0));
    edges.push_back(edge("out.t1", "out.t3", 2.0));
    ov::SimFieldOptions options = run_options();
    options.max_edges = 4;
    const ov::SimFieldSource source(fixed_feed(edges), wire_network(o, compat), o.s.editor.technology.get(), options);
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    CHECK(set.value().samples.size() == 4);
    CHECK(set.value().truncated);
    const ov::OverlayScene scene = ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"),
                                                   set.value(), geometry(compat));
    CHECK(scene.truncated);
    CHECK(scene.prisms.size() == 4);
    CHECK(scene.notice.find("input limit") != std::string::npos);
    // Regression (round 8 review): the E3 cut of the feed also gave the E4
    // "size limit" notice, though no geometry cap was reached.
    CHECK(scene.notice.find("size limit") == std::string::npos);

    // Crafted positions at the largest coordinate: widened inward, no overflow.
    ov::ResistanceNetwork far;
    far.nodes = {{"a", db::Point{2147483647, 2147483647}, "0", 0.0}, {"b", db::Point{2147483647, 0}, "0", 0.0}};
    const ov::SimFieldSource edge_source(fixed_feed({edge("a", "a", 1.0), edge("a", "b", 2.0)}), far, nullptr,
                                         run_options());
    const auto far_set = edge_source.load(ov::FieldQuantity::current_density);
    REQUIRE(far_set.ok());
    CHECK(far_set.value().samples[0].area == db::Rect{2147483646, 2147483646, 2147483647, 2147483647});
    CHECK(far_set.value().samples[1].area == db::Rect{2147483646, 0, 2147483647, 2147483647});
  }
}

namespace {

/// restest with `render CM1 metal1 0.1 0.05` (metal1's extract heights 1.0
/// 0.5 at 0.1 µm per unit), as the capacitance mask-layer test.
std::string render_tech() {
  std::string tech = ov::test::nl_res01("input/restest.tech");
  const std::string anchor = "    layer CM1 metal1,ndc,pdc,pc,via\n        calma 1 0\n";
  const std::size_t at = tech.find(anchor);
  REQUIRE(at != std::string::npos);
  tech.insert(at + anchor.size(), "    render CM1 metal1 0.1 0.05\n");
  return tech;
}

}  // namespace

// Round-7 rule (user-approved 2026-11-29): in mask-layer mode with
// magic-compat ON the layout heights are converted to µm; with it OFF they
// stay in internal units.
TEST_CASE(
    "Field dataset shown unrecomputed: current-density prisms in "
    "mask-layer mode",
    kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat, render_tech());
    o.load_wire();
    const ov::SimFieldSource source(fixed_feed({edge("out.t0", "out.t1", 0.5)}), wire_network(o, compat, "metal1"),
                                    o.s.editor.technology.get(), run_options());
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    REQUIRE(set.value().samples.size() == 1);
    CHECK(set.value().samples[0].type == o.type("metal1"));
    auto window = OverlaySession::window("wire");
    window.mode = hefesto::view3d::Mode::mask_layer;
    const ov::OverlayScene scene =
        ov::field_scene(OverlaySession::mesh(10), o.s.editor, window, set.value(), geometry(compat));
    // The metal1 rnodes seed the net (Q-MISC-119): the edge is drawn on
    // the net's tiles in its box, metal1 among them.
    REQUIRE_FALSE(scene.prisms.empty());
    const double unit = compat ? 0.1 : 1.0;  // µm: metal1 1.0 + 0.5 units at 0.1 µm per unit
    const auto metal1 = std::count_if(scene.prisms.begin(), scene.prisms.end(), [&](const ov::ColoredPrism& p) {
      return p.z_bottom == Approx(1.0 * unit) && p.z_top == Approx(1.5 * unit);
    });
    CHECK(metal1 > 0);
  }
}

namespace {

void check_same(const ov::FieldSet& got, const ov::FieldSet& want) {
  CHECK(got.quantity == want.quantity);
  CHECK(got.run_id == want.run_id);
  CHECK(got.unit == want.unit);
  CHECK(got.qualifier == want.qualifier);
  CHECK(got.warn_ratio == want.warn_ratio);
  REQUIRE(got.samples.size() == want.samples.size());
  for (std::size_t i = 0; i < got.samples.size(); ++i) {
    CHECK(got.samples[i].area == want.samples[i].area);
    CHECK(got.samples[i].type == want.samples[i].type);
    CHECK(got.samples[i].key == want.samples[i].key);
    CHECK(same_bits(got.samples[i].value, want.samples[i].value));
  }
}

}  // namespace

TEST_CASE(
    "Field dataset shown unrecomputed: reliability datasets handed over "
    "unchanged",
    kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    const auto m1 = o.type("metal1");
    ov::FieldSet ir;
    ir.quantity = ov::FieldQuantity::ir_drop;
    ir.run_id = "ir-0011";
    ir.qualifier = "approximate";
    ir.samples = {{db::Rect{8, 6, 100, 8}, m1, "VDD.n1", 12.345678}, {db::Rect{100, 6, 200, 8}, m1, "VDD.n2", 0.0421}};
    ov::FieldSet em;
    em.quantity = ov::FieldQuantity::em_ratio;
    em.run_id = "em-0002";
    em.warn_ratio = 0.7;
    em.samples = {{db::Rect{8, 6, 100, 8}, m1, "w1", 0.3},
                  {db::Rect{100, 6, 200, 8}, m1, "w2", 0.75},
                  {db::Rect{200, 6, 300, 8}, std::nullopt, "w3", 1.5}};
    ov::DatasetFieldSource source({ir, em});
    CHECK(source.quantities() ==
          std::vector<ov::FieldQuantity>{ov::FieldQuantity::ir_drop, ov::FieldQuantity::em_ratio});
    const auto got_ir = source.load(ov::FieldQuantity::ir_drop);
    REQUIRE(got_ir.ok());
    check_same(got_ir.value(), ir);
    const auto got_em = source.load(ov::FieldQuantity::em_ratio);
    REQUIRE(got_em.ok());
    check_same(got_em.value(), em);

    const ov::OverlayScene scene = ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"),
                                                   got_em.value(), geometry(compat));
    REQUIRE(scene.prisms.size() == 3);
    CHECK(scene.prisms[0].rgb == ov::ratio_color(0.3, 0.7));
    CHECK(scene.prisms[1].rgb == ov::Rgb{0xE5, 0xB1, 0x3A});  // 0.75 > r_warn 0.7: warning
    CHECK(scene.prisms[2].rgb == ov::Rgb{0xF0, 0x60, 0x5D});  // danger
    CHECK(scene.legend.notice == "Run em-0002.");

    // Not handed over: VIEW3D-OVERLAY-005. A later set replaces the earlier
    // one.
    CHECK(source.load(ov::FieldQuantity::em_cut).error().code == "VIEW3D-OVERLAY-005");
    ir.samples.pop_back();
    source.put(ir);
    CHECK(source.quantities().size() == 2);
    CHECK(source.load(ov::FieldQuantity::ir_drop).value().samples.size() == 1);
  }
}

namespace {

/// The `.ext` node of `wire`'s output net (metal1 at the `out` label), as
/// read_capacitance gives it.
ov::CapacitanceData out_node() {
  ov::CapacitanceData data;
  data.cell = "wire";
  data.nodes.push_back(ov::CapNode{"out", "metal1", db::Point{300, 6}, 0.0, false});
  return data;
}

/// The rectangles of `wire.mag` on the `out` net (restest's connect rules:
/// metal1, the contacts on it, the diffusion behind ndc and pdc, the poly
/// behind pc and the nfet gates on that poly).
const std::array<db::Rect, 16> kOutNet{{
    {4, 0, 8, 14},      {8, 6, 406, 8},     {200, 8, 204, 12},  {400, 8, 404, 12},   // metal1
    {4, 0, 8, 4},       {4, 10, 8, 14},     {2, 0, 4, 4},       {2, 10, 4, 14},      // ndc, pdc, diffusion
    {200, 8, 204, 12},  {400, 8, 404, 12},                                           // pc
    {200, 12, 204, 20}, {200, 22, 204, 24}, {400, 12, 404, 20}, {400, 22, 404, 24},  // poly
    {200, 20, 204, 22}, {400, 20, 404, 22},                                          // nfet gates
}};

/// The source/drain ndiff of the two output nfets: other nets (GND! and
/// the active nodes) inside the diagonal edge's box.
const std::array<db::Rect, 4> kOtherNets{
    {{196, 20, 200, 22}, {204, 20, 208, 22}, {396, 20, 400, 22}, {404, 20, 408, 22}}};

bool inside(const ov::ColoredPrism& p, const db::Rect& r) {
  return p.x0 >= static_cast<float>(r.x0) && p.y0 >= static_cast<float>(r.y0) && p.x1 <= static_cast<float>(r.x1) &&
         p.y1 <= static_cast<float>(r.y1);
}

bool overlaps(const ov::ColoredPrism& p, const db::Rect& r) {
  return p.x0 < static_cast<float>(r.x1) && static_cast<float>(r.x0) < p.x1 && p.y0 < static_cast<float>(r.y1) &&
         static_cast<float>(r.y0) < p.y1;
}

/// Checks that the prisms of value `v` lie inside `box`, each on a
/// rectangle of the out net and on none of another net; returns how many
/// there are.
std::size_t check_on_out_net(const ov::OverlayScene& scene, std::size_t v, const db::Rect& box) {
  const std::vector<std::size_t> mine = ov::test::prisms_of(scene, v);
  for (const std::size_t i : mine) {
    const ov::ColoredPrism& p = scene.prisms[i];
    INFO("prism " << p.x0 << "," << p.y0 << " " << p.x1 << "," << p.y1);
    CHECK(inside(p, box));
    CHECK(std::any_of(kOutNet.begin(), kOutNet.end(), [&](const db::Rect& r) { return inside(p, r); }));
    CHECK(std::none_of(kOtherNets.begin(), kOtherNets.end(), [&](const db::Rect& r) { return overlaps(p, r); }));
  }
  return mine.size();
}

/// The xy area of the prisms of value `v`.
float prism_area(const ov::OverlayScene& scene, std::size_t v) {
  float area = 0.0F;
  for (const std::size_t i : ov::test::prisms_of(scene, v)) {
    const ov::ColoredPrism& p = scene.prisms[i];
    area += (p.x1 - p.x0) * (p.y1 - p.y0);
  }
  return area;
}

}  // namespace

// Q-MISC-119 (approved 2026-11-30): a resistor edge covers its net's
// conducting geometry inside the box of its two rnodes, not the whole box
// over the full stack.
TEST_CASE(
    "Field dataset shown unrecomputed: an L-shaped or diagonal resistor edge "
    "covers only its own net's geometry",
    kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    const ov::CapacitanceData nodes = out_node();
    // out.t1 (8,7) to out.t3 (202,10): an L along the metal1 bus and up the
    // pc stub; out.t3 to out.t2 (402,21): a diagonal whose box holds the
    // ndiff of both output nfets, which belongs to other nets.
    const ov::SimFieldSource source(
        fixed_feed({edge("out.t0", "out.t1", 1.0), edge("out.t1", "out.t3", 2.0), edge("out.t3", "out.t2", 3.0)}),
        wire_network(o, compat), o.s.editor.technology.get(), run_options(), &nodes);
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    const ov::FieldSet& fs = set.value();
    REQUIRE(fs.net_seeds.size() == 3);
    REQUIRE(fs.net_seeds[1].size() == 1);  // the `.ext` node of `out`; the rnodes are untyped
    CHECK(fs.net_seeds[1][0].location == db::Point{300, 6});
    CHECK(fs.net_seeds[1][0].type == o.type("metal1"));
    CHECK(fs.samples[1].area == db::Rect{8, 7, 202, 10});  // the box itself is unchanged
    CHECK(fs.samples[2].area == db::Rect{202, 10, 402, 21});

    const ov::OverlayScene scene =
        ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"), fs, geometry(compat));
    CHECK(check_on_out_net(scene, 0, fs.samples[0].area) > 0);
    CHECK(check_on_out_net(scene, 1, fs.samples[1].area) > 0);
    CHECK(check_on_out_net(scene, 2, fs.samples[2].area) > 0);
    // The L covers the bus strip and the stub, far less than its 194 x 3
    // box; the diagonal the two 2-wide gate stacks, not its 200 x 11 box.
    CHECK(prism_area(scene, 1) < 194.0F * 3.0F / 2.0F);
    CHECK(prism_area(scene, 2) < 200.0F * 11.0F / 10.0F);
    CHECK(scene.notice.find("no net geometry") == std::string::npos);

    // The cut box still clips the prisms.
    const ov::OverlayScene cut =
        ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire", db::Rect{0, 0, 100, 100}),
                        fs, geometry(compat));
    for (const ov::ColoredPrism& p : cut.prisms) {
      CHECK(p.x1 <= 100.0F);
    }
    CHECK(ov::test::prisms_of(cut, 2).empty());
  }
}

TEST_CASE(
    "Field dataset shown unrecomputed: a resistor edge with no net geometry "
    "in its box keeps the box and is counted",
    kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    const ov::CapacitanceData nodes = out_node();
    // Two crafted rnodes of `out` in empty space (y 30..40): the net is
    // found from its `.ext` node but has no tile in the box. Another edge
    // names a net with no `.ext` node between untyped rnodes: no seed.
    ov::ResistanceNetwork net = wire_network(o, compat);
    net.nodes.push_back(ov::ResNode{"out.x0", db::Point{100, 30}, "0", 0.0});
    net.nodes.push_back(ov::ResNode{"out.x1", db::Point{150, 40}, "0", 0.0});
    sim::EdgeCurrent other = edge("out.t0", "out.t1", 0.5);
    other.net = "elsewhere";
    const ov::SimFieldSource source(fixed_feed({edge("out.x0", "out.x1", 1.0), edge("out.t1", "out.t3", 2.0), other}),
                                    net, o.s.editor.technology.get(), run_options(), &nodes);
    const auto set = source.load(ov::FieldQuantity::current_density);
    REQUIRE(set.ok());
    const ov::FieldSet& fs = set.value();
    REQUIRE(fs.net_seeds.size() == 3);
    CHECK(fs.net_seeds[2].empty());
    const ov::OverlayScene scene =
        ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"), fs, geometry(compat));
    // The fallback: one prism over the whole box (the whole stack for
    // Magic's untyped rnodes).
    const std::vector<std::size_t> empty_box = ov::test::prisms_of(scene, 0);
    REQUIRE(empty_box.size() == 1);
    const ov::ColoredPrism& p = scene.prisms[empty_box[0]];
    CHECK(p.x0 == 100.0F);
    CHECK(p.y0 == 30.0F);
    CHECK(p.x1 == 150.0F);
    CHECK(p.y1 == 40.0F);
    CHECK(ov::test::prisms_of(scene, 2).size() == 1);
    CHECK(check_on_out_net(scene, 1, fs.samples[1].area) > 0);  // still clipped
    CHECK(scene.notice.find("2 items have no net geometry in their area and are drawn over the whole area.") !=
          std::string::npos);

    // A reliability dataset carries no net seeds: drawn over its regions,
    // without that notice.
    ov::FieldSet ir;
    ir.quantity = ov::FieldQuantity::ir_drop;
    ir.samples = {{db::Rect{100, 30, 150, 40}, o.type("metal1"), "VDD.n1", 1.0}};
    const ov::OverlayScene region =
        ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"), ir, geometry(compat));
    CHECK(region.prisms.size() == 1);
    CHECK(region.notice.find("no net geometry") == std::string::npos);
  }
}
