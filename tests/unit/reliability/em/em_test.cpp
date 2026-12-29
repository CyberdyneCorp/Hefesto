// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The EM check on hand-built networks (capability reliability-em-check,
// reliability-em-rules "Resistor-terminal and fill types";
// openspec/changes/m10-reliability tasks 8.1-8.6, 3.4): items, metrics,
// limit comparison, redistribution, source choice, grouping and the
// report rows, with the hand oracles REL-EM-01..08 and REL-EMR-10.
//
// Owner: EM.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

#include "fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/reliability/em/em.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/reliability/rules/rules.hpp"

namespace rel = hefesto::reliability;
namespace db = hefesto::db;
namespace diag = hefesto::diag;
using Catch::Approx;
using hefesto::test::rel::env;

#define SCOPE "[cap:reliability-em-check][req:Check scope and items]"
#define SOURCES "[cap:reliability-em-check][req:Branch current sources]"
#define METRICS "[cap:reliability-em-check][req:Current metrics]"
#define COMPARE "[cap:reliability-em-check][req:Limit comparison]"
#define GROUPING "[cap:reliability-em-check][req:Violation grouping and diagnostics]"
#define REPORT "[cap:reliability-em-check][req:EM report file]"
#define LIMITATIONS "[cap:reliability-em-check][req:Modelling limitations]"
#define TERMINAL "[cap:reliability-em-rules][req:Resistor-terminal and fill types]"

namespace {

rel::RuleSet bundled(std::string_view pdk) {
  const auto text = rel::bundled_rule_file(pdk);
  REQUIRE(text.has_value());
  auto parsed = rel::parse_rule_file(*text, pdk);
  REQUIRE(parsed.ok());
  diag::NullSink sink;
  auto resolved = rel::resolve_rules(std::move(parsed).value(), *env().technology, sink);
  REQUIRE(resolved.ok());
  return std::move(resolved).value();
}

rel::EmItem wire(std::string_view type, double width) {
  rel::EmItem item;
  item.net = "VDD";
  item.type = env().type(type);
  item.width_um = width;
  return item;
}

rel::EmItem via(std::string_view type, int cuts) {
  rel::EmItem item;
  item.net = "VDD";
  item.type = env().type(type);
  item.cut = true;
  item.cuts = cuts;
  return item;
}

rel::Metrics avg_only(double ma, rel::Direction dir = rel::Direction::uni) {
  rel::Metrics m;
  m.avg = m.absavg = m.rms = m.peak = m.peakdir = ma;
  m.direction = dir;
  return m;
}

const rel::MetricCheck& metric(const rel::ItemCheck& c, rel::Metric m) {
  for (const rel::MetricCheck& x : c.metrics) {
    if (x.metric == m) {
      return x;
    }
  }
  FAIL("no check for the metric");
  return c.metrics.front();
}

rel::AnalysisNetwork two_nodes(double ohms, bool cut, std::string_view type) {
  rel::AnalysisNetwork n;
  n.net = "clk";
  n.nodes = {{"clk.n0", 0.0, 0.0}, {"clk.n1", 1.0, 0.0}};
  rel::AnalysisResistor r;
  r.b = 1;
  r.ohms = ohms;
  r.type = env().type(type);
  r.cut = cut;
  r.cuts_x = cut ? 2 : 0;
  r.cuts_y = cut ? 1 : 0;
  r.width_um = cut ? 0.0 : 0.5;
  r.rect = rel::RectUm{0.0, 0.0, 1.0, 0.5};
  n.resistors.push_back(r);
  return n;
}

}  // namespace

TEST_CASE("Via item with two cuts", SCOPE) {
  const rel::AnalysisNetwork n = two_nodes(5.0, true, "via1");
  const auto items = rel::build_items(n, *env().technology);
  REQUIRE(items.size() == 1);
  CHECK(items[0].cut);
  CHECK(items[0].cuts == 2);
  CHECK(items[0].index == 0);
  CHECK_FALSE(items[0].no_resistance);
}

TEST_CASE("REL-EM-07: a contact of resistance 0 is unchecked with reason no-resistance", SCOPE) {
  const rel::AnalysisNetwork n = two_nodes(0.0, true, "ndiffc");
  const auto items = rel::build_items(n, *env().technology);
  REQUIRE(items.size() == 1);
  CHECK(items[0].no_resistance);
  const rel::ItemCheck c = rel::unchecked_item("no-resistance");
  CHECK(c.status == rel::ItemStatus::unchecked);
  const std::string csv = rel::render_em_csv({rel::ItemResult{items[0], c, rel::CurrentSource::irdrop, false, false}},
                                             *env().technology);
  CHECK(csv.find("clk,R0,cut,ndiffc,0.0000,0.0000,1.0000,0.5000,,2,-,-,,,,unchecked,no-resistance,,irdrop\n") !=
        std::string::npos);
}

TEST_CASE("Fill is not an item", TERMINAL) {
  CHECK(rel::is_fill_type(*env().technology, env().type("m2fill")));
  CHECK_FALSE(rel::is_fill_type(*env().technology, env().type("metal2")));
  CHECK_FALSE(rel::is_fill_type(*env().technology, env().type("rmetal2")));
  CHECK_FALSE(rel::is_fill_type(*env().technology, env().type("via1")));
  // A VDD metal2 strap with fill shapes beside it: the network has no fill
  // resistor, and an item list never holds one.
  auto cell = std::make_unique<db::CellDef>("core", env().technology->plane_count());
  REQUIRE(db::paint(*cell, *env().technology, db::Rect{0, 0, 2000, 400}, env().type("metal2")).ok());
  REQUIRE(db::paint(*cell, *env().technology, db::Rect{0, 400, 2000, 800}, env().type("m2fill")).ok());
  rel::BuildOptions o;
  o.technology = env().technology.get();
  o.style = &env().style;
  o.um_per_unit = 0.01;
  o.black_boxes = {rel::BlackBoxPort{"u1/VDD", db::Rect{1900, 100, 2000, 300}, env().type("metal2")}};
  auto net = rel::build_network(*cell, rel::NetStart{"VDD", db::Point{50, 200}, env().type("metal2")}, o);
  REQUIRE(net.ok());
  rel::AnalysisNetwork n = net.value();
  for (const rel::AnalysisResistor& r : n.resistors) {
    CHECK(r.type != env().type("m2fill"));
  }
  rel::AnalysisResistor fill;
  fill.ohms = 1.0;
  fill.type = env().type("m2fill");
  n.resistors.push_back(fill);
  const auto items = rel::build_items(n, *env().technology);
  CHECK(items.size() == n.resistors.size() - 1);
  for (const rel::EmItem& item : items) {
    CHECK(item.type != env().type("m2fill"));
  }
}

TEST_CASE("Metrics of a bidirectional waveform", METRICS) {
  const rel::Waveform w{{0.0, 1e-9, 2e-9, 3e-9, 4e-9}, {0.0, 2e-3, 2e-3, -2e-3, 0.0}};
  auto m = rel::compute_metrics(w);
  REQUIRE(m.ok());
  CHECK(m.value().avg == Approx(0.5));
  CHECK(m.value().absavg == Approx(1.25));
  CHECK(m.value().rms == Approx(1.41421).margin(5e-6));
  CHECK(m.value().peak == Approx(2.0));
  CHECK(m.value().peakdir == Approx(0.875));
  CHECK(m.value().direction == rel::Direction::bi);
}

TEST_CASE("DC current", METRICS) {
  auto m = rel::compute_metrics(rel::Waveform{{}, {-3e-3}});
  REQUIRE(m.ok());
  for (const rel::Metric x : {rel::Metric::avg, rel::Metric::absavg, rel::Metric::rms, rel::Metric::peak,
                              rel::Metric::peakdir}) {
    CHECK(m.value().value(x) == Approx(3.0));
  }
  CHECK(m.value().direction == rel::Direction::uni);
}

TEST_CASE("metrics: zero window with several samples fails with REL-EM-002; window ends interpolate", METRICS) {
  const rel::Waveform w{{0.0, 1e-9, 2e-9}, {0.0, 2e-3, 0.0}};
  auto zero = rel::compute_metrics(w, 1e-9, 1e-9);
  REQUIRE_FALSE(zero.ok());
  CHECK(zero.error().code == "REL-EM-002");
  auto half = rel::compute_metrics(w, 0.5e-9, 1.5e-9);
  REQUIRE(half.ok());
  CHECK(half.value().avg == Approx(1.5));  // 1, 2, 1 mA at 0.5, 1, 1.5 ns
}

TEST_CASE("IHP metal2 pass and warn", COMPARE) {
  const rel::RuleSet rules = bundled("sg13g2");
  diag::CollectingSink sink;
  const rel::ItemCheck pass = rel::check_item(wire("metal2", 1.0), avg_only(1.5), rules, 105.0, 0.8, sink);
  CHECK(metric(pass, rel::Metric::avg).ratio == Approx(0.75));
  CHECK(metric(pass, rel::Metric::avg).status == rel::ItemStatus::pass);
  CHECK(pass.status == rel::ItemStatus::pass);
  const rel::ItemCheck warn = rel::check_item(wire("metal2", 1.0), avg_only(1.7), rules, 105.0, 0.8, sink);
  CHECK(metric(warn, rel::Metric::avg).ratio == Approx(0.85));
  CHECK(warn.status == rel::ItemStatus::warn);
}

TEST_CASE("Resistor-terminal metal uses the parent's limit: the item is pass (REL-EMR-10)", TERMINAL) {
  const rel::RuleSet rules = bundled("sg13g2");
  diag::CollectingSink sink;
  const rel::ItemCheck c = rel::check_item(wire("rmetal2", 1.0), avg_only(1.5), rules, std::nullopt, 0.8, sink);
  CHECK(metric(c, rel::Metric::avg).rule_id == "JMAXM2");
  CHECK(metric(c, rel::Metric::avg).limit_ma == Approx(2.0));
  CHECK(metric(c, rel::Metric::avg).ratio == Approx(0.75));
  CHECK(c.status == rel::ItemStatus::pass);
}

TEST_CASE("IHP via1 violation", COMPARE) {
  const rel::RuleSet rules = bundled("sg13g2");
  diag::CollectingSink sink;
  const rel::ItemCheck c = rel::check_item(via("via1", 2), avg_only(1.0), rules, std::nullopt, 0.8, sink);
  const rel::MetricCheck& avg = metric(c, rel::Metric::avg);
  CHECK(avg.value_ma == Approx(0.5));
  CHECK(avg.limit_ma == Approx(0.4));
  CHECK(avg.ratio == Approx(1.25));
  CHECK(avg.rule_id == "JMAXVIA1");
  CHECK(c.status == rel::ItemStatus::fail);
}

TEST_CASE("gf180 bidirectional current uses peakdir", COMPARE) {
  const rel::RuleSet rules = bundled("gf180mcuD");
  diag::CollectingSink sink;
  rel::Metrics m;
  m.avg = 0.10;
  m.absavg = 0.10;
  m.rms = 0.10;
  m.peak = 0.70;
  m.peakdir = 0.70;
  m.direction = rel::Direction::bi;
  const rel::ItemCheck c = rel::check_item(wire("metal2", 0.5), m, rules, 110.0, 0.8, sink);
  CHECK(metric(c, rel::Metric::peakdir).limit_ma == Approx(0.75));
  CHECK(metric(c, rel::Metric::peakdir).ratio == Approx(0.9333).margin(5e-5));
  CHECK(metric(c, rel::Metric::peakdir).status == rel::ItemStatus::warn);
  CHECK(metric(c, rel::Metric::avg).limit_ma == Approx(0.5));
  CHECK(metric(c, rel::Metric::avg).ratio == Approx(0.2));
  CHECK(metric(c, rel::Metric::avg).status == rel::ItemStatus::pass);
  CHECK(c.status == rel::ItemStatus::warn);
}

TEST_CASE("limit comparison: zero current passes when a limit applies; no rules leaves the item unchecked", COMPARE) {
  diag::CollectingSink sink;
  const rel::ItemCheck zero = rel::check_item(wire("metal2", 1.0), avg_only(0.0), bundled("sg13g2"), 105.0, 0.8, sink);
  CHECK(zero.status == rel::ItemStatus::pass);
  const rel::ItemCheck none = rel::check_item(wire("metal2", 1.0), avg_only(1.0), rel::RuleSet{}, 105.0, 0.8, sink);
  CHECK(none.status == rel::ItemStatus::unchecked);
  CHECK(none.reason == "no-rules");
}

TEST_CASE("Charging current through a wire", SOURCES) {
  rel::AnalysisNetwork n = two_nodes(10.0, false, "metal1");
  n.nodes[0].name = "A";
  n.nodes[1].name = "B";
  const std::vector<double> caps{0.0, 10e-15};
  const std::vector<rel::RedistributionSample> samples{{{10e-6, 0.0}, 1e9}};  // 1 V/ns; 10 µA into A
  diag::CollectingSink sink;
  auto branches = rel::redistribute(n, caps, 0, {0.0}, samples, rel::SolverOptions{}, sink);
  REQUIRE(branches.ok());
  REQUIRE(branches.value().size() == 1);
  CHECK(branches.value()[0].i.front() == Approx(10e-6));
  for (const auto& d : sink.take()) {
    CHECK(d.code != "REL-EM-004");
  }
}

TEST_CASE("REL-EM-08: redistribution imbalance above 1 % is reported once per net", SOURCES) {
  const rel::AnalysisNetwork n = two_nodes(10.0, false, "metal1");
  const std::vector<rel::RedistributionSample> samples{{{10e-6, 0.0}, 0.0}, {{20e-6, 0.0}, 0.0}};
  diag::CollectingSink sink;
  auto branches = rel::redistribute(n, {}, 0, {0.0, 1e-9}, samples, rel::SolverOptions{}, sink);
  REQUIRE(branches.ok());
  std::size_t warnings = 0;
  for (const auto& d : sink.take()) {
    warnings += d.code == "REL-EM-004" ? 1U : 0U;
  }
  CHECK(warnings == 1);
}

TEST_CASE("Co-simulation preferred for a signal net", SOURCES) {
  CHECK(rel::choose_source(false, std::nullopt, true) == rel::CurrentSource::cosim);
  CHECK(rel::choose_source(false, std::nullopt, false) == rel::CurrentSource::redistribute);
  CHECK(rel::choose_source(true, std::nullopt, true) == rel::CurrentSource::irdrop);
  CHECK(rel::choose_source(false, rel::CurrentSource::redistribute, true) == rel::CurrentSource::redistribute);
  // cosim rows carry no `approximate` qualifier; redistribute rows do.
  const rel::AnalysisNetwork n = two_nodes(10.0, false, "metal1");
  const auto items = rel::build_items(n, *env().technology);
  const auto branches = rel::branch_currents(n, {}, {{1.0}, {0.99}});
  CHECK(branches[0].i.front() == Approx(1e-3));
  rel::ItemResult cosim{items[0], rel::unchecked_item("no-rules"), rel::CurrentSource::cosim, false, false};
  rel::ItemResult redist{items[0], rel::unchecked_item("no-rules"), rel::CurrentSource::redistribute, true, false};
  CHECK(rel::render_em_csv({cosim}, *env().technology).find(",cosim\n") != std::string::npos);
  CHECK(rel::render_em_csv({redist}, *env().technology).find(",redistribute;approximate\n") != std::string::npos);
}

TEST_CASE("Series segments grouped", GROUPING) {
  // Three abutting metal1 items on VDD, all failing (1.1, 1.3, 1.2), and a
  // separate failing item.
  std::vector<rel::ItemResult> results;
  const double ratios[] = {1.1, 1.3, 1.2, 1.05};
  for (std::size_t k = 0; k < 4; ++k) {
    rel::EmItem item = wire("metal1", 1.0);
    item.index = k;
    item.a = k == 3 ? 10 : k;
    item.b = k == 3 ? 11 : k + 1;
    item.rect = rel::RectUm{static_cast<double>(k) * 4.0, k == 3 ? 10.0 : 0.0, static_cast<double>(k + 1) * 4.0,
                            k == 3 ? 11.0 : 1.0};
    rel::ItemCheck c;
    c.status = rel::ItemStatus::fail;
    c.metrics.push_back(rel::MetricCheck{rel::Metric::avg, ratios[k], 1.0, ratios[k], rel::ItemStatus::fail, "JM1", 105});
    results.push_back(rel::ItemResult{item, c, rel::CurrentSource::irdrop, false, false});
  }
  const auto ds = rel::group_diagnostics(results, *env().technology, "core", 0.01);
  REQUIRE(ds.size() == 2);
  CHECK(ds[0].code == "REL-EM-010");
  CHECK(ds[0].severity == diag::Severity::error);
  CHECK(ds[0].text.find("avg ratio 1.3000") != std::string::npos);
  CHECK(ds[0].text.find("(R0, R1, R2)") != std::string::npos);
  CHECK(ds[0].text.find("(0.0000, 0.0000)-(12.0000, 1.0000) um") != std::string::npos);
  CHECK(std::get<diag::LayoutLocation>(ds[0].location).cell == "core");
  CHECK(ds[1].text.find("ratio 1.0500") != std::string::npos);
}

TEST_CASE("warning groups of cuts give REL-EM-021", GROUPING) {
  rel::EmItem item = via("via1", 1);
  item.rect = rel::RectUm{0, 0, 1, 1};
  rel::ItemCheck c;
  c.status = rel::ItemStatus::warn;
  c.metrics.push_back(rel::MetricCheck{rel::Metric::avg, 0.9, 1.0, 0.9, rel::ItemStatus::warn, "JMAXVIA1", 105});
  const auto ds = rel::group_diagnostics({rel::ItemResult{item, c, rel::CurrentSource::irdrop, false, false}}, *env().technology,
                                         "core", 0.01);
  REQUIRE(ds.size() == 1);
  CHECK(ds[0].code == "REL-EM-021");
  CHECK(ds[0].severity == diag::Severity::warning);
}

TEST_CASE("Row format", REPORT) {
  const rel::RuleSet rules = bundled("sg13g2");
  diag::CollectingSink sink;
  rel::EmItem item = via("via1", 2);
  item.index = 17;
  item.rect = rel::RectUm{1.0, 2.0, 1.5, 2.2};
  const rel::ItemCheck c = rel::check_item(item, avg_only(1.0), rules, std::nullopt, 0.8, sink);
  const std::string csv = rel::render_em_csv({rel::ItemResult{item, c, rel::CurrentSource::cosim, false, false}}, *env().technology);
  CHECK(csv.starts_with("net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,width_um,cuts,direction,metric,value_mA,"
                        "limit_mA,ratio,status,rule_id,temperature_C,source\n"));
  CHECK(csv.find("\nVDD,R17,cut,via1,1.0000,2.0000,1.5000,2.2000,,2,uni,avg,5.000000e-01,4.000000e-01,1.2500,fail,"
                 "JMAXVIA1,1.050000e+02,cosim\n") != std::string::npos);
}

TEST_CASE("REL-EM-04: the failing via1 row is the first data row, byte for byte", REPORT) {
  const rel::RuleSet rules = bundled("sg13g2");
  diag::CollectingSink sink;
  rel::EmItem item = via("via1", 2);
  item.index = 17;
  item.rect = rel::RectUm{1.0, 2.0, 1.5, 2.2};
  const rel::ItemCheck c = rel::check_item(item, avg_only(1.0), rules, std::nullopt, 0.8, sink);
  const std::string csv = rel::render_em_csv({rel::ItemResult{item, c, rel::CurrentSource::cosim, false, false}}, *env().technology);
  const std::size_t first = csv.find('\n') + 1;
  CHECK(csv.substr(first, csv.find('\n', first) - first) ==
        "VDD,R17,cut,via1,1.0000,2.0000,1.5000,2.2000,,2,uni,avg,5.000000e-01,4.000000e-01,1.2500,fail,JMAXVIA1,"
        "1.050000e+02,cosim");
}

TEST_CASE("report rows sort by ratio, net, item and metric with unchecked rows last", REPORT) {
  const rel::RuleSet rules = bundled("sg13g2");
  diag::CollectingSink sink;
  std::vector<rel::ItemResult> results;
  for (const auto& [net, index, ma] : {std::tuple{"VSS", 3, 1.0}, std::tuple{"VDD", 5, 1.0}, std::tuple{"VDD", 1, 1.8}}) {
    rel::EmItem item = wire("metal2", 1.0);
    item.net = net;
    item.index = static_cast<std::size_t>(index);
    results.push_back(
        rel::ItemResult{item, rel::check_item(item, avg_only(ma), rules, 105.0, 0.8, sink), rel::CurrentSource::irdrop,
                        false, false});
  }
  rel::EmItem none = wire("metal2", 1.0);
  none.index = 0;
  results.insert(results.begin(), rel::ItemResult{none, rel::unchecked_item("no-resistance"), rel::CurrentSource::irdrop, false, false});
  const std::string csv = rel::render_em_csv(results, *env().technology);
  const auto r1 = csv.find("VDD,R1,");
  const auto r5 = csv.find("VDD,R5,");
  const auto r3 = csv.find("VSS,R3,");
  const auto r0 = csv.find("VDD,R0,");
  CHECK(r1 < r5);
  CHECK(r5 < r3);
  CHECK(r3 < r0);
  CHECK(csv.ends_with(",unchecked,no-resistance,,irdrop\n"));
}

TEST_CASE("Limitations in the report", LIMITATIONS) {
  const auto& l = rel::em_limitations();
  REQUIRE(l.size() == 5);
  CHECK(l[0].find("Blech") != std::string::npos);
  CHECK(l[1].find("current crowding") != std::string::npos);
  CHECK(l[2].find("self-heating") != std::string::npos);
  CHECK(l[3].find("slotting") != std::string::npos);
  CHECK(l[4].find("lifetime extrapolation") != std::string::npos);
}
