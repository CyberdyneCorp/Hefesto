// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The violation browser, review notes and cross-probes (capability
// reliability-visualization; openspec/changes/m10-reliability tasks
// 10.4-10.6).
//
// Owner: VIS.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>
#include <vector>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/reliability/vis/browser.hpp"
#include "hefesto/reliability/vis/cross_probe.hpp"
#include "hefesto/reliability/vis/notes.hpp"
#include "hefesto/sim/result/result_store.hpp"
#include "vis_fixture.hpp"

using namespace hefesto::test::relvis;
using Catch::Approx;
namespace sim = hefesto::sim;

#define BROWSER "[cap:reliability-visualization][req:Violation browser]"
#define NOTES "[cap:reliability-visualization][req:Review notes]"
#define PROBE "[cap:reliability-visualization][req:Cross-probing]"

namespace {

const std::chrono::system_clock::time_point kNow{std::chrono::seconds{1798700000}};

std::string item_row(const std::string& metric, const std::string& value, const std::string& limit,
                     const std::string& ratio) {
  return "VDD,R17,wire,metal1,10.0000,5.0000,12.0000,5.4000,0.4000,,x," + metric + "," + value + "," + limit + "," +
         ratio + ",fail,JMAXM1,105.0,cosim\n";
}

const char* const kR17 = "VDD,R17,wire,metal1,10.0000,5.0000,12.0000,5.4000,VDD.n1,VDD.n2\n";

/// The settings of a user who set `reliability.review-author`.
hefesto::app::SettingsStack named(const std::string& author) {
  hefesto::app::SettingsStack settings;
  settings.set(hefesto::app::SettingLayer::user, hefesto::app::kReviewAuthor, author);
  return settings;
}

}  // namespace

TEST_CASE("rows are the grouped violations in report order", BROWSER) {
  Runs runs;
  const auto rows = rel::browser_rows(runs.em(em_rows(), em_geometry()));
  REQUIRE(rows.size() == 4);
  CHECK(rows[0].rule_id == "JMAXVIA1");
  CHECK(rows[0].cut);
  CHECK(rows[1].net == "VDD");
  CHECK(rows[1].items == std::vector<std::string>{"R1", "R2"});  // they share VDD.n2
  CHECK(rows[1].box == rel::RectUm{10.0, 5.0, 12.0, 5.4});
  CHECK(rows[1].ratio == Approx(1.2));
  CHECK(rows[2].net == "GND");
  CHECK(rows[3].status == "warn");
  CHECK(rows[3].metric == "rms");
}

TEST_CASE("Select violation (REL-VIS-06)", BROWSER) {
  Runs runs;
  rel::ViolationBrowser browser(runs.em(em_rows(), em_geometry()));
  REQUIRE(browser.size() == 4);
  browser.sort(rel::BrowserColumn::net);
  CHECK(browser.row(0).net == "GND");
  browser.sort(rel::BrowserColumn::ratio, true);
  const auto box = browser.select(0);
  REQUIRE(box);
  CHECK(box->x1 == Approx(19.98));  // the row's box and 10 % of its size
  CHECK(box->y1 == Approx(4.98));
  CHECK(box->x2 == Approx(20.22));
  CHECK(box->y2 == Approx(5.22));
  CHECK(browser.row(*browser.selected()).items == std::vector<std::string>{"R3"});
  CHECK(browser.next());
  CHECK(browser.selected() == 1U);
  CHECK(browser.previous());
  CHECK(browser.previous());
  CHECK(browser.selected() == 3U);  // wraps
}

TEST_CASE("filters keep the counts and drop a hidden selection", BROWSER) {
  Runs runs;
  rel::ViolationBrowser browser(runs.em(em_rows(), em_geometry()));
  CHECK(browser.counts() == rel::StatusCounts{{"fail", 4}, {"pass", 1}, {"unchecked", 1}, {"warn", 1}});
  CHECK(browser.counts_per_net().at("GND") == rel::StatusCounts{{"fail", 1}});
  REQUIRE(browser.select(0));
  browser.filter({"GND", "", "", ""});
  CHECK(browser.size() == 1);
  CHECK_FALSE(browser.selected());
  browser.filter({"VDD", "metal2", "warn", "rms"});
  CHECK(browser.size() == 1);
  browser.filter({"", "metal9", "", ""});
  CHECK(browser.size() == 0);
  CHECK_FALSE(browser.next());
  browser.filter({});
  CHECK(browser.select_item("VDD", "R2"));
  CHECK(browser.selected() == 1U);
  CHECK_FALSE(browser.select_item("VDD", "R5"));  // it passes
}

TEST_CASE("an IR run lists the devices over budget", BROWSER) {
  Runs runs;
  const auto rows = rel::browser_rows(runs.ir(ir_nodes(), ir_devices(), ir_geometry()));
  REQUIRE(rows.size() == 1);
  CHECK(rows[0].device == "M1000");
  CHECK(rows[0].value == Approx(23.0));
  CHECK(rows[0].limit == Approx(20.0));
  CHECK(rows[0].ratio == Approx(1.15));
  CHECK(rows[0].items == std::vector<std::string>{"R2"});
}

TEST_CASE("Note carried to a new run (REL-VIS-07)", NOTES) {
  Runs runs;
  const auto first = runs.em(item_row("avg", "1.200000e+00", "1.000000e+00", "1.200000e+00"), kR17);
  const auto row = rel::browser_rows(first).at(0);
  REQUIRE(rel::mark_reviewed(runs.files, first.run, row, "wide enough", named("A. Person"), kNow).ok());
  const auto before = runs.files.read(first.run.folder / "em-items.csv").value();
  // The value changed, the key did not.
  const auto second = runs.em(item_row("avg", "1.300000e+00", "1.000000e+00", "1.300000e+00"), kR17,
                              "20261107-100000-core-em");
  const auto rows = rel::browser_rows(second);
  const auto shown = rel::shown_notes(runs.files, second.run, rows);
  REQUIRE(shown.ok());
  REQUIRE(shown.value().contains(rel::note_key(rows.at(0))));
  const auto& note = shown.value().at(rel::note_key(rows.at(0)));
  CHECK(note.from_run == first.run.id);
  CHECK(note.note.comment == "wide enough");
  CHECK(note.note.status == "reviewed");
  CHECK(note.note.author == "A. Person");
  CHECK(runs.files.read(first.run.folder / "em-items.csv").value() == before);
  const auto own = rel::shown_notes(runs.files, first.run, rel::browser_rows(first));
  REQUIRE(own.ok());
  CHECK(own.value().begin()->second.from_run.empty());
}

TEST_CASE("No display name", NOTES) {
  Runs runs;
  const auto data = runs.em(em_rows(), em_geometry());
  const auto rows = rel::browser_rows(data);
  REQUIRE(rel::mark_reviewed(runs.files, data.run, rows.at(0), "x", named(""), kNow).ok());
  REQUIRE(rel::mark_reviewed(runs.files, data.run, rows.at(0), "y", hefesto::app::SettingsStack{}, kNow).ok());  // replaces the note
  const json doc = json::parse(runs.files.read(data.run.folder / "review.json").value());
  REQUIRE(doc.size() == 1);
  CHECK(doc[0]["author"] == "");
  CHECK(doc[0]["comment"] == "y");
  CHECK(doc[0]["key"]["box"] == json::array({20.0, 5.0, 20.2, 5.2}));
  CHECK(doc[0]["time"].get<std::string>().ends_with("Z"));
}

TEST_CASE("The author comes only from the user's own preferences", NOTES) {
  using hefesto::app::SettingLayer;
  hefesto::app::SettingsStack settings;
  hefesto::app::install_builtin_defaults(settings);
  CHECK(settings.effective("reliability.review-author")->value.empty());
  CHECK(rel::review_author(settings).empty());
  for (const SettingLayer layer : {SettingLayer::pdk, SettingLayer::project, SettingLayer::session}) {
    settings.set(layer, hefesto::app::kReviewAuthor, "Somebody");
  }
  CHECK(rel::review_author(settings).empty());
  Runs runs;  // the preferences file is the user layer
  runs.write("/s/preferences.json", R"({"reliability.review-author": " A. Person "})");
  REQUIRE(hefesto::app::load_preferences(runs.files, "/s/preferences.json", settings).ok());
  CHECK(rel::review_author(settings) == "A. Person");
  CHECK(rel::review_author(named(std::string(257, 'a'))).empty());
  CHECK(rel::review_author(named("a\nb")).empty());
  CHECK(rel::review_author(named("   ")).empty());
}

TEST_CASE("unreadable and oversized review files are refused and kept", NOTES) {
  Runs runs;
  const auto data = runs.em(em_rows(), em_geometry());
  const auto rows = rel::browser_rows(data);
  const std::string path = data.run.folder.generic_string() + "/review.json";
  runs.write(path, "[{\"key\": 3}]");
  CHECK(rel::shown_notes(runs.files, data.run, rows).error().code == "REL-VIS-003");
  CHECK(rel::mark_reviewed(runs.files, data.run, rows[0], "", named(""), kNow).error().code == "REL-VIS-003");
  CHECK(runs.files.read(path).value() == "[{\"key\": 3}]");
  rel::Limits limits;
  limits.review_file_bytes = 100;
  CHECK(rel::parse_notes(std::string(101, ' '), limits).error().code == "REL-LIMIT-005");
  runs.write(path, "[]");
  CHECK(rel::mark_reviewed(runs.files, data.run, rows[0], "", named(""), kNow, limits).error().code == "REL-LIMIT-005");
}

TEST_CASE("Show current waveform (REL-VIS-08)", PROBE) {
  Runs runs;
  const json used{{"staleness", {{"job", "c1"}}}, {"window", {0.0, 2e-9}}};
  const auto data = runs.em(item_row("avg", "1.200000e+00", "1.000000e+00", "1.200000e+00"), kR17,
                            "20261106-100000-core-em", used);
  const sim::ResultStore store{&runs.files, "/p/sim"};
  const auto volts = [](const char* name, std::vector<double> v) {
    return sim::Vector{name, "voltage", false, std::move(v), {}, {}};
  };
  REQUIRE(store.write_raw(sim::JobId{"c1"}, "tran",
                          {sim::Vector{"time", "time", false, {0.0, 1e-9, 2e-9}, {}, {}},
                           volts("v(xdut.vdd.g1)", {1.0, 1.0, 1.0}), volts("v(xdut.vdd.g2)", {1.0, 0.998, 0.997})})
              .ok());
  runs.write("/p/sim/c1/deck.spice", "* deck\nRgrid_VDD_17 VDD.g1 VDD.g2 2.0\n.end\n");
  const auto trace = rel::current_trace(runs.files, "/p", data, "VDD", "R17");
  if (!trace.ok()) {
    FAIL(trace.error().text);
  }
  CHECK(trace.value().job == "c1");
  CHECK(trace.value().name == "I(VDD/R17)");
  REQUIRE(trace.value().current.i.size() == 3);
  CHECK(trace.value().current.i[1] == Approx(1e-3));
  CHECK(trace.value().current.i[2] == Approx(1.5e-3));
  REQUIRE(trace.value().lines.size() == 2);
  CHECK(trace.value().lines[0].label == "avg");
  CHECK(trace.value().lines[0].value_a == Approx(1.2e-3));
  CHECK(trace.value().lines[1].label == "limit");
  CHECK(trace.value().lines[1].value_a == Approx(1e-3));
  CHECK(trace.value().t2 == 2e-9);
}

TEST_CASE("an item without a co-simulated network has no current trace", PROBE) {
  Runs runs;
  const auto data = runs.em(em_rows(), em_geometry());
  const auto trace = rel::current_trace(runs.files, "/p", data, "VDD", "R1");
  REQUIRE_FALSE(trace.ok());
  CHECK(trace.error().code == "REL-VIS-004");
  CHECK(trace.error().text == "No current trace for VDD/R1: run 20261106-100000-core-em does not store it");
}

TEST_CASE("No schematic", PROBE) {
  Runs runs;
  const auto rows = rel::browser_rows(runs.em(em_rows(), em_geometry()));
  const auto none = rel::schematic_target(rows.at(0), {});
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().text == "No schematic net for VDD");
  rel::SchematicLookup lookup;
  lookup.net = [](std::string_view) { return std::optional<std::string>{"vdd"}; };
  const auto found = rel::schematic_target(rows.at(0), lookup);
  REQUIRE(found.ok());
  CHECK(found.value().name == "vdd");
  CHECK_FALSE(found.value().instance);
}

TEST_CASE("a layout selection finds its results", PROBE) {
  Runs runs;
  const auto ir = runs.ir(ir_nodes(), ir_devices(), ir_geometry());
  const auto device = rel::results_for(ir, {"", "M1000"});
  REQUIRE(device.ok());
  CHECK(device.value().max_drop_mv == Approx(23.0));
  CHECK(rel::results_for(ir, {"VDD", ""}).value().devices.size() == 2);
  const auto em = runs.em(em_rows(), em_geometry());
  CHECK(rel::results_for(em, {"GND", ""}).value().em.size() == 1);
  CHECK(rel::results_for(em, {"nc", ""}).error().text == "No reliability result for nc");
}
