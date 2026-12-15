// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Mapping violations to layout (tasks.md 11.6; digital-flow-results
// "Mapping results to layout"; golden DF-RES-11): exact micron conversion
// with round-half-away-from-zero, one off-grid warning per report, feedback
// areas grouped by category with show/hide, next/previous, and violations
// located by net or pin through a NetLocator (the final DEF) or listed
// without a location (DIGITAL-RESULT-003). Native (design D5).
// Owner: RESULTS.

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>

#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/reports/mapping.hpp"

namespace reports = hefesto::digital::reports;
namespace codes = hefesto::digital::codes;
namespace db = hefesto::db;
using reports::InternalScale;

namespace {

constexpr InternalScale kSky130{5, 1};  // 0.005 um per internal unit

reports::Violation box(std::string category, std::string x0, std::string y0, std::string x1, std::string y1) {
  reports::Violation v;
  v.category = std::move(category);
  v.shape = reports::Shape::box;
  v.points = {{std::move(x0), std::move(y0)}, {std::move(x1), std::move(y1)}};
  return v;
}

reports::Violation antenna(std::string net, std::string pin = {}) {
  reports::Violation v;
  v.category = "antenna";
  v.net = std::move(net);
  v.pin = std::move(pin);
  return v;
}

class FakeDef final : public reports::NetLocator {
 public:
  std::optional<db::Rect> net_area(std::string_view net) const override {
    return net == "n1" ? std::optional{db::Rect{0, 0, 100, 10}} : std::nullopt;
  }
  std::optional<db::Rect> pin_area(std::string_view instance, std::string_view pin) const override {
    return instance == "_7_" && pin == "A" ? std::optional{db::Rect{50, 50, 60, 60}} : std::nullopt;
  }
};

bool has_code(const reports::MappedReport& m, std::string_view code) {
  for (const auto& d : m.diagnostics) {
    if (d.code == code) {
      return true;
    }
  }
  return false;
}

}  // namespace

TEST_CASE("Zoom to a DRC violation", "[cap:digital-flow-results][req:Mapping results to layout]") {
  reports::Report r;
  r.violations.push_back(box("met1.2", "10.000", "20.000", "10.140", "21.000"));
  r.violations.back().description = "Metal1 spacing < 0.14um (met1.2)";
  const auto mapped = reports::map_violations(r, kSky130);
  REQUIRE(mapped.items.size() == 1);
  REQUIRE(mapped.items[0].area);
  CHECK(*mapped.items[0].area == db::Rect{2000, 4000, 2028, 4200});
  CHECK(mapped.items[0].text == "met1.2: Metal1 spacing < 0.14um (met1.2)");
  CHECK(reports::center_of(*mapped.items[0].area) == db::Point{2014, 4100});
  CHECK(mapped.diagnostics.empty());
}

TEST_CASE("Antenna net without DEF", "[cap:digital-flow-results][req:Mapping results to layout]") {
  reports::Report r;
  r.violations.push_back(antenna("n1"));
  r.violations.push_back(antenna("n2"));
  const auto mapped = reports::map_violations(r, kSky130, nullptr);
  REQUIRE(mapped.items.size() == 2);
  CHECK_FALSE(mapped.items[0].area);
  CHECK_FALSE(mapped.items[1].area);
  REQUIRE(mapped.diagnostics.size() == 1);  // one note per report
  CHECK(mapped.diagnostics[0].code == codes::kNoLocation);
  CHECK(mapped.diagnostics[0].text.find("final DEF is needed to locate nets") != std::string::npos);
}

TEST_CASE("Nets and instance pins are located through the final DEF (DF-RES-11)",
          "[cap:digital-flow-results][req:Mapping results to layout]") {
  reports::Report r;
  r.violations.push_back(antenna("n1"));
  r.violations.push_back(antenna("n9", "_7_/A"));
  r.violations.push_back(antenna("n9"));
  const FakeDef def;
  const auto mapped = reports::map_violations(r, kSky130, &def);
  CHECK(*mapped.items[0].area == db::Rect{0, 0, 100, 10});
  CHECK(*mapped.items[1].area == db::Rect{50, 50, 60, 60});  // the pin, not the net
  CHECK_FALSE(mapped.items[2].area);                           // not in the DEF: listed without a location
  CHECK_FALSE(has_code(mapped, codes::kNoLocation));
}

TEST_CASE("Off-grid coordinates round half away from zero, warned once per report",
          "[cap:digital-flow-results][req:Mapping results to layout]") {
  bool off = false;
  CHECK(reports::microns_to_internal("0.0125", kSky130, off) == 3);  // 2.5 units -> 3
  CHECK(off);
  CHECK(reports::microns_to_internal("-0.0125", kSky130, off) == -3);
  CHECK(reports::microns_to_internal("0.0124", kSky130, off) == 2);
  CHECK(reports::microns_to_internal("1e-2", kSky130, off) == 2);
  CHECK_FALSE(off);
  CHECK_FALSE(reports::microns_to_internal("1e30", kSky130, off));  // outside the plane
  CHECK_FALSE(reports::microns_to_internal("abc", kSky130, off));
  CHECK(reports::microns_to_internal("0.000000000000000001", kSky130, off) == 0);
  CHECK(off);
  reports::Report r;
  r.violations.push_back(box("a", "0.0125", "0", "1", "1"));
  r.violations.push_back(box("a", "0.0175", "0", "1", "1"));
  const auto mapped = reports::map_violations(r, kSky130);
  REQUIRE(mapped.diagnostics.size() == 1);
  CHECK(mapped.diagnostics[0].code == codes::kResultOffGrid);
  CHECK(mapped.items[1].area->x0 == 4);  // 3.5 -> 4
}

TEST_CASE("Violations are grouped by category with counts, hidden categories are skipped by next/previous",
          "[cap:digital-flow-results][req:Mapping results to layout]") {
  reports::Report r;
  r.violations.push_back(box("met1.2", "0", "0", "1", "1"));
  r.violations.push_back(box("li.1", "1", "1", "2", "2"));
  r.violations.push_back(box("met1.2", "2", "2", "3", "3"));
  r.violations.push_back(antenna("n1"));
  auto mapped = reports::map_violations(r, kSky130);
  CHECK(mapped.categories == std::vector<reports::CategoryCount>{{"met1.2", 2, true}, {"li.1", 1, true}, {"antenna", 1, true}});
  reports::ViolationCursor cursor{mapped};
  CHECK(cursor.next() == 0);
  CHECK(cursor.next() == 1);
  CHECK(cursor.next() == 2);
  CHECK(cursor.next() == 0);  // wraps; the antenna violation has no location
  CHECK(cursor.previous() == 2);
  REQUIRE(cursor.set_visible("met1.2", false));
  CHECK(cursor.next() == 1);
  CHECK(cursor.next() == 1);
  CHECK_FALSE(cursor.set_visible("nope", false));
  REQUIRE(cursor.set_visible("li.1", false));
  CHECK_FALSE(cursor.next());
}

TEST_CASE("Polygon points are mapped and bounded", "[cap:digital-flow-results][req:Mapping results to layout]") {
  reports::Report r;
  reports::Violation v;
  v.category = "met1.2";
  v.shape = reports::Shape::polygon;
  v.points = {{"10", "20"}, {"10.14", "20"}, {"10.14", "21"}, {"10", "21"}};
  r.violations.push_back(v);
  const auto mapped = reports::map_violations(r, kSky130);
  CHECK(*mapped.items[0].area == db::Rect{2000, 4000, 2028, 4200});
  CHECK(mapped.items[0].points.size() == 4);
}
