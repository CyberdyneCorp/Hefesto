// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Report readers (tasks.md 11.5; digital-flow-results "Magic DRC report",
// "OpenROAD routing DRC report", "KLayout report databases", "Antenna
// report", "LVS report", "Results input limits"; golden DF-RES-06..10).
// Hand-made reports follow the spec grammars; the spm run's reports are a
// copy of the captured LibreLane 3.0.17 fixture (data/results/NOTICE.txt).
// The readers are native: no magic-compat branch (design D5).
// Owner: RESULTS.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "digital_fixture.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/reports/reports.hpp"
#include "hefesto/platform/file_system.hpp"

namespace reports = hefesto::digital::reports;
namespace codes = hefesto::digital::codes;
namespace test = hefesto::digital::test;
using reports::Shape;
using reports::UmPoint;

namespace {

const std::string kSplit(40, '-');

bool has_code(const reports::Report& r, std::string_view code) {
  for (const auto& d : r.diagnostics) {
    if (d.code == code) {
      return true;
    }
  }
  return false;
}

std::string fixture_report(std::string_view step_and_file) {
  return test::read_file(test::data("results/spm_run/runs/fixture/" + std::string{step_and_file}));
}

}  // namespace

TEST_CASE("Parse one rule block", "[cap:digital-flow-results][req:Magic DRC report]") {
  const std::string text = "spm\n" + kSplit + "\nMetal1 spacing < 0.14um (met1.2)\n" + kSplit +
                           "\n 10.000um 20.000um 10.140um 21.000um\n" + kSplit + "\n[INFO] COUNT: 1\n";
  const auto r = reports::read_magic_drc(text);
  REQUIRE(r.diagnostics.empty());
  REQUIRE(r.violations.size() == 1);
  const auto& v = r.violations[0];
  CHECK(r.cell == "spm");
  CHECK(v.cell == "spm");
  CHECK(v.category == "met1.2");
  CHECK(v.description == "Metal1 spacing < 0.14um (met1.2)");
  CHECK(v.shape == Shape::box);
  CHECK(v.points == std::vector<UmPoint>{{"10.000", "20.000"}, {"10.140", "21.000"}});
  CHECK(v.multiplicity == 1);
}

TEST_CASE("Magic DRC report: two rules, duplicate boxes and interleaved [INFO] lines (DF-RES-06)",
          "[cap:digital-flow-results][req:Magic DRC report]") {
  const std::string text = "spm\n" + kSplit + "\n[INFO] interleaved\nMetal1 spacing < 0.14um (met1.2)\n" + kSplit +
                           "\n 1.000um 2.000um 1.140um 3.000um\n\n 1.000um 2.000um 1.140um 3.000um\n[INFO] x\n" +
                           " 5.000um 5.000um 5.500um 5.500um\n" + kSplit + "\nLocal interconnect width < 0.17um\n" +
                           kSplit + "\n 0.000um 0.000um 0.100um 0.100um\n" + kSplit +
                           "\n[INFO] COUNT: 4\n[INFO] Should be divided by 3 or 4\n\n";
  const auto r = reports::read_magic_drc(text);
  REQUIRE(r.diagnostics.empty());
  REQUIRE(r.violations.size() == 3);
  CHECK(r.violations[0].category == "met1.2");
  CHECK(r.violations[0].multiplicity == 2);  // Q-DIGITAL-4: identical boxes merged
  CHECK(r.violations[1].multiplicity == 1);
  CHECK(r.violations[2].category == "Local interconnect width < 0.17um");  // no rule id: the why-text
  CHECK(r.violations[2].points[1] == UmPoint{"0.100", "0.100"});
}

TEST_CASE("Magic DRC report of the captured spm run is clean", "[cap:digital-flow-results][req:Magic DRC report]") {
  const auto r = reports::read_magic_drc(fixture_report("64-magic-drc/reports/drc.magic.rpt"));
  CHECK(r.diagnostics.empty());
  CHECK(r.cell == "spm");
  CHECK(r.violations.empty());
}

TEST_CASE("Malformed Magic DRC report keeps the violations before it",
          "[cap:digital-flow-results][req:Untrusted results and platform availability]") {
  const std::string text = "spm\n" + kSplit + "\nrule (a.b)\n" + kSplit + "\n 1.000um 2.000um 3.000um 4.000um\n" +
                           " not a box\n";
  const auto r = reports::read_magic_drc(text);
  CHECK(r.violations.size() == 1);
  REQUIRE(r.diagnostics.size() == 1);
  CHECK(r.diagnostics[0].code == codes::kMalformedReport);
  CHECK(r.diagnostics[0].text.find("line 6") != std::string::npos);
}

TEST_CASE("Short between two nets (verify against OpenROAD)",
          "[cap:digital-flow-results][req:OpenROAD routing DRC report]") {
  const auto r = reports::read_openroad_drc(
      "violation type: Short\n  srcs: net12 net40\n  bbox = (5.1, 7.2) - (5.3, 7.4) on Layer met2\n");
  REQUIRE(r.diagnostics.empty());
  REQUIRE(r.violations.size() == 1);
  const auto& v = r.violations[0];
  CHECK(v.category == "Short");
  CHECK(v.layer == "met2");
  CHECK(v.description == "net12 net40");
  CHECK(v.points == std::vector<UmPoint>{{"5.1", "7.2"}, {"5.3", "7.4"}});
}

TEST_CASE("OpenROAD .drc: a truncated record stops with its line number (DF-RES-07)",
          "[cap:digital-flow-results][req:OpenROAD routing DRC report]") {
  const auto r = reports::read_openroad_drc(
      "violation type: Short\nsrcs: n1 n2\nbbox = (1, 2) - (3, 4) on Layer met1\n\n"
      "violation type: Metal Spacing\nsrcs: n3\nbbox = (0.5, 0.5) - (0.6, 0.6) on Layer met3\n"
      "violation type: Short\nsrcs: n4 n5\nbbox = (1, 2) - on Layer met1\n");
  REQUIRE(r.violations.size() == 2);
  CHECK(r.violations[1].category == "Metal Spacing");
  CHECK(r.violations[1].description == "n3");
  REQUIRE(has_code(r, codes::kMalformedReport));
  CHECK(r.diagnostics[0].text.find("line 10") != std::string::npos);
}

TEST_CASE("Polygon item", "[cap:digital-flow-results][req:KLayout report databases]") {
  const std::string text = R"(<?xml version="1.0" encoding="utf-8"?>
<report-database>
 <description>DRC</description>
 <top-cell>spm</top-cell>
 <categories>
  <category><name>met1.2</name><description>Metal1 spacing &lt; 0.14um</description><categories/></category>
 </categories>
 <cells><cell><name>spm</name></cell></cells>
 <items>
  <item>
   <tags/>
   <category>'met1.2'</category>
   <cell>spm</cell>
   <visited>false</visited>
   <multiplicity>1</multiplicity>
   <values>
    <value>polygon: (10,20;10.14,20;10.14,21;10,21)</value>
   </values>
  </item>
 </items>
</report-database>
)";
  const auto r = reports::read_klayout_report(text);
  REQUIRE(r.diagnostics.empty());
  CHECK(r.cell == "spm");
  CHECK(r.categories == std::vector<std::string>{"met1.2"});
  REQUIRE(r.violations.size() == 1);
  CHECK(r.violations[0].category == "met1.2");
  CHECK(r.violations[0].shape == Shape::polygon);
  CHECK(r.violations[0].points == std::vector<UmPoint>{{"10", "20"}, {"10.14", "20"}, {"10.14", "21"}, {"10", "21"}});
}

TEST_CASE("KLayout database: box, edge-pair, text and nested categories (DF-RES-08)",
          "[cap:digital-flow-results][req:KLayout report databases]") {
  const std::string text = R"(<report-database><top-cell>spm</top-cell>
<categories><category><name>m1</name><categories><category><name>width</name></category></categories></category></categories>
<items>
<item><category>'m1'.'width'</category><cell>spm</cell><values><value>box: (1,2;3,4)</value><value>text: 'too narrow'</value></values></item>
<item><category>'m1'</category><cell>inv</cell><values><value>edge-pair: (0,0;1,0)|(0,0.1;1,0.1)</value></values></item>
<item><category>'xor'</category><cell>spm</cell><values><value>float: 2.5</value></values></item>
</items></report-database>)";
  const auto r = reports::read_klayout_report(text);
  REQUIRE(r.diagnostics.empty());
  CHECK(r.categories == std::vector<std::string>{"m1.width", "m1"});
  REQUIRE(r.violations.size() == 3);
  CHECK(r.violations[0].category == "m1.width");
  CHECK(r.violations[0].shape == Shape::box);
  CHECK(r.violations[0].description == "too narrow");
  CHECK(r.violations[1].shape == Shape::edge_pair);
  CHECK(r.violations[1].points.size() == 4);
  CHECK(r.violations[1].cell == "inv");
  CHECK(r.violations[2].shape == Shape::none);  // listed without a location
  CHECK(r.violations[2].description == "float: 2.5");
}

TEST_CASE("KLayout database with a DOCTYPE is refused, not expanded",
          "[cap:digital-flow-results][req:Untrusted results and platform availability]") {
  const auto r = reports::read_klayout_report(
      "<!DOCTYPE x [<!ENTITY a \"aaaa\">]><report-database><items></items></report-database>");
  CHECK(r.violations.empty());
  CHECK(has_code(r, codes::kMalformedReport));
}

TEST_CASE("KLayout database with CDATA sections", "[cap:digital-flow-results][req:KLayout report databases]") {
  // Regression: every "<!" after comments was refused, CDATA included.
  const std::string text = R"(<report-database><items>
<item><category><![CDATA['m1']]></category><cell>spm</cell><values><value><![CDATA[box: (1,2;3,4)]]></value><value>text: <![CDATA[a < b & c]]></value></values></item>
</items></report-database>)";
  const auto r = reports::read_klayout_report(text);
  REQUIRE(r.diagnostics.empty());
  REQUIRE(r.violations.size() == 1);
  CHECK(r.violations[0].category == "m1");
  CHECK(r.violations[0].shape == Shape::box);
  CHECK(r.violations[0].description == "a < b & c");
  CHECK(has_code(reports::read_klayout_report("<report-database><![CDATA[open</report-database>"),
                 codes::kMalformedReport));
}

TEST_CASE("Antenna violations sorted", "[cap:digital-flow-results][req:Antenna report]") {
  const std::string text =
      "Net: n2\n  Pin: _5_/A\n  Layer: met1\n    Partial area ratio: 500.00\n    Required ratio: 400.00 VIOLATED\n"
      "Net: n1\n  Pin: _7_/B\n  Layer: met2\n    Partial area ratio:   300.00\n    Required ratio:  100.00 VIOLATED\n";
  const auto r = reports::read_antenna(text);
  REQUIRE(r.violations.size() == 2);
  CHECK(r.violations[0].net == "n1");
  CHECK(reports::two_decimals(r.violations[0].ratio) == "3.00");
  CHECK(r.violations[1].net == "n2");
  CHECK(reports::two_decimals(r.violations[1].ratio) == "1.25");
  CHECK(r.violations[0].pin == "_7_/B");
  CHECK(r.violations[0].layer == "met2");
}

TEST_CASE("antenna.rpt with three violations, and the captured clean report (DF-RES-09)",
          "[cap:digital-flow-results][req:Antenna report]") {
  const std::string text =
      "Net: a\nPin: u1/A\nLayer: met1\nPartial area ratio: 120\nRequired ratio: 100 (Gate area) VIOLATED\n"
      "Net: b\nPin: u2/A\nLayer: met3\nPartial area ratio: 900\nRequired ratio: 300 VIOLATED\n"
      "Layer: met4\nPartial area ratio: 250\nRequired ratio: 100 VIOLATED\n";
  const auto r = reports::read_antenna(text);
  REQUIRE(r.violations.size() == 3);
  CHECK(r.violations[0].net == "b");
  CHECK(r.violations[0].layer == "met3");
  CHECK(r.violations[1].layer == "met4");  // tracked fields: net b, pin u2/A kept
  CHECK(r.violations[1].pin == "u2/A");
  CHECK(r.violations[2].net == "a");
  CHECK(reports::read_antenna(fixture_report("40-openroad-checkantennas/reports/antenna.rpt")).violations.empty());
}

TEST_CASE("LVS mismatch in a run", "[cap:digital-flow-results][req:LVS report]") {
  const std::string text = R"json([
  {
   "pins": [["A", "Y"], ["A", "Y"]]
  },
  {
   "name": ["spm", "spm"],
   "devices": [[["sky130_fd_sc_hd__inv_1", 2]], [["sky130_fd_sc_hd__inv_1", 2]]],
   "nets": [12, 12],
   "badnets": [[[["_123_", [["sky130_fd_sc_hd__inv_1", "A", 1]]]], [["(no matching net)", [["", "", 0]]]]]],
   "badelements": [],
   "pins": [["a", "y"], ["a", "y"]]
  }
])json";
  const auto r = reports::read_lvs_report(text);
  REQUIRE(r.diagnostics.empty());
  REQUIRE(r.lvs_pairs.size() == 1);
  CHECK(r.lvs_pairs[0].cell1 == "spm");
  CHECK(r.lvs_pairs[0].nets1 == 12);
  CHECK(r.lvs_pairs[0].unmatched_nets == std::vector<std::string>{"_123_"});
  REQUIRE(r.violations.size() == 1);
  CHECK(r.violations[0].category == "unmatched net");
  CHECK(r.violations[0].net == "_123_");
}

TEST_CASE("lvs.netgen.json of the captured spm run matches (DF-RES-10)", "[cap:digital-flow-results][req:LVS report]") {
  const auto r = reports::read_lvs_report(fixture_report("70-netgen-lvs/reports/lvs.netgen.json"));
  REQUIRE(r.diagnostics.empty());
  REQUIRE(r.lvs_pairs.size() == 1);
  CHECK(r.lvs_pairs[0].cell1 == "spm");
  CHECK(r.violations.empty());
}

TEST_CASE("Truncated DRC report", "[cap:digital-flow-results][req:Results input limits]") {
  // The limit scaled down (the spec's 20,000,000 boxes; the reader stops at the limit the same way).
  reports::ResultLimits limits;
  limits.magic_drc_boxes = 3;
  std::string text = "spm\n" + kSplit + "\nrule (a.b)\n" + kSplit + "\n";
  for (int i = 0; i < 5; ++i) {
    text += " " + std::to_string(i) + ".000um 0.000um 1.000um 1.000um\n";
  }
  text += kSplit + "\n";
  const auto r = reports::read_magic_drc(text, limits);
  CHECK(r.violations.size() == 3);
  CHECK(r.truncated);
  REQUIRE(has_code(r, codes::kResultLimit));
  CHECK(r.diagnostics[0].text.find("boxes (3)") != std::string::npos);
  CHECK(reports::ResultLimits{}.magic_drc_boxes == 20'000'000);
}

TEST_CASE("Report limits of OpenROAD, antenna and KLayout readers",
          "[cap:digital-flow-results][req:Results input limits]") {
  reports::ResultLimits limits;
  limits.openroad_drc_records = 1;
  limits.antenna_violations = 1;
  limits.lyrdb_items = 1;
  const auto drc = reports::read_openroad_drc(
      "violation type: A\nsrcs: n\nbbox = (0, 0) - (1, 1) on Layer met1\n"
      "violation type: B\nsrcs: n\nbbox = (0, 0) - (1, 1) on Layer met1\n",
      limits);
  CHECK((drc.truncated && drc.violations.size() == 1));
  const auto ant = reports::read_antenna("Net: a\nx VIOLATED\nNet: b\ny VIOLATED\n", limits);
  CHECK((ant.truncated && ant.violations.size() == 1));
  const auto db = reports::read_klayout_report(
      "<report-database><items><item><category>a</category></item><item><category>b</category></item></items>"
      "</report-database>",
      limits);
  CHECK((db.truncated && db.violations.size() == 1));
  const reports::ResultLimits defaults;
  CHECK(defaults.openroad_drc_records == 10'000'000);
  CHECK(defaults.antenna_violations == 1'000'000);
  CHECK(defaults.antenna_bytes == 256ULL << 20U);
  CHECK(defaults.lyrdb_items == 2'000'000);
  CHECK(defaults.lyrdb_bytes == 512ULL << 20U);
}

TEST_CASE("A report above its byte limit is cut at a whole line and marked truncated",
          "[cap:digital-flow-results][req:Results input limits]") {
  hefesto::platform::MemoryFileSystem files;
  REQUIRE(files.create_directories("/r").ok());
  std::string text = "Net: a\nx VIOLATED\nNet: b\ny VIOLATED\n";
  REQUIRE(files.write_atomic("/r/antenna.rpt", text).ok());
  reports::ResultLimits limits;
  limits.antenna_bytes = 20;  // keeps "Net: a\nx VIOLATED\n" (18 bytes)
  const auto r = reports::read_report_file(files, "/r/antenna.rpt", reports::ReportKind::antenna, limits);
  REQUIRE(r.ok());
  CHECK(r.value().violations.size() == 1);
  CHECK(r.value().truncated);
  CHECK(r.value().diagnostics.at(0).code == codes::kResultLimit);
  CHECK(reports::report_kind_of("x/drc.magic.rpt") == reports::ReportKind::magic_drc);
  CHECK(reports::report_kind_of("x/spm.drc") == reports::ReportKind::openroad_drc);
  CHECK(reports::report_kind_of("x/drc.klayout.lyrdb") == reports::ReportKind::klayout);
  CHECK(reports::report_kind_of("x/lvs.netgen.json") == reports::ReportKind::lvs);
  CHECK_FALSE(reports::report_kind_of("x/antenna_summary.rpt"));
}
