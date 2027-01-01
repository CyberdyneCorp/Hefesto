// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The stored branch currents and series of IR and EM runs, and the views
// that use them (Q-RELIABILITY-41; capabilities reliability-ir-drop,
// reliability-em-check, reliability-visualization).
//
// Owner: IR (store), VIS.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <string>

#include <nlohmann/json.hpp>

#include "hefesto/reliability/store/store.hpp"
#include "hefesto/reliability/vis/cross_probe.hpp"
#include "hefesto/reliability/vis/run_files.hpp"
#include "hefesto/reliability/vis/time_cursor.hpp"
#include "hefesto/reliability/vis/vis.hpp"
#include "session_fixture.hpp"

namespace rel = hefesto::reliability;
namespace diag = hefesto::diag;
namespace overlay = hefesto::view3d::overlay;
using Catch::Approx;
using hefesto::test::relrun::nfet_job;
using hefesto::test::relrun::Session;
using json = nlohmann::json;

#define STORAGE "[cap:reliability-ir-drop][req:Reliability run storage]"
#define DATASETS "[cap:reliability-visualization][req:Overlay datasets]"
#define SCRUB "[cap:reliability-visualization][req:Time scrubbing]"
#define PROBE "[cap:reliability-visualization][req:Cross-probing]"

namespace {

rel::RunData load(Session& s, const std::string& id) {
  auto stored = rel::read_run(s.files(), "reliability/" + id);
  REQUIRE(stored.ok());
  diag::CollectingSink sink;
  auto data = rel::load_run_data(s.files(), std::move(stored).value(), sink);
  if (!data.ok()) {
    FAIL(data.error().code + " " + data.error().text);
  }
  return std::move(data).value();
}

std::string run_id(Session& s, const std::string& line) {
  const auto r = s.run(line);
  REQUIRE(r.ok());
  return r.value.to_string();
}

/// A session with the job j7: 1 mA, 2 mA at 1 ns, 1 mA.
void prepare(Session& s) {
  s.device_map();
  s.job("j7", nfet_job(1.0));
}
constexpr const char* kDynamic = "irdrop -net VDD=1.2 -net VSS:ground -job j7 -mode dynamic -step 1e-9";

double largest(const rel::VisDataset& d) {
  double out = 0.0;
  for (const rel::Region& r : d.regions) {
    out = std::max(out, r.value);
  }
  return out;
}

const rel::VisDataset& current_of(const std::vector<rel::VisDataset>& sets) {
  const auto it = std::find_if(sets.begin(), sets.end(),
                               [](const auto& d) { return d.quantity == overlay::FieldQuantity::ir_current; });
  REQUIRE(it != sets.end());
  return *it;
}

/// A three-node, two-resistor network for the writer tests.
rel::AnalysisNetwork ladder() {
  rel::AnalysisNetwork n;
  n.net = "VDD";
  n.nodes.resize(3);
  for (std::size_t k = 0; k < 3; ++k) {
    n.nodes[k].name = "VDD.n" + std::to_string(k);
  }
  for (std::size_t k = 0; k < 2; ++k) {
    rel::AnalysisResistor r;
    r.a = k;
    r.b = k + 1;
    r.ohms = 1.0;
    n.resistors.push_back(r);
  }
  return n;
}

}  // namespace

TEST_CASE("A static run stores its branch currents and no series", STORAGE) {
  Session s;
  prepare(s);
  const std::string id = run_id(s, "irdrop -net VDD=1.2 -net VSS:ground -job j7");
  const std::string csv = s.read("reliability/" + id + "/irdrop-branches.csv");
  CHECK(csv.starts_with("net,item,current_A\nVDD,R0,"));
  CHECK_FALSE(s.files().exists("reliability/" + id + "/irdrop-series.csv"));
  const json doc = json::parse(s.read("reliability/" + id + "/run.json"));
  CHECK(doc["branchCurrents"] == true);
  CHECK(doc["series"]["stored"] == false);
  CHECK(doc["series"]["reason"] == "the run is static");
  const rel::RunData data = load(s, id);
  REQUIRE(data.branches);
  CHECK_FALSE(data.series);
}

TEST_CASE("A dynamic run stores the series of its nodes and items", STORAGE) {
  Session s;
  prepare(s);
  const std::string id = run_id(s, kDynamic);
  const rel::RunData data = load(s, id);
  REQUIRE(data.branches);
  REQUIRE(data.series);
  const json doc = json::parse(s.read("reliability/" + id + "/run.json"));
  CHECK(doc["series"] == json{{"stored", true}, {"maxSamples", 2000}});
  // The stored maximum of each node is the maximum of its series, and the
  // branch current the sample of the largest magnitude.
  REQUIRE_FALSE(data.nodes.empty());
  for (const rel::NodeRow& n : data.nodes) {
    INFO(n.node);
    const auto it = std::find_if(data.series->begin(), data.series->end(),
                                 [&](const auto& x) { return x.node && x.net == n.net && x.name == n.node; });
    REQUIRE(it != data.series->end());
    CHECK(*std::max_element(it->values.i.begin(), it->values.i.end()) == Approx(n.drop_v));
  }
  for (const rel::BranchRow& b : *data.branches) {
    INFO(b.item);
    const auto it = std::find_if(data.series->begin(), data.series->end(),
                                 [&](const auto& x) { return !x.node && x.net == b.net && x.name == b.item; });
    REQUIRE(it != data.series->end());
    double most = 0.0;
    for (const double i : it->values.i) {
      most = std::max(most, std::abs(i));
    }
    CHECK(most == Approx(std::abs(b.current_a)));
  }
}

TEST_CASE("Branch currents keep their sign and leave out floating resistors", STORAGE) {
  const rel::AnalysisNetwork n = ladder();
  rel::IrResult result;
  result.supplies.resize(1);
  result.supplies[0].net = "VDD";
  result.supplies[0].branch = {{1e-3, -4e-3, 2e-3}, {std::nan(""), std::nan(""), std::nan("")}};
  const std::string csv = rel::render_branches_csv(result, {&n});
  CHECK(csv == "net,item,current_A\nVDD,R0,-4.000000e-03\n");
}

TEST_CASE("A series file keeps within the row limit", STORAGE) {
  const rel::AnalysisNetwork n = ladder();
  rel::IrResult result;
  result.supplies.resize(1);
  rel::SupplyResult& r = result.supplies[0];
  r.net = "VDD";
  for (int k = 0; k < 100; ++k) {
    r.times.push_back(k * 1e-9);
  }
  const std::vector<double> wave = [] {
    std::vector<double> v(100, 0.0);
    v[41] = 1.0;  // a peak that decimation must keep
    return v;
  }();
  r.drop_series.assign(3, wave);
  r.branch.assign(2, wave);
  rel::Limits limits;
  limits.run_file_rows = 50;  // five series: ten samples each
  const rel::SeriesFile file = rel::render_ir_series(result, {&n}, limits);
  CHECK(file.samples == 10);
  const auto parsed = rel::parse_series_csv(file.text, limits);
  REQUIRE(parsed.ok());
  CHECK_FALSE(parsed.value().truncated);
  REQUIRE(parsed.value().rows.size() == 5);
  for (const rel::StoredSeries& s : parsed.value().rows) {
    CHECK(s.values.i.size() <= 10);
    CHECK(s.values.at(41e-9) == Approx(1.0));
  }
  limits.run_file_rows = 9;  // not two samples each
  const rel::SeriesFile none = rel::render_ir_series(result, {&n}, limits);
  CHECK(none.text.empty());
  CHECK(none.omitted == "5 series do not fit in the limit of 9 rows");
}

TEST_CASE("A malformed series file is refused", STORAGE) {
  const std::string head = "net,kind,name,time_s,value\n";
  CHECK(rel::parse_series_csv(head + "VDD,pin,R0,0,1\n").error().code == "REL-VIS-003");
  CHECK(rel::parse_series_csv(head + "VDD,item,R0,1,1\nVDD,item,R0,0,1\n").error().code == "REL-VIS-003");
  CHECK(rel::parse_series_csv(head + "VDD,item,R0,0,1\nVDD,item,R1,0,1\nVDD,item,R0,1,1\n").error().code ==
        "REL-VIS-003");
  CHECK(rel::parse_series_csv(head + "VDD,item,R0,1,1\nVDD,item,R0,1,2\n").ok());  // rounded to one time
}

TEST_CASE("A declared file that is missing is an error, an undeclared one is not stored", STORAGE) {
  Session s;
  prepare(s);
  const std::string id = run_id(s, kDynamic);
  const std::string folder = "reliability/" + id;
  json doc = json::parse(s.read(folder + "/run.json"));
  REQUIRE(s.files().remove(folder + "/irdrop-series.csv").ok());
  diag::CollectingSink sink;
  const auto missing = rel::load_run_data(s.files(), rel::read_run(s.files(), folder).value(), sink);
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.error().code == "REL-VIS-003");
  doc.erase("series");  // as a run made before the files existed
  doc.erase("branchCurrents");
  s.write(folder + "/run.json", doc.dump());
  const rel::RunData old = load(s, id);
  CHECK_FALSE(old.branches);
  CHECK_FALSE(old.series);
  CHECK(current_of(rel::datasets(old)).unavailable.find("does not store its branch currents") != std::string::npos);
  CHECK_FALSE(rel::TimeCursor(old).values_follow());
}

TEST_CASE("The ir.current dataset shows the stored branch currents", DATASETS) {
  Session s;
  prepare(s);
  const rel::RunData data = load(s, run_id(s, "irdrop -net VDD=1.2 -net VSS:ground -job j7"));
  const auto sets = rel::datasets(data);
  const rel::VisDataset& d = current_of(sets);
  CHECK(d.unavailable.empty());
  CHECK(d.unit == "mA");
  CHECK_FALSE(d.time_s);
  REQUIRE(d.regions.size() == data.branches->size());
  double most = 0.0;
  for (const rel::BranchRow& b : *data.branches) {
    most = std::max(most, std::abs(b.current_a) * 1e3);
  }
  CHECK(most > 0.0);
  CHECK(largest(d) == Approx(most));
  CHECK(d.regions[0].key.starts_with("VDD/R"));
}

TEST_CASE("The overlays of a dynamic run follow the time cursor", SCRUB) {
  Session s;
  prepare(s);
  const rel::RunData data = load(s, run_id(s, kDynamic));
  rel::TimeCursor cursor(data);
  REQUIRE(cursor.enabled());
  REQUIRE(cursor.values_follow());
  const auto values = [&](double t) {
    cursor.move_to(t);
    rel::DatasetOptions options;
    options.time_s = cursor.value_time();
    const auto sets = rel::datasets(data, options);
    CHECK(sets[0].time_s == t);
    return std::pair{largest(sets[0]), largest(current_of(sets))};
  };
  const auto [drop0, current0] = values(0.0);
  const auto [drop1, current1] = values(1e-9);
  const auto [half_drop, half_current] = values(0.5e-9);
  CHECK(drop0 > 0.0);
  CHECK(drop1 == Approx(2.0 * drop0).epsilon(1e-4));  // the job doubles the load at 1 ns
  CHECK(current1 == Approx(2.0 * current0).epsilon(1e-4));
  CHECK(half_drop == Approx(1.5 * drop0).epsilon(1e-4));
  CHECK(half_current == Approx(1.5 * current0).epsilon(1e-4));
  // Without a time: the maximum over the window.
  CHECK(largest(rel::datasets(data)[0]) == Approx(drop1).epsilon(1e-4));
}

TEST_CASE("Show current of a supply item comes from the series of its IR run", PROBE) {
  Session s;
  prepare(s);
  const std::string ir = run_id(s, kDynamic);
  const rel::RunData em = load(s, run_id(s, "emcheck -supplies"));
  REQUIRE_FALSE(em.em.empty());
  const rel::EmRow& row = em.em.front();
  const auto trace = rel::current_trace(s.files(), "", em, row.net, row.item);
  if (!trace.ok()) {
    FAIL(trace.error().text);
  }
  CHECK(trace.value().job == "j7");
  const rel::RunData source = load(s, ir);
  const auto it = std::find_if(source.series->begin(), source.series->end(),
                               [&](const auto& x) { return !x.node && x.net == row.net && x.name == row.item; });
  REQUIRE(it != source.series->end());
  CHECK(trace.value().current.i == it->values.i);
  // An IR run of another layout names other items: not used.
  json doc = json::parse(s.read("reliability/" + ir + "/run.json"));
  doc["staleness"]["cells"][0]["sha256"] = std::string(64, '0');
  s.write("reliability/" + ir + "/run.json", doc.dump());
  const auto other = rel::current_trace(s.files(), "", em, row.net, row.item);
  REQUIRE_FALSE(other.ok());
  CHECK(other.error().code == "REL-VIS-004");
}

TEST_CASE("Show current of a static supply item is its constant current", PROBE) {
  Session s;
  (void)run_id(s, "irdrop -net VDD=1.8 -net VSS -source estimate -current VDD=0.002 -current VSS=0.002");
  const rel::RunData em = load(s, run_id(s, "emcheck -supplies"));
  const rel::EmRow& row = em.em.front();
  const auto trace = rel::current_trace(s.files(), "", em, row.net, row.item);
  REQUIRE(trace.ok());
  CHECK(trace.value().job.empty());
  CHECK(trace.value().current.i.size() == 1);
}

TEST_CASE("Show current of a redistributed item comes from the EM run's series", PROBE) {
  Session s;
  prepare(s);
  const std::string id = run_id(s, "emcheck -net x -job j7");
  CHECK(s.read("reliability/" + id + "/em-series.csv").starts_with("net,kind,name,time_s,value\nx,item,R0,"));
  const rel::RunData em = load(s, id);
  REQUIRE(em.series);
  const rel::EmRow& row = em.em.front();
  const auto trace = rel::current_trace(s.files(), "", em, row.net, row.item);
  REQUIRE(trace.ok());
  CHECK(trace.value().job == "j7");
  CHECK(trace.value().name == "I(x/" + row.item + ")");
}
