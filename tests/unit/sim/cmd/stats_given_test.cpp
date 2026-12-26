// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `sim stats given` (M9 R14, decision row R14-SIM-2): the statistics of
// simulation-measurements-and-statistics and the early stop of simulation-
// monte-carlo on values given in the call, checked against the scenarios of
// the requirements (the values the golden cases SIMADV-MEAS-05..07 and
// SIMADV-MC-11 compute).
//
// Owner: SIMMEAS.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <map>
#include <string>
#include <vector>

#include "sim_fixture.hpp"

namespace {

using hefesto::test::simcmd::Console;
using Catch::Matchers::WithinRel;

/// The key-value pairs of a `sim stats given` result.
std::map<std::string, std::string> pairs(Console& c, std::vector<std::string> args) {
  args.insert(args.begin(), {"stats", "given"});
  auto r = c.sim(args);
  INFO((r.diagnostics.empty() ? std::string{} : r.diagnostics.front().text));
  REQUIRE(r.ok());
  const auto& list = std::get<hefesto::cmd::Value::List>(r.value.data());
  REQUIRE(list.size() % 2 == 0);
  std::map<std::string, std::string> out;
  for (std::size_t i = 0; i < list.size(); i += 2) {
    out[list[i].to_string()] = list[i + 1].to_string();
  }
  return out;
}

double num(const std::string& text) {
  return std::stod(text);
}

}  // namespace

TEST_CASE("R14-SIM-2: given values give the descriptive statistics and capability",
          "[cap:simulation-measurements-and-statistics][req:Process capability]") {
  Console c;
  auto range = pairs(c, {"values", "1 2 3 4 5", "range", "0", "6"});
  CHECK(range["n"] == "5");
  CHECK(range["excluded"] == "0");
  CHECK(num(range["mean"]) == 3.0);
  CHECK_THAT(num(range["std"]), WithinRel(1.5811388300841898, 1e-15));
  CHECK(range["p25"] == "2.0");
  CHECK(range["median"] == "3.0");
  CHECK(range["p75"] == "4.0");
  CHECK_THAT(num(range["cp"]), WithinRel(0.6324555320336759, 1e-15));
  CHECK_THAT(num(range["cpk"]), WithinRel(0.6324555320336759, 1e-15));
  CHECK(range["yield"] == "1.0");
  CHECK(range["bins"] == "4");

  auto upper = pairs(c, {"values", "1,2,3,4,5", "max", "4.5"});
  CHECK(upper["cp"].empty());
  CHECK_THAT(num(upper["cpk"]), WithinRel(0.31622776601683794, 1e-15));
  CHECK(num(upper["yield"]) == 0.8);

  // A value `-` has no value: excluded from the statistics, a failure in yield.
  auto missing = pairs(c, {"values", "1 - 3"});
  CHECK(missing["n"] == "2");
  CHECK(missing["excluded"] == "1");
  CHECK(missing["lsl"].empty());
  CHECK(missing["yield"].empty());
  CHECK(pairs(c, {"values", "- 2", "min", "0"})["yield"] == "0.5");
}

TEST_CASE("R14-SIM-2: Bins for 1000 given values", "[cap:simulation-measurements-and-statistics][req:Histograms]") {
  Console c;
  std::string values;
  for (int i = 0; i < 1000; ++i) {
    values += (i == 0 ? "" : " ") + std::to_string(0.40 + 0.22 * i / 999.0);
  }
  CHECK(pairs(c, {"values", values})["bins"] == "11");
}

TEST_CASE("R14-SIM-2: a given value against a specification", "[cap:simulation-measurements-and-statistics][req:Specifications]") {
  Console c;
  auto two_sided = pairs(c, {"spec", "1.25", "range", "1.1", "1.3"});
  CHECK(two_sided["result"] == "pass");
  CHECK_THAT(num(two_sided["margin"]), WithinRel(0.5, 1e-12));
  auto missing = pairs(c, {"spec", "-", "max", "100p"});
  CHECK(missing["result"] == "no value");
  CHECK(missing["margin"].empty());
  CHECK(pairs(c, {"spec", "0.2", "min", "0"})["margin"].empty());  // undefined
  CHECK(num(pairs(c, {"spec", "0.2", "min", "0", "-scale", "0.5"})["margin"]) == 0.4);
  CHECK(pairs(c, {"spec", "2", "max", "1"})["result"] == "fail");
}

TEST_CASE("R14-SIM-2: yield of given counts", "[cap:simulation-measurements-and-statistics][req:Yield]") {
  Console c;
  auto y = pairs(c, {"yield", "95", "100"});
  CHECK(y["yield"] == "0.95");
  CHECK(y["lo"] == "0.8882495307680808");
  CHECK(y["hi"] == "0.9784563208456319");
  CHECK_THAT(num(y["half"]), WithinRel((0.9784563208456319 - 0.8882495307680808) / 2, 1e-12));
  auto none = pairs(c, {"yield", "0", "0"});
  CHECK(none["yield"].empty());
  CHECK(none["half"].empty());
  CHECK(c.code({"stats", "given", "yield", "101", "100"}) == "SIM-MEAS-006");
  CHECK(c.code({"stats", "given", "yield", "1.5", "100"}) == "SIM-MEAS-006");
}

TEST_CASE("R14-SIM-2: correlation of given columns", "[cap:simulation-measurements-and-statistics][req:Correlation]") {
  Console c;
  CHECK_THAT(num(c.ok({"stats", "given", "corr", "1 2 3 4", "2 4 5 9"})), WithinRel(0.9647638212377322, 1e-15));
  CHECK(c.ok({"stats", "given", "corr", "1 2 3 4", "2 4 5 9", "-spearman"}) == "1.0");
  CHECK(c.ok({"stats", "given", "corr", "1 2", "2 4"}).empty());  // fewer than 3 pairs
  CHECK(c.code({"stats", "given", "corr", "1 2 3", "2 4"}) == "SIM-MEAS-006");
}

TEST_CASE("R14-SIM-2: Early stop at a checkpoint of given failures",
          "[cap:simulation-monte-carlo][req:Failed samples and early stopping]") {
  Console c;
  CHECK(pairs(c, {"stop", "1000", "0.01", "3 40 120 200 260"})["stopped"] == "500");
  CHECK(pairs(c, {"stop", "400", "0.01", "3 40 120 200 260"})["stopped"].empty());
  CHECK(c.code({"stats", "given", "stop", "10", "0.01", "10"}) == "SIM-MEAS-006");  // index past the samples
  CHECK(c.code({"stats", "given", "stop", "10", "0", "1"}) == "SIM-MEAS-006");
}

TEST_CASE("R14-SIM-2: sim stats given usage", "[cap:simulation-measurements-and-statistics][req:Measurement and statistics command options]") {
  Console c;
  CHECK(c.code({"stats", "given"}) == c.code({"stats"}));
  CHECK(c.code({"stats", "given", "frob", "1"}) == c.code({"stats"}));
  CHECK(c.code({"stats", "given", "values", "1 x"}) == "SIM-CMD-004");
  CHECK(c.code({"stats", "given", "spec", "1", "max", "2", "extra"}) == "SIM-MEAS-006");
}
