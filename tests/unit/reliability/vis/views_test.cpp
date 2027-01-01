// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The views of a stored run: datasets, heat map, time cursor, export and
// plugin overlays (capability reliability-visualization; openspec/changes/
// m10-reliability tasks 10.1-10.3, 10.7).
//
// Owner: VIS.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

#include "../cmd/session_fixture.hpp"
#include "fixture.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/plugin/overlay/store.hpp"
#include "hefesto/reliability/vis/export.hpp"
#include "hefesto/reliability/vis/heat_map.hpp"
#include "hefesto/reliability/vis/plugin_overlay.hpp"
#include "hefesto/reliability/vis/time_cursor.hpp"
#include "hefesto/reliability/vis/vis.hpp"
#include "vis_fixture.hpp"

using namespace hefesto::test::relvis;
namespace overlay = hefesto::view3d::overlay;
namespace display = hefesto::display;
using Catch::Approx;
using hefesto::test::rel::env;

#define DATASETS "[cap:reliability-visualization][req:Overlay datasets]"
#define HEATMAP "[cap:reliability-visualization][req:2D heat map]"
#define SCRUB "[cap:reliability-visualization][req:Time scrubbing]"
#define PARITY "[cap:reliability-visualization][req:Touch and platform parity]"

namespace {

const rel::VisDataset& named(const std::vector<rel::VisDataset>& sets, overlay::FieldQuantity quantity) {
  const auto it = std::find_if(sets.begin(), sets.end(), [&](const auto& s) { return s.quantity == quantity; });
  REQUIRE(it != sets.end());
  return *it;
}

/// A canvas that keeps the pixels as 0xRRGGBB, black at first.
class TestCanvas final : public display::ExportCanvas {
 public:
  TestCanvas(int width, int height) : width_(width), pixels_(static_cast<std::size_t>(width * height), 0U) {}
  [[nodiscard]] int width() const override { return width_; }
  [[nodiscard]] int height() const override { return static_cast<int>(pixels_.size()) / width_; }
  void fill(int x0, int y0, int x1, int y1, std::uint32_t rgb, double alpha) override {
    for (int y = std::max(y0, 0); y < std::min(y1, height()); ++y) {
      for (int x = std::max(x0, 0); x < std::min(x1, width_); ++x) {
        pixels_[static_cast<std::size_t>(y * width_ + x)] = alpha > 0.0 ? rgb : at(x, y);
      }
    }
  }
  [[nodiscard]] std::uint32_t at(int x, int y) const { return pixels_[static_cast<std::size_t>(y * width_ + x)]; }

 private:
  int width_;
  std::vector<std::uint32_t> pixels_;
};

std::uint32_t packed(const overlay::Rgb& c) {
  return (std::uint32_t{c[0]} << 16U) | (std::uint32_t{c[1]} << 8U) | c[2];
}

}  // namespace

TEST_CASE("Values come from the run (REL-VIS-01)", DATASETS) {
  Runs runs;
  const auto data = runs.ir(ir_nodes(), ir_devices(), ir_geometry());
  const auto sets = rel::datasets(data);
  const auto& drop = named(sets, overlay::FieldQuantity::ir_drop);
  CHECK(drop.unit == "mV");
  CHECK(drop.run_id == data.run.id);
  const rel::Region* region = rel::region_at(drop, 28.0, 1.0);
  REQUIRE(region != nullptr);
  CHECK(region->key == "VDD.n12");
  CHECK(rel::readout(drop, region->value) == "23.0 mV");
}

TEST_CASE("Wire split between its two nodes", DATASETS) {
  Runs runs;
  const auto data = runs.ir(ir_nodes(), ir_devices(), ir_geometry());
  const auto sets = rel::datasets(data);
  const auto& drop = named(sets, overlay::FieldQuantity::ir_drop);
  REQUIRE(drop.regions.size() == 4);
  CHECK(drop.regions[0].rect == rel::RectUm{0.0, 0.0, 5.0, 2.0});
  CHECK(drop.regions[0].value == Approx(10.0));
  CHECK(drop.regions[1].rect == rel::RectUm{5.0, 0.0, 10.0, 2.0});
  CHECK(drop.regions[1].value == Approx(14.0));
}

TEST_CASE("the EM datasets show the stored ratio, value and cuts", DATASETS) {
  Runs runs;
  const auto data = runs.em(em_rows(), em_geometry());
  const auto sets = rel::datasets(data);
  const auto& ratio = named(sets, overlay::FieldQuantity::em_ratio);
  const auto& density = named(sets, overlay::FieldQuantity::em_density);
  const auto& cut = named(sets, overlay::FieldQuantity::em_cut);
  CHECK(ratio.regions.size() == 7);  // one per item, its worst metric
  CHECK(ratio.max == Approx(1.25));
  const auto* unchecked = rel::region_at(ratio, 55.0, 5.5);
  REQUIRE(unchecked != nullptr);
  CHECK(std::isnan(unchecked->value));
  CHECK(rel::readout(ratio, unchecked->value) == "unchecked");
  const auto* wire = rel::region_at(density, 10.5, 5.2);
  REQUIRE(wire != nullptr);
  CHECK(wire->value == Approx(3.0));  // 1.2 mA over 0.4 µm
  REQUIRE(cut.regions.size() == 1);
  CHECK(cut.regions[0].value == Approx(0.375));
}

TEST_CASE("ir.current says why it has no regions", DATASETS) {
  Runs runs;
  const auto sets = rel::datasets(runs.ir(ir_nodes(), ir_devices(), ir_geometry()));
  const auto& current = named(sets, overlay::FieldQuantity::ir_current);
  CHECK(current.regions.empty());
  CHECK_FALSE(current.unavailable.empty());
}

TEST_CASE("the 3D field set has the values, range and run of the 2D dataset", DATASETS) {
  Runs runs;
  const auto sets = rel::datasets(runs.em(em_rows(), em_geometry()));
  const auto& ratio = named(sets, overlay::FieldQuantity::em_ratio);
  const auto field = rel::to_field_set(ratio, *env().technology, 0.01);
  REQUIRE(field.samples.size() == ratio.regions.size());
  for (std::size_t k = 0; k < field.samples.size(); ++k) {
    CHECK(field.samples[k].key == ratio.regions[k].key);
    CHECK((field.samples[k].value == ratio.regions[k].value ||
           (std::isnan(field.samples[k].value) && std::isnan(ratio.regions[k].value))));
  }
  CHECK(field.run_id == ratio.run_id);
  CHECK(field.samples[1].area == hefesto::db::Rect{1000, 500, 1100, 540});
  const auto dataset = overlay::field_dataset(field);
  CHECK(dataset.max == ratio.max);
}

TEST_CASE("a malformed or cut run file is reported", DATASETS) {
  CHECK(rel::parse_nodes_csv("x\n").error().code == "REL-VIS-003");
  const auto bad = rel::parse_nodes_csv(std::string{kNodes} + ir_nodes() + "VDD,VDD.n9,1,2,metal1,abc,0\n");
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.error().text.find("5") != std::string::npos);  // the line
  rel::Limits limits;
  limits.run_file_rows = 2;
  const auto cut = rel::parse_nodes_csv(std::string{kNodes} + ir_nodes(), limits);
  REQUIRE(cut.ok());
  CHECK(cut.value().rows.size() == 2);
  CHECK(cut.value().truncated);
}

TEST_CASE("Violation visible when zoomed out (REL-VIS-02)", HEATMAP) {
  Runs runs;
  const auto data = runs.em(
      "VDD,R1,cut,via1,1000.0000,1000.0000,1000.2000,1000.2000,,1,down,avg,3.750000e-01,3.000000e-01,1.250000e+00,"
      "fail,JMAXVIA1,105.0,sim\n",
      "VDD,R1,cut,via1,1000.0000,1000.0000,1000.2000,1000.2000,VDD.n1,VDD.n2\n");
  const auto sets = rel::datasets(data);
  const auto& ratio = named(sets, overlay::FieldQuantity::em_ratio);
  const rel::HeatView chip{0.0, 0.0, 800.0 / 2000.0, 800, 800};
  const auto scene = rel::heat_map_scene(ratio, chip);
  CHECK(scene.rects.empty());
  REQUIRE(scene.markers.size() == 1);
  CHECK(scene.markers[0].bin_x == 50);  // pixel 400
  CHECK(scene.markers[0].bin_y == 50);
  CHECK(scene.markers[0].rgb == overlay::ratio_color(1.25, 0.8));
  TestCanvas canvas(800, 800);
  rel::draw_heat_map(canvas, scene);
  CHECK(canvas.at(403, 403) == packed(overlay::ratio_color(1.25, 0.8)));
  CHECK(canvas.at(420, 403) == 0U);
}

TEST_CASE("the worst item of a bin gives its marker and the worst rectangle is on top", HEATMAP) {
  rel::VisDataset d;
  d.quantity = overlay::FieldQuantity::em_ratio;
  d.regions = {{{1.0, 1.0, 1.1, 1.1}, "via1", "A", "A/R1", "R1", 1.5},
               {{1.2, 1.0, 1.3, 1.1}, "via1", "A", "A/R2", "R2", 0.2},
               {{20.0, 20.0, 60.0, 40.0}, "metal1", "A", "A/R3", "R3", 0.9},
               {{20.0, 20.0, 60.0, 40.0}, "metal1", "A", "A/R4", "R4", 0.3}};
  d.max = 1.5;
  const auto scene = rel::heat_map_scene(d, rel::HeatView{0.0, 0.0, 1.0, 100, 100});
  REQUIRE(scene.markers.size() == 1);
  CHECK(scene.markers[0].region == 0);
  REQUIRE(scene.rects.size() == 2);
  CHECK(scene.rects.back().region == 2);
}

TEST_CASE("opacity, user range, budget, hatch and the legend", HEATMAP) {
  Runs runs;
  auto data = runs.ir(ir_nodes(), ir_devices(), ir_geometry(), dynamic_run());
  data.stale = true;
  data.run.estimated = true;
  const auto sets = rel::datasets(data);
  const auto& drop = named(sets, overlay::FieldQuantity::ir_drop);
  rel::HeatMapOptions options;
  options.budget_mv = rel::drop_budget_mv(data.run);
  REQUIRE(options.budget_mv);
  CHECK(*options.budget_mv == Approx(20.0));
  const rel::HeatView view{0.0, 0.0, 10.0, 300, 20};
  auto scene = rel::heat_map_scene(drop, view, options);
  CHECK(scene.legend.run_id == data.run.id);
  CHECK(scene.legend.qualifier == "estimated");
  CHECK(scene.legend.notice.find("stale") != std::string::npos);
  CHECK(scene.legend.scale.unit == "mV");
  CHECK(scene.legend.scale.min == 0.0);
  CHECK(scene.legend.scale.max == Approx(23.0));
  REQUIRE(scene.legend.thresholds.size() == 1);
  CHECK(scene.legend.thresholds[0].label == "budget");
  CHECK(scene.rects.front().alpha == Approx(0.7));
  options.opacity_percent = 250;
  options.range_max = 14.0;
  options.log_scale = true;
  scene = rel::heat_map_scene(drop, view, options);
  CHECK(scene.rects.front().alpha == Approx(1.0));
  CHECK(scene.legend.scale.max == Approx(14.0));
  CHECK(scene.legend.log_scale);
  const auto em = rel::datasets(runs.em(em_rows(), em_geometry()));
  const auto hatched = rel::heat_map_scene(named(em, overlay::FieldQuantity::em_ratio), {0.0, 0.0, 10.0, 700, 100});
  CHECK(std::count_if(hatched.rects.begin(), hatched.rects.end(), [](const auto& r) { return r.hatched; }) == 1);
}

TEST_CASE("Overlay not saved (REL-VIS-03)", HEATMAP) {
  hefesto::test::relrun::Session s;
  s.edit();
  REQUIRE(s.run("save /w/off").ok());
  const std::string off = s.read("/w/off.mag");
  REQUIRE(s.run("load core").ok());
  Runs runs;
  const auto sets = rel::datasets(runs.ir(ir_nodes(), ir_devices(), ir_geometry()));
  const auto scene = rel::heat_map_scene(sets.front(), {0.0, 0.0, 10.0, 300, 20});
  REQUIRE_FALSE(scene.rects.empty());
  hefesto::plugin::overlay::Store store;
  rel::StoreOverlayHost host(store);
  REQUIRE(rel::publish_overlays(&host, sets, "core", 0.01).ok());
  REQUIRE(s.run("load off").ok());
  REQUIRE(s.run("save /w/on").ok());
  CHECK(s.read("/w/on.mag") == off);
}

TEST_CASE("Jump to worst time (REL-VIS-05)", SCRUB) {
  Runs runs;
  const auto data = runs.ir(ir_nodes(), ir_devices(), ir_geometry(), dynamic_run());
  rel::TimeCursor cursor(data);
  REQUIRE(cursor.enabled());
  std::string job;
  double viewer = 0.0;
  cursor.link([&](std::string_view id, double t) {
    job = id;
    viewer = t;
  });
  REQUIRE(cursor.move_to_worst());
  CHECK(cursor.time() == 4.2e-9);
  CHECK(job == "j7");
  CHECK(viewer == 4.2e-9);
  cursor.viewer_moved("j7", 3e-9);
  CHECK(cursor.time() == 3e-9);
  cursor.viewer_moved("other", 5e-9);
  CHECK(cursor.time() == 3e-9);
  cursor.move_to(1.0);  // clamped to the window
  CHECK(cursor.time() == 1e-8);
}

TEST_CASE("a static run has no time cursor", SCRUB) {
  Runs runs;
  rel::TimeCursor cursor(runs.ir(ir_nodes(), ir_devices(), ir_geometry()));
  CHECK_FALSE(cursor.enabled());
  CHECK_FALSE(cursor.move_to_worst());
  CHECK_FALSE(cursor.time());
}

TEST_CASE("the heat map exports as a PNG with its legend", PARITY) {
  Runs runs;
  const auto sets = rel::datasets(runs.em(em_rows(), em_geometry()));
  display::LayoutScene layout;
  layout.bounds = {0, 0, 6000, 1000};
  display::ExportOptions options;
  options.width = 640;
  options.height = 480;
  std::ostringstream plain;
  std::ostringstream with;
  std::ostringstream again;
  REQUIRE(display::export_png(layout, options, plain).ok());
  REQUIRE(rel::export_heat_map_png(layout, sets.front(), 0.01, {}, options, with).ok());
  REQUIRE(rel::export_heat_map_png(layout, sets.front(), 0.01, {}, options, again).ok());
  CHECK(with.str().starts_with("\x89PNG"));
  CHECK(with.str() == again.str());
  CHECK(with.str() != plain.str());
  options.width = 0;
  std::ostringstream none;
  CHECK_FALSE(rel::export_heat_map_png(layout, sets.front(), 0.01, {}, options, none).ok());
}

TEST_CASE("the legend's text is drawn in its panel", PARITY) {
  rel::VisDataset d;
  d.quantity = overlay::FieldQuantity::em_ratio;
  d.run_id = "20261106-100000-core-em";
  d.max = 1.25;
  TestCanvas canvas(500, 300);
  rel::draw_heat_map(canvas, rel::heat_map_scene(d, {0.0, 0.0, 1.0, 500, 300}));
  int text = 0;
  for (int y = 0; y < 300; ++y) {
    for (int x = 0; x < 500; ++x) {
      text += canvas.at(x, y) == 0xE8EBF0U ? 1 : 0;
    }
  }
  CHECK(text > 200);
  CHECK(canvas.at(499, 299) == 0U);
}

TEST_CASE("the datasets are offered to plugins as read-only overlays", DATASETS) {
  Runs runs;
  const auto sets = rel::datasets(runs.em(em_rows(), em_geometry()));
  hefesto::plugin::overlay::Store store;
  rel::StoreOverlayHost host(store);
  REQUIRE(rel::publish_overlays(&host, sets, "core", 0.01).ok());
  const auto published = store.find(rel::kOverlayPublisher, "em.ratio");
  REQUIRE(published != nullptr);
  CHECK(published->cell == "core");
  CHECK(published->items.size() == 6);  // the unchecked item has no value
  CHECK(published->items[0].values == std::vector<double>{1.25});
  CHECK(rel::publish_overlays(nullptr, sets, "core", 0.01).ok());  // no plugin host: nothing happens
  REQUIRE(rel::publish_overlays(&host, {}, "core", 0.01).ok());
  CHECK(store.find(rel::kOverlayPublisher, "em.ratio") == nullptr);
}
