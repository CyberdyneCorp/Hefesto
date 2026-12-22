// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Measurement definitions, expressions, `.meas` import and the debug-build
// cross-check (capability simulation-measurements-and-statistics; M9 R10,
// task 15.4). Owner: SIMMEAS.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <complex>
#include <string>
#include <vector>

#include "hefesto/sim/meas/expr.hpp"
#include "hefesto/sim/meas/import.hpp"
#include "hefesto/sim/meas/meas.hpp"

namespace sim = hefesto::sim;
using Catch::Approx;

namespace {

sim::Vector real_vector(std::string name, std::string type, std::vector<double> values) {
  sim::Vector v;
  v.name = std::move(name);
  v.type = std::move(type);
  v.real = std::move(values);
  return v;
}

sim::Plots tran(std::vector<double> x, std::vector<double> y, std::string name = "v(out)") {
  return {sim::Plot{"tran1", {real_vector("time", "time", std::move(x)), real_vector(std::move(name), "voltage", std::move(y))}}};
}

sim::Measurement parse(const std::vector<std::string>& words) {
  auto m = sim::parse_measurement(words);
  REQUIRE(m.ok());
  return m.value();
}

double value_of(const sim::Plots& plots, const std::vector<std::string>& words) {
  const sim::MeasValue v = sim::measure(plots, parse(words));
  INFO(v.reason);
  REQUIRE(v.value);
  return *v.value;
}

// H(f) = 1000 / (1 + j f/1k) at 100 points per decade, 1 Hz .. 100 MHz.
sim::Plots single_pole() {
  sim::Vector f = real_vector("frequency", "frequency", {});
  f.complex = true;
  sim::Vector h;
  h.name = "v(out)";
  h.type = "voltage";
  h.complex = true;
  for (int i = 0; i <= 800; ++i) {
    const double freq = std::pow(10.0, i / 100.0);
    const std::complex<double> v = 1000.0 / std::complex<double>(1.0, freq / 1e3);
    f.real.push_back(freq);
    f.imag.push_back(0.0);
    h.real.push_back(v.real());
    h.imag.push_back(v.imag());
  }
  return {sim::Plot{"ac1", {f, h}}};
}

sim::Measurement expression(std::string name, std::string text) {
  sim::Measurement m;
  m.name = std::move(name);
  m.kind = sim::MeasKind::expression;
  m.expression = std::move(text);
  return m;
}

}  // namespace

TEST_CASE("Peak to peak in a window", "[cap:simulation-measurements-and-statistics][req:Measurement definitions]") {
  const sim::Plots p = tran({0, 1, 2, 3}, {0, 4, -2, 0});
  CHECK(value_of(p, {"pp", "tran", "pp", "v(out)", "-from", "0.5", "-to", "2.5"}) == 6.0);
  CHECK(value_of(p, {"m", "tran", "min_at", "v(out)"}) == 2.0);
  CHECK(value_of(p, {"m", "tran", "max_at", "v(out)"}) == 1.0);
  CHECK(value_of(p, {"m", "tran", "integ", "v(out)"}) == Approx(2.0 + 1.0 - 1.0));
  CHECK(value_of(p, {"m", "tran", "deriv_at", "v(out)", "1"}) == -6.0);   // segment to the right
  CHECK(value_of(p, {"m", "tran", "deriv_at", "v(out)", "3"}) == 2.0);    // last sample: segment to the left
  CHECK(value_of(p, {"m", "tran", "deriv_at", "v(out)", "0.5"}) == 4.0);
  CHECK(value_of(p, {"m", "tran", "when", "v(out)", "-1", "rise", "last"}) == Approx(2.5));
  CHECK(value_of(p, {"m", "tran", "when", "v(out)", "1", "rise", "last"}) == Approx(0.25));
  CHECK(value_of(p, {"m", "tran", "when", "v(out)", "1", "either", "1", "-td", "1.2"}) == Approx(1.5));
}

TEST_CASE("Fall time on a falling ramp", "[cap:simulation-measurements-and-statistics][req:Measurement definitions]") {
  const sim::Plots p = tran({0, 1, 2}, {1, 1, 0});
  // 90 % at 1.1, 10 % at 1.9.
  CHECK(value_of(p, {"tf", "tran", "falltime", "v(out)", "0", "1"}) == Approx(0.8));
  CHECK(value_of(p, {"tf", "tran", "falltime", "v(out)", "0", "1", "0.2", "0.8"}) == Approx(0.6));
}

TEST_CASE("Unity-gain bandwidth and phase margin",
          "[cap:simulation-measurements-and-statistics][req:Measurement definitions]") {
  const sim::Plots p = single_pole();
  CHECK(value_of(p, {"a0", "ac", "dcgain", "v(out)"}) == Approx(60.0).margin(0.001));
  CHECK(value_of(p, {"u", "ac", "ugbw", "v(out)"}) == Approx(1e6).epsilon(0.005));
  CHECK(value_of(p, {"pm", "ac", "phase_margin", "v(out)"}) == Approx(90.0).margin(0.1));
  CHECK(value_of(p, {"bw", "ac", "bw3db", "v(out)"}) == Approx(1e3).epsilon(0.005));
  // One pole never reaches -180 degrees.
  const sim::MeasValue gm = sim::measure(p, parse({"gm", "ac", "gain_margin", "v(out)"}));
  CHECK_FALSE(gm.value);
  CHECK(gm.reason == "no crossing of -180 (fall, k=1)");
}

TEST_CASE("Gain margin of three poles", "[cap:simulation-measurements-and-statistics][req:Measurement definitions]") {
  // H = 1000 / (1 + j f/1k)^3: phase -180 at f = 1k * tan(60 deg); |H| there = 1000 / 8.
  sim::Plots p = single_pole();
  sim::Vector& h = p[0].vectors[1];
  for (std::size_t i = 0; i < h.real.size(); ++i) {
    const std::complex<double> v = 1000.0 / std::pow(std::complex<double>(1.0, p[0].vectors[0].real[i] / 1e3), 3);
    h.real[i] = v.real();
    h.imag[i] = v.imag();
  }
  CHECK(value_of(p, {"gm", "ac", "gain_margin", "v(out)"}) == Approx(-20.0 * std::log10(1000.0 / 8.0)).margin(0.05));
}

TEST_CASE("A measurement with no result has no value with a reason",
          "[cap:simulation-measurements-and-statistics][req:Measurement definitions]") {
  const sim::Plots p = tran({0, 1}, {0, 0.5});
  const std::vector<sim::Measurement> list{parse({"t1", "tran", "cross", "v(out)", "0.9", "1", "rise"}),
                                           parse({"t2", "tran", "max", "v(x)"}),
                                           parse({"t3", "tran", "max", "v(out)"})};
  const auto values = sim::evaluate_point(list, p);
  CHECK(values[0].reason == "no crossing of 0.9 (rise, k=1)");
  CHECK(values[1].reason == "vector v(x) not in plot tran");
  CHECK(values[2].value == 0.5);  // the others still run
}

TEST_CASE("Measurement names and plot selection", "[cap:simulation-measurements-and-statistics][req:Measurement definitions]") {
  CHECK(sim::is_measurement_name("_tpd2"));
  CHECK_FALSE(sim::is_measurement_name("2x"));
  CHECK_FALSE(sim::is_measurement_name("sqrt"));  // a function name
  CHECK_FALSE(sim::parse_measurement({"a", "tran", "cross", "v(out)", "0.5"}).ok());
  CHECK(sim::parse_measurement({"a", "tran", "cross", "v(out)", "0.5"}).error().code == "SIM-MEAS-001");
  sim::Plots p = tran({0, 1}, {0, 1});
  p.push_back(sim::Plot{"tran2", {real_vector("time", "time", {0, 1}), real_vector("v(out)", "voltage", {0, 3})}});
  CHECK(value_of(p, {"a", "tran#2", "max", "v(out)"}) == 3.0);
  CHECK(value_of(tran({0, 1}, {0, 2}, "out"), {"a", "tran", "max", "v(out)"}) == 2.0);  // v(out) finds out
  const std::vector<sim::Measurement> dup{parse({"Tpd", "tran", "max", "v(out)"}), parse({"tpd", "tran", "min", "v(out)"})};
  CHECK(sim::check_measurements(dup).error().text == "Measure tpd: duplicate name");
  CHECK(sim::measurement_text(parse({"d", "tran", "delay", "v(a)", "0.9", "1", "rise", "v(b)", "0.9", "last", "fall"})) ==
        "d tran delay v(a) 0.9 1 rise v(b) 0.9 last fall");
}

TEST_CASE("Gain-bandwidth product", "[cap:simulation-measurements-and-statistics][req:Measurement expressions]") {
  const sim::Plots p = tran({0, 1}, {1000, 1000});
  const std::vector<sim::Measurement> list{expression("gbw", "a0 * fc"), parse({"a0", "tran", "max", "v(out)"}),
                                           expression("fc", "1meg")};
  REQUIRE(sim::check_measurements(list).ok());
  const auto values = sim::evaluate_point(list, p);
  CHECK(values[0].value == 1e9);
}

TEST_CASE("Power precedence", "[cap:simulation-measurements-and-statistics][req:Measurement expressions]") {
  auto e = sim::Expression::parse("-2^2 + 10/4");
  REQUIRE(e.ok());
  std::string reason;
  CHECK(e.value().evaluate([](const std::string&, std::string&) { return std::optional<double>{}; }, reason) == -1.5);
  CHECK(sim::Expression::parse("2^3^2").value().evaluate({}, reason) == 512.0);  // right-associative
  CHECK(sim::Expression::parse("max(1, 5, 3) + db(10) + POW(2, 3)").value().evaluate({}, reason) == 5.0 + 20.0 + 8.0);
}

TEST_CASE("Expression failures give no value or are rejected",
          "[cap:simulation-measurements-and-statistics][req:Measurement expressions]") {
  std::string reason;
  const auto none = [](const std::string&, std::string&) { return std::optional<double>{}; };
  CHECK_FALSE(sim::Expression::parse("ln(0)").value().evaluate(none, reason));
  CHECK(reason == "ln of a number <= 0");
  CHECK_FALSE(sim::Expression::parse("1/0").value().evaluate(none, reason));
  CHECK(reason == "division by zero");
  CHECK_FALSE(sim::Expression::parse("sqrt(-1)").value().evaluate(none, reason));
  CHECK_FALSE(sim::Expression::parse("exp(1000)").value().evaluate(none, reason));
  CHECK(reason == "non-finite result");
  CHECK(sim::Expression::parse("1 +").error().code == "SIM-MEAS-004");
  CHECK(sim::Expression::parse("foo(1)").error().code == "SIM-MEAS-004");

  const std::vector<sim::Measurement> cyclic{expression("a", "b + 1"), expression("b", "a")};
  CHECK(sim::check_measurements(cyclic).error().text == "Measure a: circular reference");
  CHECK(sim::check_measurements(cyclic).error().code == "SIM-MEAS-003");
  const std::vector<sim::Measurement> unknown{expression("a", "zz * 2")};
  CHECK(sim::check_measurements(unknown).error().text == "Measure a: unknown name zz");
  CHECK(sim::check_measurements(unknown, {"ZZ"}).ok());  // a dimension value

  // An operand with no value: no value with the reason.
  const std::vector<sim::Measurement> chain{parse({"t", "tran", "cross", "v(out)", "5", "1", "rise"}),
                                            expression("f", "1 / T")};
  const auto values = sim::evaluate_point(chain, tran({0, 1}, {0, 1}));
  CHECK_FALSE(values[1].value);
  CHECK(values[1].reason == "t has no value");
  // Dimension values resolve after measurements, case-insensitively.
  const std::vector<sim::Measurement> dims{expression("x", "Temp * 2")};
  CHECK(sim::evaluate_point(dims, {}, {{"temp", 27.0}})[0].value == 54.0);
}

TEST_CASE("Expression size and nesting limits", "[cap:simulation-measurements-and-statistics][req:Measurement expressions]") {
  CHECK(sim::Expression::parse(std::string(sim::kMaxExpressionBytes + 1, '1')).error().code == "SIM-MEAS-010");
  const std::string deep = std::string(200, '(') + "1" + std::string(200, ')');
  CHECK(sim::Expression::parse(deep).error().code == "SIM-MEAS-010");
  CHECK(sim::Expression::parse(std::string(500, '-') + "1").error().code == "SIM-MEAS-010");
  CHECK(sim::Expression::parse(std::string(20, '(') + "1" + std::string(20, ')')).ok());
}

TEST_CASE("IHP testbench measure", "[cap:simulation-measurements-and-statistics][req:Import of ngspice measure statements]") {
  const auto imported = sim::import_measure_statements(
      {"* tb", ".control", "let gain_dB = vdb(inv_out)", "meas ac gain_passband_dB max gain_dB", ".endc", ".end"});
  REQUIRE(imported.measurements.size() == 1);
  const sim::Measurement& m = imported.measurements[0];
  CHECK(m.name == "gain_passband_dB");
  CHECK(m.kind == sim::MeasKind::max);
  CHECK(m.plot == "ac");
  CHECK(m.vector == "gain_db");
  CHECK(m.imported);
  CHECK(imported.warnings.empty());
}

TEST_CASE("Unsupported form", "[cap:simulation-measurements-and-statistics][req:Import of ngspice measure statements]") {
  const auto imported = sim::import_measure_statements({".meas tran e1 ERR v(a) v(b)", ".meas tran d1 DERIV v(a) WHEN v(b)=1"});
  CHECK(imported.measurements.empty());
  REQUIRE(imported.warnings.size() == 2);
  CHECK(imported.warnings[0].text == "Measure e1: form not supported; computed by ngspice only");
  CHECK(imported.warnings[0].code == "SIM-MEAS-005");
  // A `meas` command outside .control is not a statement.
  CHECK(sim::import_measure_statements({"meas tran x max v(a)"}).measurements.empty());
}

TEST_CASE("The mapping of ngspice measure forms", "[cap:simulation-measurements-and-statistics][req:Import of ngspice measure statements]") {
  const auto imported = sim::import_measure_statements({
      ".meas tran tpd TRIG v(in) VAL=0.9 RISE=1 TD=1n TARG v(out) VAL=0.9 FALL=LAST",
      ".MEASURE TRAN v1 FIND v(out) AT=2n",
      ".meas tran v2 find v(out) when v(in)=0.9 cross=2",
      ".meas tran t3 WHEN v(out)=0.5 FALL=1",
      ".meas tran a4 AVG v(out) FROM=1n",
      "+ TO=3n",
      ".meas tran s5 DERIV v(out) AT=1n",
      ".meas tran p6 PARAM='tpd*2'",
      ".meas dc i7 MAX_AT i(vdd)",
  });
  CHECK(imported.warnings.empty());
  REQUIRE(imported.measurements.size() == 8);
  const auto& m = imported.measurements;
  CHECK(m[0].kind == sim::MeasKind::delay);
  CHECK(m[0].trig.vector == "v(in)");
  CHECK(m[0].trig.td == 1e-9);
  CHECK(m[0].targ.last);
  CHECK(m[0].targ.dir == -1);
  CHECK(m[1].kind == sim::MeasKind::value_at);
  CHECK(m[1].at == 2e-9);
  CHECK(m[2].at_when->vector == "v(in)");
  CHECK(m[2].at_when->k == 2);
  CHECK(m[3].kind == sim::MeasKind::when);
  CHECK(m[4].from == 1e-9);
  CHECK(*m[4].to == Approx(3e-9));
  CHECK(m[5].kind == sim::MeasKind::deriv_at);
  CHECK(m[6].expression == "tpd*2");
  CHECK(m[7].plot == "dc");
  // Re-import on regeneration: imported entries replaced, user entries kept.
  sim::Measurement user;
  user.name = "tpd";
  const auto merged = sim::merge_imported({user}, m);
  CHECK(merged.size() == 8);
  CHECK_FALSE(merged[0].imported);
}

TEST_CASE("Rise time differs", "[cap:simulation-measurements-and-statistics][req:ngspice measure cross-check in debug builds]") {
  const sim::Plots p = tran({0, 1}, {0, 1});
  const std::vector<sim::Measurement> list{parse({"trise", "tran", "risetime", "v(out)", "0", "1"})};
  std::vector<hefesto::diag::Diagnostic> warnings;
  const auto values = sim::evaluate_point(list, p, {}, {"trise               =  9.000000e-01 targ=  1 trig= 0.1"}, &warnings);
  REQUIRE(values[0].value);
  CHECK(*values[0].value == Approx(0.8));  // Hefesto's value is the result
  if constexpr (sim::kMeasCrossCheck) {
    REQUIRE(warnings.size() == 1);
    CHECK(warnings[0].code == "SIM-MEAS-008");
    CHECK(warnings[0].text == "Measure trise: Hefesto 0.8 and ngspice 0.9 differ by more than the tolerance; "
                              "Hefesto's value is used");
  } else {
    CHECK(warnings.empty());  // release builds do not run the cross-check
  }
  warnings.clear();
  (void)sim::evaluate_point(list, p, {}, {"trise = 8.0000001e-01"}, &warnings);
  CHECK(warnings.empty());  // within the tolerance
  CHECK(sim::ngspice_measure_values({"tpd = 1.5e-10 targ= 2e-9", "Error: x = y", "noise"}).at("tpd") == 1.5e-10);
}
