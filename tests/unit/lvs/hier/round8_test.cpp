// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs-hierarchy and lvs-reports, M9 round 8 (LVSFLOW): R6-8 (which cells a
// `-noflatten` entry prohibits, read with R6-21), R6-28 (`M` of a
// series-merged device in the structured result) and the linear rule-2 pin
// name pass. Every netlist is Hefesto-authored from the spec.
//
// Owner: LVSHIER.

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/lvs/net/names.hpp"
#include "hier_fixture.hpp"
#include "sanitizers.hpp"

namespace {

using lvs_hier_test::circuit;
using lvs_hier_test::contains;
using lvs_hier_test::log_of;
using lvs_hier_test::run;
namespace lvs = hefesto::lvs;

// ------------------------------------------------------------ R6-8

/// Two subcells that differ between the circuits (`bottom` is the class of
/// one device), `axb` read before `a.b`: the entry `a.b` names `a.b`, and
/// as the pattern `^a.b$` also matches `axb`.
std::string dotted_pair(std::string_view bottom) {
  std::string text;
  for (const std::string name : {"axb", "a.b"}) {
    text += ".subckt " + name + " A Y VDD VSS\nM1 Y A VDD VDD pfet\nM2 Y A VSS VSS " + std::string{bottom} +
            "\n.ends\n";
  }
  return text + ".subckt top A Y Z VDD VSS\nX1 A Y VDD VSS axb\nX2 A Z VDD VSS a.b\n.ends\n";
}

lvs::LvsResult dotted_run(bool compat) {
  lvs::RunOptions options;
  options.netgen_compat = compat;
  options.noflatten = {"a.b"};
  return run(dotted_pair("nfet"), dotted_pair("pfet"), options);
}

TEST_CASE("A no-flatten pattern prohibits only its first match in read order with netgen-compat ON",
          "[cap:lvs-hierarchy][req:Black boxes and flattening prohibitions]") {
  // R6-8 (A), approved 2026-12-01, read with R6-21: `a.b` names a cell, so
  // the run goes on; up front it prohibits only `axb` (the first match in
  // read order), and the per-pair check compares the entry as a plain
  // string, so only the pair `a.b` is black-boxed. `axb` is logged as to be
  // flattened but stays prohibited.
  const auto result = dotted_run(true);
  CHECK_FALSE(result.input_error);
  const auto log = log_of(result);
  CHECK(result.failed_subcells == std::vector<std::string>{"a.b(0)", "a.b(1)"});
  CHECK(contains(log, "  Continuing with black-boxed subcircuits a.b a.b\n"));
  CHECK(contains(log, "  Flattening non-matched subcircuits axb axb\n"));
  CHECK_FALSE(contains(log, "black-boxed subcircuits axb axb"));
}

TEST_CASE("A no-flatten pattern prohibits every matching cell with netgen-compat OFF",
          "[cap:lvs-hierarchy][req:Black boxes and flattening prohibitions]") {
  // R6-8 (A), approved 2026-12-01: OFF prohibits every cell `^a.b$`
  // matches and applies the same pattern at the per-pair check.
  const auto result = dotted_run(false);
  CHECK_FALSE(result.input_error);
  const auto log = log_of(result);
  CHECK(contains(log, "  Continuing with black-boxed subcircuits axb axb\n"));
  CHECK(contains(log, "  Continuing with black-boxed subcircuits a.b a.b\n"));
  CHECK_FALSE(contains(log, "Flattening non-matched subcircuits"));
  CHECK(result.failed_subcells.size() == 4);
}

TEST_CASE("A pattern-only no-flatten entry still ends the run with netgen-compat ON",
          "[cap:lvs-hierarchy][req:Black boxes and flattening prohibitions]") {
  // R6-21 runs before R6-8: `a.?b` names no cell, so ON stops with
  // LVS-HIER-007 while OFF black-boxes both pairs.
  lvs::RunOptions options;
  options.noflatten = {"a.?b"};
  options.netgen_compat = true;
  CHECK(run(dotted_pair("nfet"), dotted_pair("pfet"), options).input_error);
  options.netgen_compat = false;
  const auto off = run(dotted_pair("nfet"), dotted_pair("pfet"), options);
  CHECK_FALSE(off.input_error);
  CHECK(off.failed_subcells.size() == 4);
}

// ------------------------------------------------------------ R6-28

/// `M` reported for circuit 1's device of the first property pair whose
/// key is `M`, or nullopt.
std::optional<std::string> reported_m(const lvs::LvsResult& result) {
  for (const auto& report : result.reports) {
    for (const auto& pair : report.properties) {
      for (const auto& value : pair.values1) {
        if (value.key == "M") {
          return value.value;
        }
      }
    }
  }
  return std::nullopt;
}

// Circuit 1: a parallel pair of 1k resistors in series with a third
// (records {value=1k}, {value=1k}, {_tag=+, value=1k}); circuit 2: one
// resistor with M=4, so the pair has an `M` property error (the text
// report prints `M circuit1: 2   circuit2: 4`).
constexpr std::string_view kSeriesOne = ".subckt top a b\nR1 a m 1k\nR2 a m 1k\nR3 m b 1k\n.ends\n";
constexpr std::string_view kSeriesTwo = ".subckt top a b\nR1 a b 1k M=4\n.ends\n";

/// `one` against `two` with series merging allowed for class `r`.
lvs::LvsResult series_run(std::string_view one, std::string_view two, bool compat) {
  auto first = circuit(one, "one.spice", 0);
  auto second = circuit(two, "two.spice", 1);
  lvs_hier_test::cell(first, "r", 0).flags.series_combinable = true;
  lvs_hier_test::cell(second, "r", 1).flags.series_combinable = true;
  lvs::RunOptions options;
  options.netgen_compat = compat;
  return run(std::move(first), std::move(second), options);
}

TEST_CASE("The merged multiplier of a series chain counts the chain once with netgen-compat OFF",
          "[cap:lvs-reports][req:JSON file]") {
  // R6-28 (C), approved 2026-12-01: OFF sums `M` only over records that
  // do not join their predecessor in series.
  const auto m = reported_m(series_run(kSeriesOne, kSeriesTwo, false));
  REQUIRE(m.has_value());
  CHECK(*m == "2");
  // Two resistors in series against one with M=2: the chain counts once.
  const auto chain = reported_m(series_run(".subckt top a b\nR1 a m 1k\nR2 m b 1k\n.ends\n",
                                           ".subckt top a b\nR1 a b 1k M=2\n.ends\n", false));
  REQUIRE(chain.has_value());
  CHECK(*chain == "1");
}

TEST_CASE("The merged multiplier of a series chain counts the chain once with netgen-compat ON",
          "[cap:lvs-reports][req:JSON file]") {
  // R6-28 (C), ON half: NG-REP-08 (two series 1k against one 3k, `-json`)
  // has netgen list only `value` for the pair and no `M`, while NG-REP-02
  // shows it listing a parallel pair's `M` of 2 against 1, so a series
  // chain counts once. It was 3 (every record summed).
  const auto m = reported_m(series_run(kSeriesOne, kSeriesTwo, true));
  REQUIRE(m.has_value());
  CHECK(*m == "2");
  // Two resistors in series against one with M=2: with R8-3 (A) a record
  // summed against a series chain counts M times in series (row R9-CORE-1,
  // approved 2026-12-02), so 1k M=2 compares as 2000 and the pair has no property error.
  const auto chain = series_run(".subckt top a b\nR1 a m 1k\nR2 m b 1k\n.ends\n",
                                ".subckt top a b\nR1 a b 1k M=2\n.ends\n", true);
  CHECK_FALSE(reported_m(chain).has_value());
}

TEST_CASE("A series pair against one device of another value reports no M in either mode",
          "[cap:lvs-reports][req:JSON file]") {
  // NG-REP-08's shape: netgen's comp.json holds `value` for the pair and no
  // `M` entry (R6-28).
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    const auto result = series_run(".subckt top a b\nR1 a m 1k\nR2 m b 1k\n.ends\n",
                                   ".subckt top a b\nR1 a b 3k\n.ends\n", compat);
    CHECK_FALSE(reported_m(result).has_value());
    bool value_listed = false;
    for (const auto& report : result.reports) {
      for (const auto& pair : report.properties) {
        for (const auto& value : pair.values1) {
          value_listed = value_listed || value.key == "value";
        }
      }
    }
    CHECK(value_listed);
  }
}

TEST_CASE("The merged multiplier is reported for a class that declares no M",
          "[cap:lvs-reports][req:JSON file]") {
  // R8-11 (both modes): `M` is implicit on every class, so
  // the structured result reports the merged count of a resistor, as the
  // text report prints it; it was `(no matching parameter)` because the
  // resistor class declares no `M`. ON: two parallel resistors against one
  // give an `M` error, "2" against "1". OFF reads the pair electrically
  // (R6-3, R8-10: a `value` error, 500 against 1000, and no `M` error), so
  // the OFF side is a series chain in parallel with a resistor against one
  // resistor with M=4, which keeps an `M` error.
  lvs::RunOptions options;
  options.netgen_compat = true;
  const auto m = reported_m(
      run(".subckt top a b\nR1 a b 1k\nR2 a b 1k\n.ends\n", ".subckt top a b\nR1 a b 1k\n.ends\n", options));
  REQUIRE(m.has_value());
  CHECK(*m == "2");
  const auto off = reported_m(series_run(kSeriesOne, kSeriesTwo, false));
  REQUIRE(off.has_value());
  CHECK(*off == "2");
}

// ------------------------------------------------------------ pin names

/// A cell named `name` with one disconnected port per entry of `ports`.
lvs::CellId port_cell(lvs::NetlistDb& db, const std::string& name, const std::vector<std::string>& ports,
                      lvs::FileNumber file) {
  lvs::Cell cell{name, file};
  cell.device_class = lvs::DeviceClass::subcircuit;
  for (const auto& port : ports) {
    const auto net = cell.add_net("n" + std::to_string(cell.nets.size()));
    cell.ports.push_back(lvs::Port{port, net, false});
  }
  return db.add_cell(std::move(cell));
}

/// The pre-round-8 rule 2 (ports1 x ports2) for cells whose ports are all
/// disconnected, as rows: each circuit-1 port with its partner, then the
/// unpaired circuit-2 ports.
std::vector<lvs::PinRow> reference_rows(const std::vector<std::string>& a, const std::vector<std::string>& b,
                                        bool ci, bool twice) {
  const auto proxied = [ci](const std::string& p, const std::string& n) {
    return p.starts_with("proxy") && lvs::names_equal(p.substr(5), n, ci);
  };
  std::vector<bool> used(b.size(), false);
  std::vector<lvs::PinRow> rows;
  for (const auto& n1 : a) {
    std::string partner = "(no matching pin)";
    for (std::size_t j = 0; j < b.size(); ++j) {
      if (!used[j] && (lvs::pin_names_equal(n1, b[j], ci, false) || proxied(n1, b[j]) || proxied(b[j], n1))) {
        used[j] = true;
        // R15-LVS-4: with netgen-compat ON (`twice`) a paired pin shows
        // without its trailing `!`.
        const bool strip = twice && b[j].size() > 1 && b[j].ends_with('!');
        partner = strip ? b[j].substr(0, b[j].size() - 1) : b[j];
        break;
      }
    }
    rows.push_back(lvs::PinRow{n1, partner});
  }
  for (std::size_t j = 0; j < b.size(); ++j) {
    if (!used[j]) {
      rows.push_back(lvs::PinRow{"(no matching pin)", b[j]});
      if (twice) {
        rows.push_back(lvs::PinRow{"(no matching pin)", b[j]});  // R8-4: cells without devices, ON
      }
    }
  }
  return rows;
}

std::vector<std::string> random_names(std::mt19937& rng, std::size_t n) {
  static const std::vector<std::string> bases{"a", "A", "b", "a!", "\\a", "\\a ", "\\A ", "proxya", "PROXYa",
                                              "proxy\\a", "\\proxya", "a[0]", "\\b!", "b ", "\\"};
  std::uniform_int_distribution<std::size_t> pick(0, bases.size() - 1);
  std::vector<std::string> names;
  for (std::size_t k = 0; k < n; ++k) {
    names.push_back(bases[pick(rng)]);
  }
  return names;
}

TEST_CASE("Pin matching by name pairs as the quadratic rule did", "[cap:lvs-hierarchy][req:Pin matching]") {
  // Round-8 hardening: rule 2 goes through a name index. Its pairs must be
  // those of the former scan (first unused circuit-2 port in port order) for
  // escaped names, `!`, `proxy` prefixes and duplicates, in both case modes
  // and both netgen-compat modes.
  std::mt19937 rng{20261201};
  for (int round = 0; round < 200; ++round) {
    const auto a = random_names(rng, 8);
    const auto b = random_names(rng, 8);
    for (const bool ci : {true, false}) {
      for (const bool compat : {true, false}) {
        lvs::NetlistDb db1;
        lvs::NetlistDb db2;
        const auto c1 = port_cell(db1, "c", a, 0);
        const auto c2 = port_cell(db2, "c", b, 1);
        lvs::PinMatchInput input;
        input.case_insensitive = ci;
        input.netgen_compat = compat;
        const auto result = lvs::match_pins(db1, c1, db2, c2, input, {});
        const auto expected = reference_rows(a, b, ci, compat);
        REQUIRE(result.rows.size() == expected.size());
        for (std::size_t k = 0; k < expected.size(); ++k) {
          CHECK(result.rows[k].left == expected[k].left);
          CHECK(result.rows[k].right == expected[k].right);
        }
      }
    }
  }
}

TEST_CASE("Pin matching by name is linear in the port counts", "[cap:lvs-hierarchy][req:Pin matching]") {
  // Round-8 hardening (open item of the round-6 fix pass): 40 000 ports per
  // cell in reverse order, case-folded, took ports1 x ports2 name
  // comparisons (1.6e9); the index makes it linear. Both modes.
  constexpr std::size_t kPorts = 40'000;
  std::vector<std::string> a;
  std::vector<std::string> b;
  for (std::size_t k = 0; k < kPorts; ++k) {
    a.push_back("p" + std::to_string(k));
    b.push_back("P" + std::to_string(kPorts - 1 - k));
  }
  for (const bool compat : {true, false}) {
    lvs::NetlistDb db1;
    lvs::NetlistDb db2;
    const auto c1 = port_cell(db1, "big", a, 0);
    const auto c2 = port_cell(db2, "big", b, 1);
    lvs::PinMatchInput input;
    input.netgen_compat = compat;
    input.forced = true;
    const auto start = std::chrono::steady_clock::now();
    const auto result = lvs::match_pins(db1, c1, db2, c2, input, {});
    const auto elapsed = std::chrono::steady_clock::now() - start;
    CHECK(result.result == 1);
    REQUIRE(result.pins2.size() == kPorts);
    CHECK(result.pins2.front() == "P0");
    CHECK(result.pins2.back() == "P" + std::to_string(kPorts - 1));
    CHECK(elapsed < hefesto::test::kLinearTimeBound);
  }
}

// ------------------------------------------------------------ R4-4 wiring

/// `c` has a zero-valued resistor between its ports a and b in circuit 2
/// only; `c` is not the queue top.
lvs::LvsResult port_short_run(bool compat) {
  const std::string top = ".subckt top a b x\nX1 a b x c\n.ends\n";
  const std::string one = ".subckt c a b x\nM1 a x b b nfet\n.ends\n" + top;
  const std::string two = ".subckt c a b x\nR1 a b 0\nM1 a x b b nfet\n.ends\n" + top;
  lvs::RunOptions options;
  options.netgen_compat = compat;
  return run(one, two, options);
}

TEST_CASE("A run keeps circuit 2's port-to-port zero-valued device with netgen-compat ON",
          "[cap:lvs-device-reduction][req:Zero-valued device removal]") {
  // R4-4 (B), approved 2026-12-01: the run passes its mode to the removal
  // (it applied the circuit-1 rule to both circuits before).
  const auto log = log_of(port_short_run(true));
  CHECK_FALSE(contains(log, "zero-valued device connects port"));
}

TEST_CASE("A run removes circuit 2's port-to-port zero-valued device with netgen-compat OFF",
          "[cap:lvs-device-reduction][req:Zero-valued device removal]") {
  const auto log = log_of(port_short_run(false));
  CHECK(contains(log, "Warning: zero-valued device connects port"));
}


// ------------------------------------------------------------ R8-4

/// Matches a placeholder pair `sub` with ports A B Y against Y C A, as
/// NG-PIN-10's subcell after it is black-boxed, and returns the rows.
std::vector<lvs::PinRow> placeholder_rows(bool compat) {
  lvs::NetlistDb db1;
  lvs::NetlistDb db2;
  const auto c1 = port_cell(db1, "sub", {"A", "B", "Y"}, 0);
  const auto c2 = port_cell(db2, "sub", {"Y", "C", "A"}, 1);
  db1.cells[c1].flags.placeholder = true;
  db2.cells[c2].flags.placeholder = true;
  lvs::PinMatchInput input;
  input.forced = true;
  input.netgen_compat = compat;
  return lvs::match_pins(db1, c1, db2, c2, input, {}).rows;
}

std::size_t rows_with(const std::vector<lvs::PinRow>& rows, std::string_view left, std::string_view right) {
  return static_cast<std::size_t>(std::count_if(rows.begin(), rows.end(), [&](const lvs::PinRow& row) {
    return row.left == left && row.right == right;
  }));
}

TEST_CASE("R8-4: an unpaired circuit-2 pin of a placeholder pair is listed twice with netgen-compat ON",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  const auto rows = placeholder_rows(true);
  CHECK(rows_with(rows, "(no matching pin)", "C") == 2);
  CHECK(rows_with(rows, "B", "(no matching pin)") == 1);
  CHECK(rows_with(rows, "A", "A") == 1);
}

TEST_CASE("R8-4: an unpaired circuit-2 pin of a placeholder pair is listed once with netgen-compat OFF",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  const auto rows = placeholder_rows(false);
  CHECK(rows_with(rows, "(no matching pin)", "C") == 1);
  CHECK(rows_with(rows, "B", "(no matching pin)") == 1);
  CHECK(rows.size() == 4);
}

// ------------------------------------------------------------ R8-13

/// NG-SET-09's shape: defined cells `blk` (p q) and `blk2` (x y) without
/// devices, neither a placeholder, matched by name without `-force` and
/// without a partition.
std::vector<lvs::PinRow> empty_cell_rows(bool compat) {
  lvs::NetlistDb db1;
  lvs::NetlistDb db2;
  const auto c1 = port_cell(db1, "blk", {"p", "q"}, 0);
  const auto c2 = port_cell(db2, "blk2", {"x", "y"}, 1);
  lvs::PinMatchInput input;
  input.netgen_compat = compat;
  return lvs::match_pins(db1, c1, db2, c2, input, {}).rows;
}

TEST_CASE("R8-13: unpaired circuit-2 pins of empty cells matched without a partition are listed twice with "
          "netgen-compat ON",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  const auto rows = empty_cell_rows(true);
  CHECK(rows_with(rows, "(no matching pin)", "x") == 2);
  CHECK(rows_with(rows, "(no matching pin)", "y") == 2);
  CHECK(rows_with(rows, "p", "(no matching pin)") == 1);
  CHECK(rows_with(rows, "q", "(no matching pin)") == 1);
  CHECK(rows.size() == 6);
}

TEST_CASE("R8-13: unpaired circuit-2 pins of empty cells matched without a partition are listed once with "
          "netgen-compat OFF",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  const auto rows = empty_cell_rows(false);
  CHECK(rows_with(rows, "(no matching pin)", "x") == 1);
  CHECK(rows_with(rows, "(no matching pin)", "y") == 1);
  CHECK(rows.size() == 4);
}

TEST_CASE("R9-CORE-2: a cell whose only instance is a subcircuit call lists its unpaired pins once in both modes",
          "[cap:lvs-hierarchy][req:Pin matching]") {
  // M9 R9 fix pass: R8-13 doubles the pins of cells that hold no instance;
  // an unflattened subcircuit call is an instance, as in netgen's counts.
  for (const bool compat : {true, false}) {
    lvs::NetlistDb db1;
    lvs::NetlistDb db2;
    const auto c1 = port_cell(db1, "blk", {"p", "q"}, 0);
    const auto leaf = port_cell(db2, "leaf", {}, 1);
    const auto c2 = port_cell(db2, "blk2", {"x", "y"}, 1);
    db2.cells[c2].instances.push_back(lvs::Instance{leaf, "/x1", {}, {}});
    lvs::PinMatchInput input;
    input.netgen_compat = compat;
    const auto rows = lvs::match_pins(db1, c1, db2, c2, input, {}).rows;
    CHECK(rows_with(rows, "(no matching pin)", "x") == 1);
    CHECK(rows_with(rows, "(no matching pin)", "y") == 1);
  }
}

}  // namespace
