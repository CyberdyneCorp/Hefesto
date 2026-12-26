// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs-property-matching: properties of interest, promotion, tolerance
// (Q-LVS-7), missing properties, timing, pin-associated properties,
// series/parallel reconciliation (Q-LVS-8, Q-LVS-18), property errors
// (Q-LVS-10) and topology. Values are Hefesto-authored.
//
// Owner: LVSPROP.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/lvs/cmp/compare.hpp"
#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/prop/properties.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "sanitizers.hpp"

namespace {

namespace lvs = hefesto::lvs;
namespace rule = hefesto::lvs::merge_rule;

using Record = std::vector<std::pair<std::string, std::string>>;

lvs::Cell fet(std::initializer_list<lvs::PropertyDef> definitions) {
  lvs::Cell klass{"nfet"};
  klass.device_class = lvs::DeviceClass::fet;
  for (const char* pin : {"drain", "gate", "source", "bulk"}) {
    klass.ports.push_back(lvs::Port{pin, klass.add_net(pin), false});
  }
  klass.properties = definitions;
  return klass;
}

lvs::PropertyDef def(std::string key, lvs::PropertyType type, double tolerance, std::uint16_t merge = 0,
                     std::string fallback = {}) {
  lvs::PropertyDef definition;
  definition.key = std::move(key);
  definition.type = type;
  definition.tolerance = tolerance;
  definition.merge = merge;
  definition.default_value = std::move(fallback);
  return definition;
}

lvs::Instance device(std::string name, std::initializer_list<Record> records) {
  lvs::Instance instance;
  instance.name = std::move(name);
  instance.connections = {1, 2, 3, 4};
  for (const auto& record : records) {
    lvs::PropertyRecord converted;
    for (const auto& [key, value] : record) {
      converted.push_back(lvs::Property{key, value});
    }
    instance.properties.push_back(std::move(converted));
  }
  return instance;
}

struct Check {
  lvs::Cell class1;
  lvs::Cell class2;
  lvs::PropertySettings settings;

  explicit Check(lvs::Cell klass) : class1(klass), class2(std::move(klass)) {}

  lvs::PairCheck run(const lvs::Instance& a, const lvs::Instance& b, std::vector<std::uint32_t> keys1 = {},
                     std::vector<std::uint32_t> keys2 = {}) const {
    const lvs::DeviceSide one{a.name, &class1, &a, keys1};
    const lvs::DeviceSide two{b.name, &class2, &b, keys2};
    return lvs::check_device_pair(one, two, settings);
  }
};

bool reported(const lvs::PairCheck& check, std::string_view text) {
  for (const auto& line : check.report) {
    if (line == text) {
      return true;
    }
  }
  return false;
}

const lvs::PropertyDef kW = def("W", lvs::PropertyType::real, 0.01);
const lvs::PropertyDef kL = def("L", lvs::PropertyType::real, 0.01);

}  // namespace

// --------------------------------------------------- of interest

TEST_CASE("Unlisted property ignored", "[cap:lvs-property-matching][req:Properties of interest]") {
  const Check check{fet({kW, kL})};
  const auto result = check.run(device("M1", {{{"W", "1"}, {"L", "1"}, {"ad", "1p"}}}),
                                device("M2", {{{"W", "1"}, {"L", "1"}, {"ad", "2p"}}}));
  CHECK(result.outcome == lvs::PropertyOutcome::match);
  CHECK(result.errors.empty());
}

TEST_CASE("Missing multiplier is one", "[cap:lvs-property-matching][req:Properties of interest]") {
  const Check check{fet({kW})};
  CHECK(check.run(device("M1", {{{"W", "1"}, {"M", "1"}}}), device("M2", {{{"W", "1"}}})).outcome ==
        lvs::PropertyOutcome::match);
  const auto two = check.run(device("M1", {{{"W", "1"}, {"M", "2"}}}), device("M2", {{{"W", "1"}}}));
  CHECK(two.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(two, " M circuit1: 2   circuit2: 1   (delta=1, cutoff=0)"));
}

// -------------------------------------------------------- promotion

TEST_CASE("SI string promoted", "[cap:lvs-property-matching][req:Value types and promotion]") {
  const Check check{fet({kW})};
  CHECK(check.run(device("M1", {{{"W", "1u"}}}), device("M2", {{{"W", "1e-6"}}})).outcome ==
        lvs::PropertyOutcome::match);
}

TEST_CASE("Promotion toward the target type", "[cap:lvs-property-matching][req:Value types and promotion]") {
  Check integer{fet({def("nf", lvs::PropertyType::integer, 0)})};
  CHECK(integer.run(device("M1", {{{"nf", "2.0"}}}), device("M2", {{{"nf", "2"}}})).outcome ==
        lvs::PropertyOutcome::match);
  // Circuit 2 declares nf a double: the double wins as the target.
  integer.class2.properties = {def("nf", lvs::PropertyType::real, 0.5)};
  CHECK(integer.run(device("M1", {{{"nf", "2"}}}), device("M2", {{{"nf", "2.4"}}})).outcome ==
        lvs::PropertyOutcome::match);
  const Check text{fet({def("model", lvs::PropertyType::string, 0, 0, "x")})};
  const auto mismatch = text.run(device("M1", {{{"model", "lvt"}}}), device("M2", {{{"model", "1.5"}}}));
  CHECK(mismatch.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(mismatch, " model circuit1: \"lvt\"   circuit2: \"1.5\"   (exact match req'd)"));
  const Check integers{fet({def("nf", lvs::PropertyType::integer, 0)})};
  const auto typed = integers.run(device("M1", {{{"nf", "2.5"}}}), device("M2", {{{"nf", "abc"}}}));
  // R14-LVS-9: a string prints in double quotes (lvs-property-matching, NG-READ-14).
  CHECK(reported(typed, " nf circuit1: 2.5   \"abc\"  (property type mismatch)"));
}

// -------------------------------------------------------- tolerance

TEST_CASE("Width within tolerance", "[cap:lvs-property-matching][req:Tolerance rules]") {
  const Check check{fet({kW})};
  CHECK(check.run(device("M1", {{{"W", "1.000e-6"}}}), device("M2", {{{"W", "1.005e-6"}}})).outcome ==
        lvs::PropertyOutcome::match);
}

TEST_CASE("Length mismatch line", "[cap:lvs-property-matching][req:Tolerance rules]") {
  const Check check{fet({kL})};
  const auto result = check.run(device("/M1", {{{"L", "0.15"}}}), device("M5", {{{"L", "0.18"}}}));
  REQUIRE(result.report.size() == 2);
  CHECK(result.report[0] == "M1 vs. M5:");
  CHECK(result.report[1] == " L circuit1: 0.15   circuit2: 0.18   (delta=18.2%, cutoff=1%)");
  REQUIRE(result.errors.size() == 1);
  CHECK(result.errors[0].property == "L");
}

TEST_CASE("String prefix and expression rules", "[cap:lvs-property-matching][req:Tolerance rules]") {
  const Check prefix{fet({def("model", lvs::PropertyType::string, 3, 0, "x")})};
  CHECK(prefix.run(device("M1", {{{"model", "LVTa"}}}), device("M2", {{{"model", "lvtb"}}})).outcome ==
        lvs::PropertyOutcome::match);
  const auto differ = prefix.run(device("M1", {{{"model", "hvt"}}}), device("M2", {{{"model", "lvt"}}}));
  CHECK(reported(differ, " model circuit1: \"hvt\"   circuit2: \"lvt\"   (check to 3 chars.)"));
  const Check expression{fet({kW})};
  const auto unresolved = expression.run(device("M1", {{{"W", "'wp*2'"}}}), device("M2", {{{"W", "'wn*2'"}}}));
  CHECK(reported(unresolved, " W (unresolved expressions.)"));
}

TEST_CASE("Type mismatch line prints both values", "[cap:lvs-property-matching][req:Value types and promotion]") {
  // R3-7 f (approved 2026-11-28; NG-PROP-08): each value as its type prints
  // it, an unresolved expression as `(unresolved expression)`.
  const Check check{fet({kW})};
  const auto expression = check.run(device("M1", {{{"W", "'nosuch*2'"}}}), device("M2", {{{"W", "2"}}}));
  CHECK(reported(expression, " W circuit1: (unresolved expression)   2  (property type mismatch)"));
  const auto text = check.run(device("M1", {{{"W", "wide"}}}), device("M2", {{{"W", "1.5"}}}));
  CHECK(reported(text, " W circuit1: \"wide\"   1.5  (property type mismatch)"));
}

TEST_CASE("Relative tolerance follows netgen with netgen-compat ON", "[cap:lvs-property-matching][req:Tolerance rules]") {
  // Q-LVS-7 (compat) ON: 2|a-b|/(a+b); a negative sum gives a negative
  // ratio, which matches; 0 and 0 give NaN, which matches.
  CHECK(std::isnan(lvs::relative_delta(0.0, 0.0, true)));
  CHECK(lvs::within_relative_tolerance(0.0, 0.0, 0.01, true));
  CHECK(lvs::within_relative_tolerance(-1.0, -3.0, 0.01, true));
  CHECK_FALSE(lvs::within_relative_tolerance(1.0, -1.0, 0.01, true));  // +inf
  Check check{fet({kW})};
  check.settings.netgen_compat = true;
  CHECK(check.run(device("M1", {{{"W", "-1"}}}), device("M2", {{{"W", "-3"}}})).outcome ==
        lvs::PropertyOutcome::match);
}

TEST_CASE("Relative tolerance uses the larger magnitude with netgen-compat OFF",
          "[cap:lvs-property-matching][req:Tolerance rules]") {
  // Q-LVS-7 (compat) OFF: |a-b|/max(|a|,|b|); two zeros match.
  CHECK(lvs::relative_delta(0.0, 0.0, false) == 0.0);
  CHECK(lvs::within_relative_tolerance(0.0, 0.0, 0.01, false));
  CHECK_FALSE(lvs::within_relative_tolerance(-1.0, -3.0, 0.01, false));
  CHECK(lvs::relative_delta(1.0, 1.01, false) == std::fabs(1.0 - 1.01) / 1.01);
  Check check{fet({kW})};
  check.settings.netgen_compat = false;
  CHECK(check.run(device("M1", {{{"W", "-1"}}}), device("M2", {{{"W", "-3"}}})).outcome ==
        lvs::PropertyOutcome::mismatch);
}

// ---------------------------------------------------------- missing

TEST_CASE("A property missing on one side", "[cap:lvs-property-matching][req:Missing properties]") {
  const Check check{fet({kW, kL})};
  const auto result = check.run(device("M1", {{{"W", "1"}, {"L", "1"}}}), device("M2", {{{"W", "1"}}}));
  CHECK(reported(result, "Property L in circuit1 has no matching property in circuit2"));
  const auto mirror = check.run(device("M1", {{{"W", "1"}}}), device("M2", {{{"W", "1"}, {"L", "1"}}}));
  CHECK(reported(mirror, "Property L in circuit2 has no matching property in circuit1"));
}

TEST_CASE("A device with no records", "[cap:lvs-property-matching][req:Missing properties]") {
  const Check check{fet({kW})};
  CHECK(check.run(device("M1", {}), device("M2", {{{"M", "1"}}})).outcome == lvs::PropertyOutcome::match);
  const auto result = check.run(device("M1", {{{"W", "1"}}}), device("M2", {}));
  CHECK(result.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(result, "Circuit 1 nfet instance M1 property \"W\" has no match in circuit 2."));
}

// ------------------------------------------------------------ timing

TEST_CASE("Property error does not cause mismatch", "[cap:lvs-property-matching][req:When properties are checked]") {
  lvs::NetlistDb db;
  const auto one = lvs::read_netlist(
      db, lvs::Source{"one.spice", std::string{".subckt inv A Y VDD VSS\nM1 Y A VDD VDD pfet W=2\nM2 Y A VSS VSS nfet W=1\n.ends\n"}},
      lvs::Format::spice, {});
  const auto two = lvs::read_netlist(
      db, lvs::Source{"two.spice", std::string{".subckt inv A Y VDD VSS\nM1 Y A VDD VDD pfet W=2\nM2 Y A VSS VSS nfet W=1.5\n.ends\n"}},
      lvs::Format::spice, {});
  REQUIRE(one.ok());
  REQUIRE(two.ok());
  lvs::Comparison comparison{db, one.value(), db, two.value(), {}};
  const auto result = comparison.resolve();
  CHECK(result.status == lvs::PairStatus::match_property_errors);
  CHECK(result.property_state == lvs::PropertyState::errors);
  REQUIRE(result.property_errors.size() == 1);
  CHECK(result.property_errors[0].property == "W");
  bool verdict = false;
  for (const auto& line : result.log) {
    verdict = verdict || line.text == "Netlists match uniquely with property errors.";
  }
  CHECK(verdict);
  // The failed pair is checked once: verifying again adds no error.
  CHECK(comparison.verify(lvs::VerifyOption::unique, false).value == -3);
  CHECK(comparison.result().property_errors.size() == 1);
  const auto out = comparison.verify(lvs::VerifyOption::properties, false);
  REQUIRE(out.lines.size() >= 3);
  CHECK(out.lines[1].text == "Property errors were found.");
}

TEST_CASE("Parallelized instances disagree on pin connections",
          "[cap:lvs-property-matching][req:When properties are checked]") {
  const Check check{fet({})};
  auto a = device("M1", {{}});
  auto b = device("M2", {{}});
  a.open_pins = {lvs::OpenPin::none, lvs::OpenPin::none, lvs::OpenPin::no_connects, lvs::OpenPin::none};
  b.open_pins = {lvs::OpenPin::none, lvs::OpenPin::none, lvs::OpenPin::tied_together, lvs::OpenPin::none};
  const auto result = check.run(a, b);
  CHECK(result.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(result, "  Parallelized instances disagree on pin connections."));
  CHECK(reported(result, "    Circuit1 instance M1 pin source connections are no connects (1)"));
  // R3-7 d (approved 2026-11-28): tied together prints 0.
  CHECK(reported(result, "    Circuit2 instance M2 pin source connections are tied together (0)"));
  // A permutable alternative that agrees is accepted.
  Check permuted{fet({})};
  permuted.class1.permutes.push_back(lvs::PinPair{"drain", "source"});
  b.open_pins = {lvs::OpenPin::no_connects, lvs::OpenPin::none, lvs::OpenPin::tied_together, lvs::OpenPin::none};
  CHECK(permuted.run(a, b).outcome == lvs::PropertyOutcome::match);
}

namespace {

/// A pin-connection disagreement on the source pin, with the instances in a
/// parent cell whose net 3 is `tied` (R8-9).
lvs::PairCheck pin_connection_check(bool compat) {
  Check check{fet({})};
  check.settings.netgen_compat = compat;
  lvs::Cell parent{"top"};
  for (const char* net : {"d", "g", "tied", "b"}) {
    parent.add_net(net);
  }
  auto a = device("nmos:1", {{}});
  auto b = device("nmos:1", {{}});
  a.open_pins = {lvs::OpenPin::none, lvs::OpenPin::none, lvs::OpenPin::tied_together, lvs::OpenPin::none};
  b.open_pins = {lvs::OpenPin::none, lvs::OpenPin::none, lvs::OpenPin::no_connects, lvs::OpenPin::none};
  const lvs::DeviceSide one{a.name, &check.class1, &a, {}, &parent};
  const lvs::DeviceSide two{b.name, &check.class2, &b, {}, &parent};
  return lvs::check_device_pair(one, two, check.settings);
}

}  // namespace

TEST_CASE("Pin-connection lines name the net and print no header with netgen-compat ON",
          "[cap:lvs-property-matching][req:When properties are checked]") {
  // NG-PROP-12, NG-PROP-18 (run 46793954631); R8-9.
  const auto result = pin_connection_check(true);
  REQUIRE(result.report.size() == 3);
  CHECK(result.report[0] == "  Parallelized instances disagree on pin connections.");
  CHECK(result.report[1] == "    Circuit1 instance nmos:1 pin tied connections are tied together (0)");
  CHECK(result.report[2] == "    Circuit2 instance nmos:1 pin tied connections are no connects (1)");
}

TEST_CASE("Pin-connection lines keep the header and the pin name with netgen-compat OFF",
          "[cap:lvs-property-matching][req:When properties are checked]") {
  const auto result = pin_connection_check(false);
  REQUIRE(result.report.size() == 4);
  CHECK(result.report[0] == "nmos:1 vs. nmos:1:");
  CHECK(result.report[2] == "    Circuit1 instance nmos:1 pin source connections are tied together (0)");
}

// ---------------------------------------------------- pin associated

TEST_CASE("Source/drain area swap", "[cap:lvs-property-matching][req:Pin-associated properties]") {
  auto as = def("as", lvs::PropertyType::real, 0.01);
  as.pin = "source";
  auto ad = def("ad", lvs::PropertyType::real, 0.01);
  ad.pin = "drain";
  Check check{fet({as, ad})};
  check.class1.permutes.push_back(lvs::PinPair{"drain", "source"});
  check.class2.permutes.push_back(lvs::PinPair{"drain", "source"});
  const auto layout = device("M1", {{{"as", "1"}, {"ad", "2"}}});
  const auto schematic = device("M1", {{{"as", "2"}, {"ad", "1"}}});
  // Net keys: the layout's drain is on the schematic's source net.
  CHECK(check.run(layout, schematic, {10, 11, 12, 13}, {12, 11, 10, 13}).outcome == lvs::PropertyOutcome::match);
  CHECK(check.run(layout, schematic, {10, 11, 12, 13}, {10, 11, 12, 13}).outcome == lvs::PropertyOutcome::mismatch);
}

namespace {

/// NG-PROP-06's inputs (Hefesto-authored): `AS`/`AD` associated to source and
/// drain, `permute default`, circuit 2's device flipped with the values
/// exchanged; the pair compared with `netgen_compat` set to `compat`.
lvs::PairResult flipped_device(bool compat, std::string_view second_values = "AS=2p AD=1p") {
  lvs::NetlistDb db;
  const auto one = lvs::read_netlist(
      db, lvs::Source{"a.spice", std::string{".subckt top d g s b\nM1 d g s b nmos W=1u L=0.15u AS=1p AD=2p\n.ends\n"}},
      lvs::Format::spice, {});
  const auto two = lvs::read_netlist(
      db, lvs::Source{"b.spice", ".subckt top d g s b\nM1 s g d b nmos W=1u L=0.15u " + std::string{second_values} +
                                     "\n.ends\n"},
      lvs::Format::spice, {});
  REQUIRE(one.ok());
  REQUIRE(two.ok());
  for (lvs::FileNumber file : {0, 1}) {
    const auto id = db.find_cell("nmos", file);
    REQUIRE(id.has_value());
    auto& klass = db.cells.at(*id);
    klass.permutes.push_back(lvs::PinPair{"drain", "source"});
    auto as = def("AS", lvs::PropertyType::real, 0.01);
    as.pin = "source";
    auto ad = def("AD", lvs::PropertyType::real, 0.01);
    ad.pin = "drain";
    klass.properties.push_back(as);
    klass.properties.push_back(ad);
  }
  lvs::CompareOptions options;
  options.netgen_compat = compat;
  lvs::Comparison comparison{db, one.value(), db, two.value(), options};
  return comparison.resolve();
}

bool logged_line(const lvs::PairResult& result, std::string_view text) {
  for (const auto& line : result.log) {
    if (line.text == text) {
      return true;
    }
  }
  return false;
}

}  // namespace

TEST_CASE("R6-4: a flipped device's associated properties fail without detail lines with netgen-compat ON",
          "[cap:lvs-property-matching][req:Pin-associated properties]") {
  // R6-4 (A), approved 2026-12-01 (NG-PROP-06): the check made during
  // verification does not exchange AS and AD, the report check does.
  const auto result = flipped_device(true);
  CHECK(result.status == lvs::PairStatus::match_property_errors);
  CHECK(result.property_state == lvs::PropertyState::errors);
  CHECK(logged_line(result, "Netlists match uniquely with property errors."));
  CHECK(result.property_errors.empty());
  for (const auto& line : result.log) {
    CHECK_FALSE(line.text.ends_with(" vs. M1:"));
  }
}

TEST_CASE("R6-4: a flipped device's associated properties follow the exchange with netgen-compat OFF",
          "[cap:lvs-property-matching][req:Pin-associated properties]") {
  const auto result = flipped_device(false);
  CHECK(result.status == lvs::PairStatus::match);
  CHECK(result.property_state == lvs::PropertyState::none);
  CHECK(logged_line(result, "Netlists match uniquely."));
}

TEST_CASE("R6-4: a real difference after the exchange is printed in both modes",
          "[cap:lvs-property-matching][req:Pin-associated properties]") {
  for (const bool compat : {true, false}) {
    const auto result = flipped_device(compat, "AS=2p AD=3p");
    CHECK(result.status == lvs::PairStatus::match_property_errors);
    REQUIRE(result.property_errors.size() == 1);
    CHECK(result.property_errors[0].property == "AS");
  }
}

// --------------------------------------------------- reconciliation

TEST_CASE("Fingers versus wide device", "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // Both modes match. M9 R10 (proposed row R10-LVS-4): with netgen-compat
  // ON the completion line is left out for parallel fingers against one
  // device, as NG-RED-01 shows (it was printed before); OFF reads each
  // network as a circuit (R6-3), so no reconciliation rounds run.
  for (const bool compat : {true, false}) {
    Check check{fet({def("w", lvs::PropertyType::real, 0.01, rule::kParallelAdd),
                     def("l", lvs::PropertyType::real, 0.01, rule::kParallelCritical)})};
    check.settings.netgen_compat = compat;
    const auto result = check.run(device("M1", {{{"w", "1"}, {"l", "0.15"}}, {{"w", "1"}, {"l", "0.15"}}}),
                                  device("M1", {{{"w", "2"}, {"l", "0.15"}, {"M", "1"}}}));
    CHECK(result.outcome == lvs::PropertyOutcome::match);
    CHECK(result.console.empty());
  }
}

TEST_CASE("R10-LVS-4: a chain against a parallel pair prints the completion line with netgen-compat ON",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // NG-PROP-19: 1k + 1k against 3k || 6k; both networks hold several
  // records and one carries a series marker.
  Check check{fet({def("value", lvs::PropertyType::real, 0.01, rule::kParallelPar | rule::kSeriesAdd)})};
  check.settings.netgen_compat = true;
  const auto chain = device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "1000"}}});
  const auto pair = device("r:1", {{{"value", "3000"}}, {{"value", "6000"}}});
  const auto result = check.run(chain, pair);
  REQUIRE(result.console.size() == 1);
  CHECK(result.console[0] == "No more changes can be made to series/parallel networks.");
  // NG-REP-06: a chain against one record prints nothing with ON.
  CHECK(check.run(chain, device("r:1", {{{"value", "2000"}}})).console.empty());
}

namespace {

/// A resistor-like class whose `value` adds in series and combines by par in
/// parallel (`property default` for resistors).
Check resistor_check(bool compat) {
  Check check{fet({def("value", lvs::PropertyType::real, 0.01, rule::kParallelPar | rule::kSeriesAdd)})};
  check.settings.netgen_compat = compat;
  return check;
}

}  // namespace

TEST_CASE("R6-3: a series merge after a parallel merge is read as a circuit with netgen-compat OFF",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // NG-HIER-08: circuit 2 is 1k + (2k || 1k) = 1666.67, circuit 1 two 1k in series.
  const Check check = resistor_check(false);
  const auto chain = device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "1000"}}});
  const auto network =
      device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "2000"}}, {{"value", "1000"}}});
  const auto result = check.run(chain, network);
  CHECK(result.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(result, " value circuit1: 2000   circuit2: 1666.67   (delta=16.7%, cutoff=1%)"));
  // NG-PROP-13 (P7-1): 1k + (2k || 3k) = 2200 against 1k.
  const auto p71 =
      device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "2000"}}, {{"value", "3000"}}});
  CHECK(check.run(device("r:1", {{{"value", "2200"}}}), p71).outcome == lvs::PropertyOutcome::match);
  // Two parallel pairs in series (NG-PROP-15): (1k || 2k) + (3k || 6k).
  const auto pairs = device("r:1", {{{"value", "1000"}}, {{"value", "2000"}}, {{"_tag", "+"}, {"value", "3000"}},
                                    {{"value", "6000"}}});
  CHECK(check.run(device("r:1", {{{"value", "2666.6667"}}}), pairs).outcome == lvs::PropertyOutcome::match);
}

TEST_CASE("R6-3: the records of a merged network fold as netgen does with netgen-compat ON",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // NG-PROP-13 (P7-1, run 46793954631): netgen combines all three records in
  // parallel, 1k || 2k || 3k = 545.455, against 1k.
  const Check check = resistor_check(true);
  const auto p71 =
      device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "2000"}}, {{"value", "3000"}}});
  const auto result = check.run(device("r:1", {{{"value", "1000"}}}), p71);
  CHECK(result.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(result, " value circuit1: 1000   circuit2: 545.455   (delta=58.8%, cutoff=1%)"));
}

TEST_CASE("R8-3: a network against a series chain sums every record with netgen-compat ON",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // NG-HIER-08 (netgen 1.5.327): circuit 2's 1k + (2k || 1k) compares as the
  // sum of its three records, 4000, against the chain 1k + 1k (2000).
  const Check check = resistor_check(true);
  const auto chain = device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "1000"}}});
  const auto network =
      device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "2000"}}, {{"value", "1000"}}});
  const auto result = check.run(chain, network);
  CHECK(result.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(result, " value circuit1: 2000   circuit2: 4000   (delta=66.7%, cutoff=1%)"));
  // A single record against a chain keeps its value: two series 1k against 2k match.
  CHECK(check.run(chain, device("r:1", {{{"value", "2000"}}})).outcome == lvs::PropertyOutcome::match);
  // NG-PROP-19, -20 (P8-4, run 46933453545): a parallel pair 3k, 6k against the
  // chain is summed too (9000), in either circuit.
  const auto pair = device("r:1", {{{"value", "3000"}}, {{"value", "6000"}}});
  CHECK(reported(check.run(chain, pair), " value circuit1: 2000   circuit2: 9000   (delta=127%, cutoff=1%)"));
  CHECK(reported(check.run(pair, chain), " value circuit1: 9000   circuit2: 2000   (delta=127%, cutoff=1%)"));
}

TEST_CASE("R8-3: a network against a series chain is read as a circuit with netgen-compat OFF",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  const Check check = resistor_check(false);
  const auto chain = device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "1000"}}});
  const auto network =
      device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "2000"}}, {{"value", "1000"}}});
  CHECK(reported(check.run(chain, network), " value circuit1: 2000   circuit2: 1666.67   (delta=16.7%, cutoff=1%)"));
  // The parallel pair 3k, 6k is 2000 electrically, so it matches the chain.
  const auto pair = device("r:1", {{{"value", "3000"}}, {{"value", "6000"}}});
  CHECK(check.run(chain, pair).outcome == lvs::PropertyOutcome::match);
}

TEST_CASE("R8-3: hostile M and S against a series chain saturate with netgen-compat ON",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // Regression (M9 R9 review): folding M into S for the sum multiplied two
  // netlist counts in int64, so M = S = 2^32 overflowed (UB; UBSan aborts).
  const Check check = resistor_check(true);
  const auto chain = device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "1000"}}});
  const auto hostile = device("r:1", {{{"value", "1000"}, {"M", "4294967296"}, {"S", "4294967296"}}});
  CHECK(check.run(chain, hostile).outcome == lvs::PropertyOutcome::mismatch);
  CHECK(check.run(hostile, chain).outcome == lvs::PropertyOutcome::mismatch);
}

TEST_CASE("Parallel merges of hostile M saturate in either mode",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // Regression (M9 R9 review): merging equal records in parallel added their
  // M in int64, so two records at the int64 maximum overflowed.
  for (const bool compat : {false, true}) {
    const Check check = resistor_check(compat);
    const auto big = device("r:1", {{{"value", "1000"}, {"M", "9223372036854775807"}},
                                    {{"value", "1000"}, {"M", "9223372036854775807"}}});
    CHECK(check.run(big, device("r:1", {{{"value", "1000"}}})).outcome == lvs::PropertyOutcome::mismatch);
  }
}

TEST_CASE("R6-3: groups of series branches in parallel are read as a circuit with netgen-compat OFF",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // NG-RED-04 / NG-RED-07 (P7-2): (1k + 1k) || (1k + x) with the group markers of a
  // parallel merge of two series-merged devices.
  const Check check = resistor_check(false);
  const auto network = [](const char* last) {
    return device("r:1", {{{"_tag", ")"}, {"_tag", "("}, {"value", "1000"}},
                          {{"_tag", "+"}, {"value", "1000"}},
                          {{"_tag", "("}, {"value", "1000"}},
                          {{"_tag", "+"}, {"value", last}}});
  };
  const auto one_k = device("r:1", {{{"value", "1000"}}});
  CHECK(check.run(network("1000"), one_k).outcome == lvs::PropertyOutcome::match);
  const auto result = check.run(network("2000"), one_k);
  CHECK(result.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(result, " value circuit1: 1200   circuit2: 1000   (delta=16.7%, cutoff=1%)"));
}

TEST_CASE("R6-5: the verification-time check folds series branches in parallel by the parallel rule",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // R6-5 (A) ON, M9 R10 (NG-RED-04, NG-RED-08): (1k + 1k) || (1k + 1k)
  // against one 1k. The verification-time check of netgen-compat ON
  // (PropertySettings::fold_series_parallel, set by lvs/cmp) folds the four
  // records by the parallel rule, 250 against 1000, which fails even with a
  // tolerance of 100 % (NG-RED-08); the report check reconciles to 1k and
  // prints nothing, so the pair keeps the property-error result with no
  // detail line. Fails without the M9 R10 fold (the check matched).
  const auto network = device("r:1", {{{"_tag", ")"}, {"_tag", "("}, {"value", "1000"}},
                                      {{"_tag", "+"}, {"value", "1000"}},
                                      {{"_tag", "("}, {"value", "1000"}},
                                      {{"_tag", "+"}, {"value", "1000"}}});
  const auto one_k = device("r:1", {{{"value", "1000"}}});
  Check check{fet({def("value", lvs::PropertyType::real, 1.0, rule::kParallelPar | rule::kSeriesAdd)})};
  check.settings.netgen_compat = true;
  CHECK(check.run(network, one_k).outcome == lvs::PropertyOutcome::match);  // the report check
  check.settings.fold_series_parallel = true;
  CHECK(check.run(network, one_k).outcome == lvs::PropertyOutcome::mismatch);
  CHECK(check.run(one_k, network).outcome == lvs::PropertyOutcome::mismatch);
  // A plain series chain against one record is summed, not folded (NG-REP-06).
  const auto chain = device("r:1", {{{"value", "1000"}}, {{"_tag", "+"}, {"value", "1000"}}});
  CHECK(check.run(chain, device("r:1", {{{"value", "2000"}}})).outcome == lvs::PropertyOutcome::match);
}

TEST_CASE("Critical width is not folded (verify against netgen)",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  const Check check{fet({def("w", lvs::PropertyType::real, 0.01, rule::kParallelAdd | rule::kParallelCritical),
                         def("l", lvs::PropertyType::real, 0.01, rule::kParallelCritical)})};
  const auto result = check.run(device("M1", {{{"w", "1"}, {"l", "0.15"}}, {{"w", "1"}, {"l", "0.15"}}}),
                                device("M1", {{{"w", "2"}, {"l", "0.15"}, {"M", "1"}}}));
  CHECK(result.outcome == lvs::PropertyOutcome::mismatch);
}

TEST_CASE("Different finger counts with M", "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  const Check check{fet({def("W", lvs::PropertyType::real, 0.01)})};
  const auto layout = device("M1", {{{"W", "0.5"}}, {{"W", "0.5"}}, {{"W", "0.5"}}, {{"W", "0.5"}}});
  CHECK(check.run(layout, device("M1", {{{"W", "0.5"}, {"M", "4"}}})).outcome == lvs::PropertyOutcome::match);
  const auto three = check.run(layout, device("M1", {{{"W", "0.5"}, {"M", "3"}}}));
  CHECK(three.outcome == lvs::PropertyOutcome::mismatch);
}

TEST_CASE("Network size mismatch is reported", "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  const Check check{fet({def("W", lvs::PropertyType::real, 0.01)})};
  const auto result = check.run(device("M1", {{{"W", "1"}}, {{"W", "2"}}}), device("M2", {{{"W", "1"}}}));
  CHECK(result.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(result, "Circuit 1 parallel/series network does not match Circuit 2"));
}

TEST_CASE("Network dump names the circuit and instance",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // R3-7 e (approved 2026-11-28): header, series marker alone on a line,
  // each property on its own line as `  <key> = <value>`.
  const Check check{fet({def("W", lvs::PropertyType::real, 0.01)})};
  const auto result =
      check.run(device("M1", {{{"W", "1"}}, {{"_tag", "+"}, {"W", "2"}}}), device("/M2", {{{"W", "1"}}}));
  CHECK(reported(result, "Circuit 1 instance M1 network:"));
  CHECK(reported(result, "+"));
  CHECK(reported(result, "  W = 2"));
  CHECK(reported(result, "Circuit 2 instance M2 network:"));
  for (const auto& line : result.report) {
    CHECK((line.find("=") == std::string::npos || line.starts_with("  ")));
  }
}

TEST_CASE("Records equal within tolerance sort by the secondary key",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // R3-7 g (approved 2026-11-28): l (critical) differs within tolerance
  // between the circuits, so the records pair by w (the secondary key).
  const Check check{fet({def("w", lvs::PropertyType::real, 0.01, rule::kParallelAdd),
                         def("l", lvs::PropertyType::real, 0.01, rule::kParallelCritical)})};
  const auto one = device("M1", {{{"w", "2"}, {"l", "1.0"}}, {{"w", "1"}, {"l", "1.002"}}});
  const auto two = device("M1", {{{"w", "2"}, {"l", "1.002"}}, {{"w", "1"}, {"l", "1.0"}}});
  CHECK(check.run(one, two).outcome == lvs::PropertyOutcome::match);
  CHECK(check.run(two, one).outcome == lvs::PropertyOutcome::match);
}

TEST_CASE("Group markers that enclose no series records are removed",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // R3-7 b (approved 2026-11-28), step 1 of a round: the group around two
  // parallel records goes, so they merge by M.
  const Check check{fet({def("W", lvs::PropertyType::real, 0.01)})};
  const auto grouped = device("M1", {{{"_tag", "("}, {"W", "1"}}, {{"_tag", ")"}, {"W", "1"}}});
  CHECK(check.run(grouped, device("M2", {{{"W", "1"}, {"M", "2"}}})).outcome == lvs::PropertyOutcome::match);
}

// Regression (M9 R4 fix pass): removing stale group markers scanned forward
// from every group-open marker to the next group-close marker, so a network
// of N records each opening a group cost N squared steps per round. One
// forward pass now decides every group.
TEST_CASE("Stale group markers are removed in one pass",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  HEFESTO_SKIP_UNDER_TSAN();
  const Check check{fet({def("W", lvs::PropertyType::real, 0.01)})};
  lvs::Instance grouped = device("M1", {});
  for (int i = 0; i < 100'000; ++i) {
    grouped.properties.push_back(lvs::PropertyRecord{lvs::Property{"_tag", "("}, lvs::Property{"W", "1"}});
  }
  const auto wide = device("M2", {{{"W", "1"}, {"M", "100000"}}});
  const auto start = std::chrono::steady_clock::now();
  CHECK(check.run(grouped, wide).outcome == lvs::PropertyOutcome::match);
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds{10});
}

TEST_CASE("Series records merge by S", "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  const Check check{fet({def("value", lvs::PropertyType::value, 0.01, rule::kSeriesAdd)})};
  const auto chain = device("R1", {{{"value", "1k"}}, {{"_tag", "+"}, {"value", "1k"}}});
  CHECK(check.run(chain, device("R1", {{{"value", "1k"}, {"S", "2"}}})).outcome == lvs::PropertyOutcome::match);
  CHECK(check.run(chain, device("R1", {{{"value", "2k"}}})).outcome == lvs::PropertyOutcome::match);
}

TEST_CASE("A missing double takes the definition's default while merging",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // Regression (Q-LVS-18 fix, both modes): the record without W merges as
  // W = 1u (the default), not with an unset value.
  for (const bool compat : {true, false}) {
    Check check{fet({def("W", lvs::PropertyType::real, 0.01, 0, "1u")})};
    check.settings.netgen_compat = compat;
    const auto layout = device("M1", {{{"W", "1u"}}, {{"L", "1"}}});
    CHECK(check.run(layout, device("M1", {{{"W", "1u"}, {"M", "2"}}})).outcome == lvs::PropertyOutcome::match);
  }
}

TEST_CASE("Record order is stable across platforms", "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // Q-LVS-8 fix: a stable three-way order; records that differ only in a
  // non-key property keep their input order, so both orders give one result.
  const Check check{fet({def("w", lvs::PropertyType::real, 0.01, rule::kParallelAdd),
                         def("l", lvs::PropertyType::real, 0.01, rule::kParallelCritical)})};
  const auto ab = device("M1", {{{"w", "1"}, {"l", "0.2"}}, {{"w", "2"}, {"l", "0.1"}}});
  const auto ba = device("M1", {{{"w", "2"}, {"l", "0.1"}}, {{"w", "1"}, {"l", "0.2"}}});
  CHECK(check.run(ab, ba).outcome == lvs::PropertyOutcome::match);
  CHECK(check.run(ba, ab).outcome == lvs::PropertyOutcome::match);
}

// -------------------------------------------------- error results

TEST_CASE("A check that cannot compare fails with property-check-failed",
          "[cap:lvs-property-matching][req:Property error results]") {
  // Q-LVS-10 (replicate): the failure keeps netgen's outcome; the
  // structured result carries the detail.
  const auto a = device("M1", {});
  const lvs::DeviceSide one{a.name, nullptr, &a, {}};
  const lvs::DeviceSide two{a.name, nullptr, &a, {}};
  const auto result = lvs::check_device_pair(one, two, {});
  CHECK(result.outcome == lvs::PropertyOutcome::failure);
  REQUIRE(result.errors.size() == 1);
  CHECK(result.errors[0].detail == lvs::kPropertyCheckFailed);
}

TEST_CASE("Property error listed", "[cap:lvs-property-matching][req:Property error results]") {
  lvs::NetlistDb db;
  const std::string text1 = ".subckt inv A Y VDD VSS TEST\nM1 Y A VDD VDD pfet W=2\nM2 Y A VSS VSS nfet W=1\n.ends\n";
  const std::string text2 = ".subckt inv A Y VDD VSS\nM1 Y A VDD VDD pfet W=2\nM2 Y A VSS VSS nfet W=3\n.ends\n";
  const auto one = lvs::read_netlist(db, lvs::Source{"one.spice", text1}, lvs::Format::spice, {});
  const auto two = lvs::read_netlist(db, lvs::Source{"two.spice", text2}, lvs::Format::spice, {});
  REQUIRE(one.ok());
  REQUIRE(two.ok());
  lvs::Comparison comparison{db, one.value(), db, two.value(), {}};
  const auto result = comparison.resolve();
  CHECK(result.status == lvs::PairStatus::match_port_property_errors);
  CHECK(comparison.verify(lvs::VerifyOption::unique, false).value == -4);
}

// --------------------------------------------------------- topology

TEST_CASE("Strict refuses", "[cap:lvs-property-matching][req:Strict and relaxed topology]") {
  Check check{fet({def("W", lvs::PropertyType::real, 0.01)})};
  const auto layout = device("M1", {{{"W", "1"}, {"S", "2"}}, {{"W", "1"}, {"S", "2"}}});
  const auto schematic = device("M1", {{{"W", "1"}, {"S", "2"}, {"M", "2"}}});
  CHECK(check.run(layout, schematic).outcome == lvs::PropertyOutcome::match);  // relaxed
  check.settings.strict_topology = true;
  CHECK(check.run(layout, schematic).outcome == lvs::PropertyOutcome::mismatch);
}

// ------------------------------------------------------- platform

TEST_CASE("Tolerance edge on two platforms", "[cap:lvs-property-matching][req:Platform-independent property arithmetic]") {
  const Check check{fet({def("w", lvs::PropertyType::real, 0.01)})};
  CHECK(check.run(device("R1", {{{"w", "1.0"}}}), device("R1", {{{"w", "1.01"}}})).outcome ==
        lvs::PropertyOutcome::match);
  const auto result = check.run(device("R1", {{{"w", "1.0"}}}), device("R1", {{{"w", "1.03"}}}));
  CHECK(reported(result, " w circuit1: 1   circuit2: 1.03   (delta=2.96%, cutoff=1%)"));
  CHECK(lvs::format_g(1e-6) == "1e-06");
  CHECK(lvs::format_g(0.15) == "0.15");
  CHECK(lvs::format_g(18.1818, 3) == "18.2");
}

// ---------------------------- round-3 and round-4 scenarios (M9 R6)

TEST_CASE("Multiplier kept without an additive property",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // `property res parallel {value critical}`: no add or par property takes
  // M, so the record keeps M=2 and differs from a single resistor.
  lvs::Cell res = fet({def("value", lvs::PropertyType::value, 0.01, rule::kParallelCritical)});
  res.name = "res";
  const Check check{res};
  CHECK(check.run(device("R1", {{{"value", "1k"}, {"M", "2"}}}), device("R1", {{{"value", "1k"}, {"M", "1"}}}))
            .outcome == lvs::PropertyOutcome::mismatch);
  CHECK(check.run(device("R1", {{{"value", "1k"}, {"M", "2"}}}), device("R1", {{{"value", "1k"}, {"M", "2"}}}))
            .outcome == lvs::PropertyOutcome::match);
}

TEST_CASE("Collapse needs every unfolded value to match",
          "[cap:lvs-property-matching][req:Series/parallel network reconciliation]") {
  // `property nfet parallel {w add} {l critical}` with nf also of interest:
  // the two records differ in nf, so they do not collapse into W=2.
  const Check check{fet({def("W", lvs::PropertyType::real, 0.01, rule::kParallelAdd),
                         def("L", lvs::PropertyType::real, 0.01, rule::kParallelCritical),
                         def("nf", lvs::PropertyType::integer, 0.0)})};
  const auto split =
      check.run(device("M1", {{{"W", "1"}, {"L", "0.15"}, {"nf", "1"}}, {{"W", "1"}, {"L", "0.15"}, {"nf", "2"}}}),
                device("M1", {{{"W", "2"}, {"L", "0.15"}, {"nf", "1"}}}));
  CHECK(split.outcome == lvs::PropertyOutcome::mismatch);
  const auto same =
      check.run(device("M1", {{{"W", "1"}, {"L", "0.15"}, {"nf", "1"}}, {{"W", "1"}, {"L", "0.15"}, {"nf", "1"}}}),
                device("M1", {{{"W", "2"}, {"L", "0.15"}, {"nf", "1"}}}));
  CHECK(same.outcome == lvs::PropertyOutcome::match);
}

TEST_CASE("Type mismatch line", "[cap:lvs-property-matching][req:Value types and promotion]") {
  // NG-PROP-08: subcircuit device cdev, v = nosuch*2 against 2.
  lvs::Cell cdev = fet({def("v", lvs::PropertyType::value, 0.01)});
  cdev.name = "cdev";
  const Check check{cdev};
  const auto result = check.run(device("cdev:1", {{{"v", "'nosuch*2'"}}}), device("cdev:1", {{{"v", "2"}}}));
  CHECK(result.outcome == lvs::PropertyOutcome::mismatch);
  CHECK(reported(result, "cdev:1 vs. cdev:1:"));
  CHECK(reported(result, " v circuit1: (unresolved expression)   2  (property type mismatch)"));
}
