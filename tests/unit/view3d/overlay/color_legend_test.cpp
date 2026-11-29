// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The overlay framework (task 15.1): dropdown labels, datasets, color maps,
// thresholds and legends ("Overlay legend shows units and range").
//
// Owner: OVERLAY (round 7).

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "hefesto/view3d/overlay/dataset.hpp"
#include "hefesto/view3d/overlay/legend.hpp"

namespace ov = hefesto::view3d::overlay;

namespace {

constexpr const char* kTags = "[cap:hefesto-3d-visualization][req:Parasitic and field overlays]";

ov::Dataset caps(std::vector<double> values) {
  ov::Dataset d;
  d.name = "Total node capacitance";
  d.unit = "fF";
  for (std::size_t i = 0; i < values.size(); ++i) {
    REQUIRE(ov::add_value(d, "n" + std::to_string(i), values[i]));
  }
  return d;
}

}  // namespace

TEST_CASE("Overlay legend shows units and range: dropdown labels in order", kTags) {
  std::vector<std::string> labels;
  for (const ov::OverlayKind k : ov::kOverlayKinds) {
    labels.emplace_back(ov::overlay_label(k));
  }
  CHECK(labels == std::vector<std::string>{"None", "Capacitance heat map", "Coupling capacitance", "Resistance network",
                                           "Current density", "IR drop", "Electromigration"});
}

TEST_CASE("Overlay legend shows units and range: fit_range uses finite values only", kTags) {
  ov::Dataset d = caps({3.0, std::numeric_limits<double>::quiet_NaN(), -1.5, std::numeric_limits<double>::infinity(),
                        94.0});
  REQUIRE(ov::fit_range(d));
  CHECK(d.min == -1.5);
  CHECK(d.max == 94.0);
  ov::Dataset none = caps({std::numeric_limits<double>::quiet_NaN()});
  none.min = 5.0;
  CHECK_FALSE(ov::fit_range(none));
  CHECK(none.min == 0.0);
  CHECK(none.max == 0.0);
}

TEST_CASE("Overlay legend shows units and range: color_of clamps and handles degenerate input", kTags) {
  const ov::ColorMap heat = ov::heat_map();
  REQUIRE(heat.stops.size() == 9);
  CHECK(ov::color_of(heat, 0.0, 0.0, 10.0) == heat.stops.front());
  CHECK(ov::color_of(heat, 10.0, 0.0, 10.0) == heat.stops.back());
  CHECK(ov::color_of(heat, -5.0, 0.0, 10.0) == heat.stops.front());  // clamped
  CHECK(ov::color_of(heat, 50.0, 0.0, 10.0) == heat.stops.back());
  CHECK(ov::color_of(heat, 5.0, 0.0, 10.0) == heat.stops[4]);  // the middle stop
  CHECK(ov::color_of(heat, 7.0, 7.0, 7.0) == heat.stops[4]);   // min == max: the middle
  CHECK(ov::color_of(heat, 0.0, 10.0, 0.0) == heat.stops.front());  // reversed range used as [0, 10]
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  CHECK(ov::color_of(heat, nan, 0.0, 1.0) == ov::kNoDataColor);
  CHECK(ov::color_of(heat, inf, 0.0, 1.0) == ov::kNoDataColor);
  CHECK(ov::color_of(heat, 0.5, 0.0, inf) == ov::kNoDataColor);
  CHECK(ov::color_of(ov::ColorMap{}, 0.5, 0.0, 1.0) == ov::kNoDataColor);
  CHECK(ov::color_of(ov::ColorMap{"one", {ov::Rgb{1, 2, 3}}}, 0.9, 0.0, 1.0) == ov::Rgb{1, 2, 3});
  // Halfway between two stops: the channel mean, rounded.
  const ov::ColorMap two{"two", {ov::Rgb{0, 0, 0}, ov::Rgb{255, 100, 11}}};
  CHECK(ov::color_of(two, 0.5, 0.0, 1.0) == ov::Rgb{128, 50, 6});
  const ov::ColorMap div = ov::diverging_map();
  REQUIRE(div.stops.size() == 3);
  CHECK(div.stops.front() == ov::Rgb{0x5A, 0xA9, 0xF0});
  CHECK(div.stops.back() == ov::Rgb{0xF0, 0x60, 0x5D});
}

TEST_CASE("Overlay legend shows units and range: thresholds compare magnitudes", kTags) {
  ov::Dataset d;
  d.threshold = 1.0;
  CHECK(ov::passes_threshold(d, 1.0));
  CHECK(ov::passes_threshold(d, -2.5));
  CHECK_FALSE(ov::passes_threshold(d, 0.99));
  CHECK_FALSE(ov::passes_threshold(d, std::numeric_limits<double>::quiet_NaN()));
}

TEST_CASE("Overlay legend shows units and range: three significant digits in the dataset's unit", kTags) {
  CHECK(ov::format_value(94.0) == "94.0");
  CHECK(ov::format_value(23.0) == "23.0");
  CHECK(ov::format_value(0.023) == "0.0230");
  CHECK(ov::format_value(100.0) == "100");
  CHECK(ov::format_value(1500.0) == "1.50e+03");
  CHECK(ov::format_value(0.0) == "0.00");
  CHECK(ov::format_value(-1.125) == "-1.12");
  CHECK(ov::format_value(std::numeric_limits<double>::quiet_NaN()) == "nan");
  CHECK(ov::format_value(-std::numeric_limits<double>::infinity()) == "-inf");
  CHECK(ov::format_with_unit(9.63333, "Ω") == "9.63 Ω");
  CHECK(ov::format_with_unit(0.5, "") == "0.500");

  ov::Dataset d = caps({2.4, 94.0, 3.4, 0.0});
  REQUIRE(ov::fit_range(d));
  const ov::Legend legend = ov::make_legend(d, ov::heat_map(), 5);
  CHECK(legend.title == "Total node capacitance");
  CHECK(legend.unit == "fF");
  CHECK(legend.min == 0.0);
  CHECK(legend.max == 94.0);
  CHECK(legend.stops == ov::heat_map().stops);
  REQUIRE(legend.ticks.size() == 5);
  CHECK(legend.ticks.front().label == "0.00 fF");
  CHECK(legend.ticks[1].label == "23.5 fF");
  CHECK(legend.ticks[2].label == "47.0 fF");
  CHECK(legend.ticks.back().value == 94.0);
  CHECK(legend.ticks.back().label == "94.0 fF");
  CHECK(legend.notice.empty());
}

TEST_CASE("Overlay legend shows units and range: ticks clamped to 2..11 (E5)", kTags) {
  ov::Dataset d = caps({0.0, 10.0});
  REQUIRE(ov::fit_range(d));
  CHECK(ov::make_legend(d, ov::heat_map(), 0).ticks.size() == 2);
  CHECK(ov::make_legend(d, ov::heat_map(), -7).ticks.size() == 2);
  CHECK(ov::make_legend(d, ov::heat_map(), 1000).ticks.size() == 11);
  CHECK(ov::kMinLegendTicks == 2);
  CHECK(ov::kMaxLegendTicks == 11);
  ov::Dataset flat = caps({4.0, 4.0});
  REQUIRE(ov::fit_range(flat));
  const ov::Legend one = ov::make_legend(flat, ov::heat_map(), 5);
  REQUIRE(one.ticks.size() == 1);
  CHECK(one.ticks[0].label == "4.00 fF");
}

TEST_CASE("Overlay legend shows units and range: the notice carries run id, qualifier and no data", kTags) {
  ov::Dataset d;
  d.name = "ir.drop";
  d.unit = "mV";
  d.run_id = "ir-0042";
  d.qualifier = "estimated";
  const ov::Legend empty = ov::make_legend(d, ov::heat_map(), 5);
  CHECK(empty.notice == "No data. Run ir-0042. Values are estimated.");
}

TEST_CASE("Overlay legend shows units and range: the spec's 0.5 to 12 fF dataset", kTags) {
  ov::Dataset d = caps({12.0, 0.5, 3.0});
  REQUIRE(ov::fit_range(d));
  const ov::Legend legend = ov::make_legend(d, ov::heat_map(), 5);
  CHECK(legend.title == "Total node capacitance");
  CHECK(legend.unit == "fF");
  CHECK(legend.min == 0.5);
  CHECK(legend.max == 12.0);
  CHECK(legend.ticks.size() >= 2);
  CHECK(legend.ticks.size() <= 11);
  CHECK(legend.ticks.front().label == "0.500 fF");
  CHECK(legend.ticks.back().label == "12.0 fF");
  CHECK_FALSE(legend.stops.empty());
}

// Regression (round 7 review): a finite range wider than the largest double
// made (value - min) / (max - min) inf / inf = NaN, and the NaN position was
// cast to size_t (undefined behaviour); the legend's interior ticks were inf.
TEST_CASE("Overlay legend shows units and range: a range wider than the largest double", kTags) {
  const ov::ColorMap heat = ov::heat_map();
  CHECK(ov::color_of(heat, 1e308, -1e308, 1e308) == heat.stops.back());
  CHECK(ov::color_of(heat, -1e308, -1e308, 1e308) == heat.stops.front());
  CHECK(ov::color_of(heat, 0.0, -1e308, 1e308) == heat.stops[4]);
  const double big = std::numeric_limits<double>::max();
  CHECK(ov::color_of(heat, big, -big, big) == heat.stops.back());
  ov::Dataset d = caps({-1e308, 1e308});
  REQUIRE(ov::fit_range(d));
  const ov::Legend legend = ov::make_legend(d, heat, 5);
  REQUIRE(legend.ticks.size() == 5);
  for (const ov::LegendTick& t : legend.ticks) {
    CHECK(std::isfinite(t.value));
  }
  CHECK(legend.ticks[2].value == 0.0);
  CHECK(legend.ticks.front().value == -1e308);
  CHECK(legend.ticks.back().value == 1e308);
}

TEST_CASE("Overlay legend shows units and range: legend_color follows placed stops and hard steps", kTags) {
  ov::Legend legend;
  legend.min = 0.0;
  legend.max = 10.0;
  legend.stops = {ov::Rgb{0, 0, 0}, ov::Rgb{0, 0, 0}, ov::Rgb{200, 0, 0}, ov::Rgb{200, 0, 0}};
  legend.positions = {0.0, 0.5, 0.5, 1.0};
  CHECK(ov::legend_color(legend, 2.0) == ov::Rgb{0, 0, 0});
  CHECK(ov::legend_color(legend, 5.0) == ov::Rgb{0, 0, 0});  // at the step: the lower stop
  CHECK(ov::legend_color(legend, 5.1) == ov::Rgb{200, 0, 0});
  CHECK(ov::legend_color(legend, 99.0) == ov::Rgb{200, 0, 0});
  legend.positions.clear();  // evenly spaced: 0, 1/3, 2/3, 1
  CHECK(ov::legend_color(legend, 5.0) == ov::Rgb{100, 0, 0});
  CHECK(ov::legend_color(legend, std::numeric_limits<double>::quiet_NaN()) == ov::kNoDataColor);
  CHECK(ov::legend_color(ov::Legend{}, 1.0) == ov::kNoDataColor);
}
