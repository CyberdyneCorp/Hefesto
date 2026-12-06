// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Density reports (tasks.md 6.6): the reference text against the captured
// check_density.py logs of TAPEOUT-FILL-DEN-02, -03 and -05 (the per-tile
// values the log holds fed back through the aggregation, so the data lines
// and the report part are compared exactly), the JSON key and window order,
// Python's float repr, and the files written atomically.
//
// Owner: REPORT.

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/stepped.hpp"
#include "hefesto/tapeout/fill/report/report.hpp"

namespace fill = hefesto::tapeout::fill;
namespace db = hefesto::db;

namespace {

constexpr const char* kReport = "[cap:tapeout-fill-and-density][req:Density report]";

std::string read_case(const std::string& id) {
  std::ifstream in(std::string{HEFESTO_SOURCE_DIR} + "/tests/golden/TAPEOUT/cases/" + id +
                   "/expected/chip.check_density.log");
  REQUIRE(in.good());
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> out;
  std::stringstream in(text);
  for (std::string line; std::getline(in, line);) {
    out.push_back(line);
  }
  return out;
}

bool data_line(const std::string& line) {
  for (const char* prefix : {"XTILES: ", "YTILES: ", "XFRAC: ", "YFRAC: ", "FOM: ", "POLY: ", "LI1: ", "MET1: ",
                             "MET2: ", "MET3: ", "MET4: ", "MET5: ", "Density results for tile "}) {
    if (line.rfind(prefix, 0) == 0) {
      return true;
    }
  }
  return false;
}

std::string after_exit(const std::string& text) {
  const std::size_t at = text.find("Magic exited with status");
  REQUIRE(at != std::string::npos);
  return text.substr(text.find('\n', at) + 1);
}

/// The stepped result the log describes: the grid from XTILES/XFRAC (70
/// units per tile) and every tile's coverage values as printed.
fill::SteppedResult from_log(const std::string& log) {
  std::int64_t xtiles = 0;
  std::int64_t ytiles = 0;
  double xfrac = 1.0;
  double yfrac = 1.0;
  std::vector<fill::SteppedTile> tiles;
  for (const std::string& line : lines_of(log)) {
    const std::size_t colon = line.find(": ");
    const std::string key = colon == std::string::npos ? std::string{} : line.substr(0, colon);
    const std::string value = colon == std::string::npos ? std::string{} : line.substr(colon + 2);
    if (key == "XTILES") {
      xtiles = std::stoll(value);
    } else if (key == "YTILES") {
      ytiles = std::stoll(value);
    } else if (key == "XFRAC") {
      xfrac = std::stod(value);
    } else if (key == "YFRAC") {
      yfrac = std::stod(value);
    } else if (key == "FOM") {
      tiles.emplace_back();
      tiles.back().reference[0] = std::stod(value);
    } else if (!key.empty() && !tiles.empty()) {
      const std::vector<std::string> names = {"FOM", "POLY", "LI1", "MET1", "MET2", "MET3", "MET4", "MET5"};
      for (std::size_t l = 1; l < names.size(); ++l) {
        if (key == names[l]) {
          tiles.back().reference[l] = std::stod(value);
        }
      }
    }
  }
  const auto w = static_cast<db::Coord>(std::llround((static_cast<double>(xtiles) - 1.0 + xfrac) * 70.0));
  const auto h = static_cast<db::Coord>(std::llround((static_cast<double>(ytiles) - 1.0 + yfrac) * 70.0));
  const fill::SteppedShape shape = fill::stepped_shape(db::Rect{0, 0, w, h}, 70, 70);
  REQUIRE(shape.xtiles == xtiles);
  REQUIRE(shape.ytiles == ytiles);
  REQUIRE(static_cast<std::int64_t>(tiles.size()) == shape.tile_count());
  fill::SteppedResult result = fill::aggregate_stepped(shape, tiles);
  result.tiles = std::move(tiles);
  return result;
}

}  // namespace

TEST_CASE("Report files", kReport) {
  // Spec scenario, the reference-text part: for TAPEOUT-FILL-DEN-02, -03 and
  // -05 the text Hefesto writes has the log's data lines in order and its
  // report part byte for byte (Q-TAPEOUT-78; Magic's console lines are not
  // reproduced).
  for (const char* id : {"TAPEOUT-FILL-DEN-02", "TAPEOUT-FILL-DEN-03", "TAPEOUT-FILL-DEN-05"}) {
    INFO(id);
    const std::string expected = read_case(id);
    fill::DensityReport report;
    report.layout_file = "chip.gds";
    report.stepped = std::make_shared<const fill::SteppedResult>(from_log(expected));
    const std::string actual = fill::to_reference_text(report);
    CHECK(after_exit(actual) == after_exit(expected));
    std::vector<std::string> want;
    std::vector<std::string> got;
    for (const std::string& l : lines_of(expected)) {
      if (data_line(l)) {
        want.push_back(l);
      }
    }
    for (const std::string& l : lines_of(actual)) {
      if (data_line(l)) {
        got.push_back(l);
      }
    }
    CHECK(got == want);
    CHECK(actual.rfind("Running density checks on file chip.gds\n", 0) == 0);
  }
}

TEST_CASE("Python's float repr", kReport) {
  CHECK(fill::python_repr(0.5) == "0.5");
  CHECK(fill::python_repr(1.0) == "1.0");
  CHECK(fill::python_repr(0.0) == "0.0");
  CHECK(fill::python_repr(0.30000001192092896) == "0.30000001192092896");
  CHECK(fill::python_repr(1.0 - 60.0 / 70.0) == "0.1428571428571429");
  CHECK(fill::python_repr(0.0001) == "0.0001");
  CHECK(fill::python_repr(0.00001) == "1e-05");
  CHECK(fill::python_repr(1e16) == "1e+16");
  CHECK(fill::python_repr(123.25) == "123.25");
  CHECK(fill::python_repr(-2.5) == "-2.5");
}

namespace {

fill::DensityReport sample_report() {
  fill::DensityReport r;
  r.pdk = "ihp-sg13g2";
  r.rule_set = "ihp-density";
  r.rule_set_origin = "bundled:assets/tapeout/fill/ihp.json";
  r.boundary_source = "prBoundary";
  r.boundary = db::Rect{0, 0, 1000, 1000};
  r.um_per_unit = 1.0;
  fill::RuleResult g;
  g.rule_id = "AFil.g";
  g.layer = "1/0 + 1/22";
  g.min = 0.35;
  g.global_value = 0.095;
  g.native_not_signoff = true;
  g.pass = false;
  fill::RuleResult w;
  w.rule_id = "AFil.g2";
  w.layer = "1/0 + 1/22";
  w.scope = fill::RuleScope::window;
  w.min = 0.25;
  w.native_not_signoff = true;
  for (const auto& [x, y] : std::vector<std::pair<int, int>>{{0, 0}, {200, 0}, {0, 200}, {200, 200}}) {
    fill::DensityWindow d;
    d.window = db::Rect{x, y, x + 800, y + 800};
    d.value = x == 0 && y == 0 ? 0.3 : 0.105;
    d.pass = d.value >= 0.25;
    w.windows.push_back(d);
  }
  w.pass = false;
  r.rules = {g, w};
  r.pass = false;
  r.notes.push_back(hefesto::diag::make(fill::codes::kNativeNotSignoff, "native"));
  return r;
}

}  // namespace

TEST_CASE("the JSON report has a fixed key order and windows y then x", kReport) {
  const std::string text = fill::to_json(sample_report());
  const auto doc = nlohmann::ordered_json::parse(text);
  std::vector<std::string> keys;
  for (const auto& item : doc.items()) {
    keys.push_back(item.key());
  }
  CHECK(keys == std::vector<std::string>{"schema", "pdk", "version", "rule_set", "rule_set_origin", "boundary_source",
                                         "boundary", "pass", "notes", "rules"});
  CHECK(doc["schema"] == "hefesto.density/1");
  const auto& rules = doc["rules"];
  REQUIRE(rules.size() == 2);
  CHECK(rules[0]["id"] == "AFil.g");
  CHECK(rules[0]["value"].get<double>() == 0.095);
  CHECK(rules[0]["label"] == "native (not sign-off)");
  CHECK(rules[0]["pass"] == false);
  CHECK_FALSE(rules[0].contains("windows"));
  const auto& windows = rules[1]["windows"];
  REQUIRE(windows.size() == 4);
  CHECK(windows[1]["origin"] == nlohmann::ordered_json::array({200.0, 0.0}));
  CHECK(windows[2]["origin"] == nlohmann::ordered_json::array({0.0, 200.0}));
  CHECK(windows[0]["size"] == nlohmann::ordered_json::array({800.0, 800.0}));
  CHECK(windows[1]["value"].get<double>() == 0.105);
  CHECK(windows[1]["pass"] == false);
  // Deterministic: the same report gives the same bytes.
  CHECK(fill::to_json(sample_report()) == text);
  CHECK(text.find("\"value\": 0.095,") != std::string::npos);  // three decimals
}

TEST_CASE("write_reports writes the JSON, the table and, for exact rule sets, the reference text", kReport) {
  hefesto::platform::MemoryFileSystem fs;
  fill::ReportPaths paths;
  paths.directory = "/proj/tapeout/density";
  paths.top = "chip";
  paths.fs = &fs;
  REQUIRE(fill::write_reports(sample_report(), paths).ok());
  CHECK(fs.exists("/proj/tapeout/density/chip.json"));
  CHECK(fs.exists("/proj/tapeout/density/chip.txt"));
  CHECK_FALSE(fs.exists("/proj/tapeout/density/chip.check_density.log"));
  const auto table = fs.read("/proj/tapeout/density/chip.txt");
  REQUIRE(table.ok());
  CHECK(table.value().find("AFil.g2") != std::string::npos);
  CHECK(table.value().find("4 windows, 3 failing") != std::string::npos);
  CHECK(table.value().find("native (not sign-off)") != std::string::npos);
  CHECK(table.value().find("Verdict: FAIL") != std::string::npos);

  fill::DensityReport exact = sample_report();
  exact.layout_file = "chip.gds";
  exact.stepped = std::make_shared<const fill::SteppedResult>(from_log(read_case("TAPEOUT-FILL-DEN-02")));
  REQUIRE(fill::write_reports(exact, paths).ok());
  CHECK(fs.exists("/proj/tapeout/density/chip.check_density.log"));
}

TEST_CASE("TAPEOUT-FILL-DEN-04 replay: a too-small layout's log", kReport) {
  // Q-TAPEOUT-242 (magic-compat ON): every tile's coverage, Magic's exit
  // line, then the script's too-small line; only the log is written.
  const std::string expected = read_case("TAPEOUT-FILL-DEN-04");
  fill::SteppedResult r;
  r.shape = fill::stepped_shape(db::Rect{0, 0, 500, 900}, 70, 70);
  r.too_small = true;
  r.pass = false;
  for (const std::string& line : lines_of(expected)) {
    if (line.rfind("FOM: ", 0) == 0) {
      r.tiles.emplace_back();
    }
    const std::vector<std::string> names = {"FOM", "POLY", "LI1", "MET1", "MET2", "MET3", "MET4", "MET5"};
    for (std::size_t l = 0; l < names.size(); ++l) {
      if (line.rfind(names[l] + ": ", 0) == 0) {
        r.tiles.back().reference[l] = std::stod(line.substr(names[l].size() + 2));
      }
    }
  }
  REQUIRE(static_cast<std::int64_t>(r.tiles.size()) == r.shape.tile_count());
  fill::DensityReport report;
  report.layout_file = "chip.gds";
  report.pass = false;
  report.stepped = std::make_shared<const fill::SteppedResult>(std::move(r));
  const std::string actual = fill::to_reference_text(report);
  CHECK(after_exit(actual) == after_exit(expected));
  std::vector<std::string> want;
  std::vector<std::string> got;
  for (const std::string& l : lines_of(expected)) {
    if (data_line(l)) {
      want.push_back(l);
    }
  }
  for (const std::string& l : lines_of(actual)) {
    if (data_line(l)) {
      got.push_back(l);
    }
  }
  CHECK(got == want);
  hefesto::platform::MemoryFileSystem fs;
  REQUIRE(fill::write_reports(report, fill::ReportPaths{"/out", "chip", &fs}).ok());
  CHECK(fs.exists("/out/chip.check_density.log"));
  CHECK_FALSE(fs.exists("/out/chip.json"));
  CHECK_FALSE(fs.exists("/out/chip.txt"));
}

