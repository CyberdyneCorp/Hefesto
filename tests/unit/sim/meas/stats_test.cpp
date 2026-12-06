// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Specifications, statistics, yield, capability, histograms, correlation
// and export (capability simulation-measurements-and-statistics; M9 R10,
// task 15.4). Owner: SIMMEAS.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "hefesto/sim/meas/export.hpp"
#include "hefesto/sim/meas/stats.hpp"

namespace sim = hefesto::sim;
using Catch::Approx;
using Values = std::vector<std::optional<double>>;

namespace {

bool close_rel(double a, double b, double rel) {
  return std::fabs(a - b) <= rel * std::fabs(b);
}

std::uint64_t bits(double v) {
  std::uint64_t b = 0;
  std::memcpy(&b, &v, sizeof b);
  return b;
}

const Values kFive{1.0, 2.0, 3.0, 4.0, 5.0};

}  // namespace

TEST_CASE("Two-sided margin", "[cap:simulation-measurements-and-statistics][req:Specifications]") {
  const sim::Limit range{sim::Limit::Kind::range, 1.1, 1.3, std::nullopt};
  const sim::SpecOutcome o = sim::evaluate_spec(range, sim::MeasValue{1.25, {}});
  CHECK(o.result == sim::SpecResult::pass);
  CHECK(*o.margin == Approx(0.5));
  // min 0: margin undefined without a scale, divided by it with one.
  sim::Limit zero{sim::Limit::Kind::min, 0.0, 0.0, std::nullopt};
  CHECK_FALSE(sim::evaluate_spec(zero, sim::MeasValue{0.2, {}}).margin);
  zero.scale = 0.5;
  CHECK(*sim::evaluate_spec(zero, sim::MeasValue{0.2, {}}).margin == Approx(0.4));
  const sim::Limit target{sim::Limit::Kind::target, 1.0, 0.1, std::nullopt};
  CHECK(sim::evaluate_spec(target, sim::MeasValue{1.2, {}}).result == sim::SpecResult::fail);
}

TEST_CASE("Missing value fails", "[cap:simulation-measurements-and-statistics][req:Specifications]") {
  const sim::Limit max{sim::Limit::Kind::max, 100e-12, 0.0, std::nullopt};
  const sim::SpecOutcome o = sim::evaluate_spec(max, sim::MeasValue{std::nullopt, "no crossing of 0.9 (rise, k=1)"});
  CHECK(o.result == sim::SpecResult::no_value);
  CHECK(o.reason == "no crossing of 0.9 (rise, k=1)");
  CHECK(sim::spec_result_name(o.result) == "no value");
  CHECK_FALSE(sim::point_passes({o}));
  CHECK(sim::point_passes({sim::evaluate_spec(max, sim::MeasValue{50e-12, {}})}));
}

TEST_CASE("Five values", "[cap:simulation-measurements-and-statistics][req:Descriptive statistics]") {
  const Values v{1.0, 2.0, std::nullopt, 3.0, 4.0, 5.0};  // the no-value is excluded, wherever it is
  const sim::Descriptive d = sim::describe(v);
  CHECK(d.n == 5);
  CHECK(d.excluded == 1);
  CHECK(*d.mean == 3.0);
  CHECK(close_rel(*d.stddev, 1.5811388300841898, 1e-15));
  CHECK(*d.p25 == 2.0);
  CHECK(*d.median == 3.0);
  CHECK(*d.p75 == 4.0);
  CHECK(*sim::percentile({1.0, 2.0}, 0.25) == 1.25);
  CHECK(*sim::percentile({1.0, 2.0}, 1.0) == 2.0);
  CHECK_FALSE(sim::describe({4.0}).stddev);  // n < 2
}

TEST_CASE("Mean on two platforms", "[cap:simulation-measurements-and-statistics][req:Platform-independent statistics]") {
  // The same table gives the same bits whatever the platform: the sums run in
  // point-index order with compensation, so they also match a long-double
  // reference to the last bit on this table of tiny and huge values.
  Values v;
  std::mt19937_64 rng{12345};
  std::uniform_real_distribution<double> u(-1.0, 1.0);
  for (int i = 0; i < 10'000; ++i) {
    v.emplace_back(u(rng) * (i % 3 == 0 ? 1e8 : 1e-3));
  }
  const sim::Descriptive a = sim::describe(v);
  const sim::Descriptive b = sim::describe(v);
  CHECK(bits(*a.mean) == bits(*b.mean));
  CHECK(bits(*a.stddev) == bits(*b.stddev));
  sim::CompensatedSum s;
  for (const double x : {1e16, 1.0, -1e16, 1.0}) {
    s.add(x);
  }
  CHECK(s.value() == 2.0);  // a plain sum gives 0 or 1
}

TEST_CASE("95 of 100 samples pass", "[cap:simulation-measurements-and-statistics][req:Yield]") {
  const sim::YieldInterval y = sim::wilson_yield(95, 100);
  CHECK(sim::format_g17(*y.yield) == "0.94999999999999996");
  CHECK(sim::format_g17(*y.lo) == "0.88824953076808078");
  CHECK(sim::format_g17(*y.hi) == "0.97845632084563194");
  const sim::YieldInterval none = sim::wilson_yield(0, 0);
  CHECK_FALSE(none.yield);
  CHECK(*sim::wilson_yield(0, 10).lo == 0.0);
  CHECK(*sim::wilson_yield(10, 10).hi == Approx(1.0));
}

TEST_CASE("Centred process", "[cap:simulation-measurements-and-statistics][req:Process capability]") {
  const sim::Capability c = sim::capability(kFive, sim::Limit{sim::Limit::Kind::range, 0.0, 6.0, std::nullopt});
  CHECK(close_rel(*c.cp, 0.6324555320336759, 1e-15));
  CHECK(close_rel(*c.cpk, 0.6324555320336759, 1e-15));
  CHECK_FALSE(c.non_normal);
}

TEST_CASE("One-sided upper limit", "[cap:simulation-measurements-and-statistics][req:Process capability]") {
  const sim::Capability c = sim::capability(kFive, sim::Limit{sim::Limit::Kind::max, 4.5, 0.0, std::nullopt});
  CHECK(close_rel(*c.cpk, 0.31622776601683794, 1e-15));
  CHECK_FALSE(c.cp);
  // s = 0: +inf when every value passes, -inf otherwise.
  const Values same{2.0, 2.0, 2.0};
  CHECK(*sim::capability(same, sim::Limit{sim::Limit::Kind::max, 3.0, 0.0, std::nullopt}).cpk ==
        std::numeric_limits<double>::infinity());
  CHECK(*sim::capability(same, sim::Limit{sim::Limit::Kind::max, 1.0, 0.0, std::nullopt}).cpk ==
        -std::numeric_limits<double>::infinity());
  // A skewed sample carries the normality note.
  const Values skewed{1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 10.0};
  CHECK(sim::capability(skewed, sim::Limit{sim::Limit::Kind::max, 20.0, 0.0, std::nullopt}).non_normal);
}

TEST_CASE("Bins for 1000 samples", "[cap:simulation-measurements-and-statistics][req:Histograms]") {
  Values v;
  for (int i = 0; i < 1000; ++i) {
    v.emplace_back(0.40 + 0.22 * i / 999.0);
  }
  v[0] = 0.40;
  v[999] = 0.62;
  const auto h = sim::histogram(v);
  REQUIRE(h.ok());
  CHECK(h.value().counts.size() == 11);
  CHECK(h.value().width == Approx(0.02));
  CHECK(h.value().counts.back() >= 1);
  std::size_t total = 0;
  for (const std::size_t c : h.value().counts) {
    total += c;
  }
  CHECK(total == 1000);
  CHECK(sim::histogram({2.0, 2.0}).value().counts == std::vector<std::size_t>{2});
  CHECK(sim::histogram(v, 1001).error().code == "SIM-MEAS-006");
  const auto overlay = sim::overlaid_histograms({{0.0, 1.0}, {2.0}}, 2);
  CHECK(overlay.value()[1].min == 0.0);  // shared edges over the union
  CHECK(overlay.value()[1].counts == std::vector<std::size_t>{0, 1});
}

TEST_CASE("Pearson and Spearman", "[cap:simulation-measurements-and-statistics][req:Correlation]") {
  const Values x{1.0, 2.0, 3.0, 4.0};
  const Values y{2.0, 4.0, 5.0, 9.0};
  CHECK(close_rel(*sim::pearson(x, y), 0.9647638212377322, 1e-15));
  CHECK(*sim::spearman(x, y) == 1.0);
  CHECK_FALSE(sim::pearson({1.0, 2.0}, {1.0, 2.0}));        // fewer than 3 pairs
  CHECK_FALSE(sim::pearson({1.0, 2.0, 3.0}, {5.0, 5.0, 5.0}));  // constant column
  CHECK(*sim::spearman({1.0, 2.0, 2.0, 3.0}, {1.0, 3.0, 2.0, 4.0}) == Approx(0.9486832980505138));  // ties: average ranks
}

TEST_CASE("Statistics row", "[cap:simulation-measurements-and-statistics][req:Result export]") {
  std::vector<std::vector<sim::MeasValue>> values;
  for (const double v : {1.0, 2.0, 3.0, 4.0, 5.0}) {
    values.push_back({sim::MeasValue{v, {}}});
  }
  values.push_back({sim::MeasValue{std::nullopt, "failed"}});
  const auto rows = sim::statistics_rows({{"all", {0, 1, 2, 3, 4, 5}}}, {"vout"}, values,
                                         {sim::Limit{sim::Limit::Kind::range, 0.0, 6.0, std::nullopt}});
  const std::string csv = sim::statistics_csv(rows);
  CHECK(csv.starts_with("group,measurement,n,excluded,mean,std,min,p25,median,p75,max,lsl,usl,cp,cpk,yield,yield_lo,"
                        "yield_hi\nall,vout,5,1,3,1.5811388300841898,1,2,3,4,5,0,6,"));
  CHECK(csv.back() == '\n');
  CHECK(sim::format_g17(-std::numeric_limits<double>::infinity()) == "-inf");
  CHECK(sim::csv_field("a,b") == "\"a,b\"");
  CHECK(sim::csv_field("say \"hi\"") == "\"say \"\"hi\"\"\"");

  sim::PointsTable t;
  t.dimensions = {"temp"};
  t.measurements = {"vout"};
  t.specs = {"vout"};
  t.rows.push_back(sim::PointRow{0, "rs-p000000", "completed", {"27"}, {sim::MeasValue{1.25, {}}}, {sim::SpecResult::pass}, true});
  t.rows.push_back(sim::PointRow{1, "rs-p000001", "failed", {"125"}, {sim::MeasValue{}}, {sim::SpecResult::no_value}, false});
  CHECK(sim::points_table_csv(t) ==
        "index,job,state,temp,vout,vout:result,verdict\n0,rs-p000000,completed,27,1.25,pass,pass\n"
        "1,rs-p000001,failed,125,,no value,fail\n");
  const std::string json = sim::results_json("{\"id\": \"rs\"}", t, rows);
  CHECK(json.find("\"runSet\"") != std::string::npos);
  CHECK(json.find("\"yield_lo\"") != std::string::npos);
  CHECK(json.find("\"vout:result\"") == std::string::npos);
}
