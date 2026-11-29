// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The field-overlay data binding (task 15.4, interface only): "Field
// dataset shown unrecomputed" on a synthetic FieldSource (M9's results are
// still landing), magic-compat ON and OFF.
//
// Owner: OVERLAY (round 7).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/view3d/overlay/field.hpp"
#include "overlay_fixture.hpp"

namespace ov = hefesto::view3d::overlay;
namespace db = hefesto::db;
using ov::test::OverlaySession;

namespace {

constexpr const char* kTags = "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]";

/// A synthetic source: an IR run and an EM run on the wire cell's metal1.
class SyntheticSource final : public ov::FieldSource {
 public:
  explicit SyntheticSource(hefesto::tech::TileType metal1) : metal1_(metal1) {}

  [[nodiscard]] std::vector<ov::FieldQuantity> quantities() const override {
    return {ov::FieldQuantity::ir_drop, ov::FieldQuantity::em_ratio};
  }

  [[nodiscard]] hefesto::diag::Outcome<ov::FieldSet> load(ov::FieldQuantity q) const override {
    ov::FieldSet set;
    set.quantity = q;
    set.run_id = q == ov::FieldQuantity::ir_drop ? "ir-0007" : "em-0003";
    set.qualifier = q == ov::FieldQuantity::ir_drop ? "estimated" : "";
    if (q == ov::FieldQuantity::ir_drop) {
      // irdrop-nodes.csv drops in V, handed over in mV by the source.
      set.samples = {{db::Rect{8, 6, 100, 8}, metal1_, "VDD.n12", 23.0},
                     {db::Rect{100, 6, 200, 8}, metal1_, "VDD.n13", 1.234567},
                     {db::Rect{200, 6, 406, 8}, std::nullopt, "VDD.n14", 0.5}};
    } else {
      set.samples = {{db::Rect{8, 6, 100, 8}, metal1_, "w1", 0.5},
                     {db::Rect{100, 6, 200, 8}, metal1_, "w2", 0.95},
                     {db::Rect{200, 8, 204, 12}, metal1_, "via1", 1.25}};
    }
    return set;
  }

 private:
  hefesto::tech::TileType metal1_;
};

}  // namespace

TEST_CASE("Field dataset shown unrecomputed: IR drop values, unit, range, run id and qualifier", kTags) {
  std::vector<ov::ColoredPrism> prisms[2];
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    const SyntheticSource source(o.type("metal1"));
    CHECK(source.quantities().size() == 2);
    const auto set = source.load(ov::FieldQuantity::ir_drop);
    REQUIRE(set.ok());
    const ov::Dataset ds = ov::field_dataset(set.value());
    CHECK(ds.name == "ir.drop");
    CHECK(ds.unit == "mV");
    CHECK(ds.run_id == "ir-0007");
    CHECK(ds.qualifier == "estimated");
    REQUIRE(ds.values.size() == 3);
    CHECK(ds.values[0].key == "VDD.n12");
    CHECK(ds.values[0].value == 23.0);       // as given
    CHECK(ds.values[1].value == 1.234567);   // not rounded or rescaled
    CHECK(ds.min == 0.5);
    CHECK(ds.max == 23.0);

    ov::GeometryOptions geo;
    geo.magic_compat = compat;
    const ov::OverlayScene scene = ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"),
                                                   set.value(), geo);
    CHECK(scene.kind == ov::OverlayKind::ir_drop);
    REQUIRE(scene.prisms.size() == 3);
    CHECK(scene.prisms[0].x0 == 8.0F);
    CHECK(scene.prisms[0].x1 == 100.0F);
    CHECK(scene.prisms[0].rgb == ov::heat_map().stops.back());
    CHECK(scene.prisms[2].rgb == ov::heat_map().stops.front());
    hefesto::db::TileView m1;
    m1.type = o.type("metal1");
    const hefesto::view3d::DrawHeight h = o.stack(compat).tile_height(m1);
    CHECK(scene.prisms[0].z_bottom == h.height);
    CHECK(scene.prisms[0].z_top == h.height + h.thickness);
    CHECK(scene.legend.unit == "mV");
    CHECK(scene.legend.ticks.front().label == "0.500 mV");
    CHECK(scene.legend.ticks.back().label == "23.0 mV");  // the reliability-visualization readout
    CHECK(scene.legend.notice == "Run ir-0007. Values are estimated.");
    CHECK(scene.prism_values == std::vector<std::size_t>{0, 1, 2});
    prisms[compat ? 0 : 1] = scene.prisms;
  }
  CHECK(prisms[0] == prisms[1]);
}

TEST_CASE("Field dataset shown unrecomputed: em.ratio threshold bands", kTags) {
  OverlaySession o(true);
  o.load_wire();
  const SyntheticSource source(o.type("metal1"));
  const auto set = source.load(ov::FieldQuantity::em_ratio);
  REQUIRE(set.ok());
  const ov::OverlayScene scene = ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"),
                                                 set.value());
  CHECK(scene.kind == ov::OverlayKind::electromigration);
  CHECK(scene.dataset.unit.empty());
  CHECK(scene.dataset.threshold == 0.8);
  REQUIRE(scene.prisms.size() == 3);
  CHECK(scene.prisms[0].rgb == ov::Rgb{0x8A, 0x91, 0x9D});  // 0.5 <= r_warn: neutral
  CHECK(scene.prisms[1].rgb == ov::Rgb{0xE5, 0xB1, 0x3A});  // warning
  CHECK(scene.prisms[2].rgb == ov::Rgb{0xF0, 0x60, 0x5D});  // 1.25 > 1: danger
  CHECK(scene.dataset.values[2].value == 1.25);
  CHECK(scene.notice.find("r_warn 0.800 and 1.0") != std::string::npos);
}

TEST_CASE("Field dataset shown unrecomputed: names, units and overlays of every quantity", kTags) {
  using Q = ov::FieldQuantity;
  CHECK(ov::quantity_name(Q::ir_current) == "ir.current");
  CHECK(ov::default_unit(Q::ir_current) == "mA");
  CHECK(ov::default_unit(Q::em_density) == "mA/µm");
  CHECK(ov::default_unit(Q::em_cut) == "mA");
  CHECK(ov::overlay_of(Q::ir_current) == ov::OverlayKind::ir_drop);
  CHECK(ov::overlay_of(Q::em_cut) == ov::OverlayKind::electromigration);
  CHECK(ov::overlay_of(Q::current_density) == ov::OverlayKind::current_density);
  ov::FieldSet set;
  set.quantity = Q::current_density;
  set.unit = "A/cm²";  // shown as M9 gives it
  set.samples = {{hefesto::db::Rect{0, 0, 1, 1}, std::nullopt, "x", 7.0}};
  CHECK(ov::field_dataset(set).unit == "A/cm²");
}

// Regression (round 7 review): the em.ratio legend spread its three band
// colours evenly over the data's range, so it showed colours (and a ramp
// between them) that no prism had.
TEST_CASE("Field dataset shown unrecomputed: the em.ratio legend matches the band colours", kTags) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    OverlaySession o(compat);
    o.load_wire();
    ov::GeometryOptions geo;
    geo.magic_compat = compat;
    for (const std::vector<double>& values :
         {std::vector<double>{0.0, 0.5}, std::vector<double>{0.2, 0.9, 1.6}, std::vector<double>{1.2, 3.0},
          std::vector<double>{0.8, 1.0}}) {
      ov::FieldSet set;
      set.quantity = ov::FieldQuantity::em_ratio;
      for (const double v : values) {
        set.samples.push_back({db::Rect{8, 6, 100, 8}, o.type("metal1"), "w", v});
      }
      const ov::OverlayScene scene =
          ov::field_scene(OverlaySession::mesh(), o.s.editor, OverlaySession::window("wire"), set, geo);
      REQUIRE_FALSE(scene.legend.ticks.empty());
      for (const ov::LegendTick& t : scene.legend.ticks) {
        INFO("ratio " << t.value);
        CHECK(ov::legend_color(scene.legend, t.value) == ov::ratio_color(t.value, set.warn_ratio));
      }
      for (std::size_t i = 0; i < values.size(); ++i) {
        CHECK(ov::legend_color(scene.legend, values[i]) == scene.prisms[i].rgb);
      }
    }
  }
}
