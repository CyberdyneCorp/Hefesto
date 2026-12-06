// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The console texts of a run as the NG-* captures show them (M9 R10, task
// 12.1): the Contents blocks of each compare attempt, the count lines, the
// no-devices line, the echoed flatten and black-box notes, the final result
// written with `log put`, and the `-noflatten` helpers the `lvs` command
// calls before the setup file. Written from the lvs-* specs and the
// committed captures only (LVS implementation team, no netgen reader).
//
// Owner: LVSHIER (tests).

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/lvs/hier/codes.hpp"
#include "hefesto/lvs/hier/run.hpp"
#include "hefesto/lvs/report/report.hpp"
#include "hier_fixture.hpp"

namespace {

namespace lvs = hefesto::lvs;
using lvs_hier_test::circuit;
using lvs_hier_test::contains;
using lvs_hier_test::kInv;
using lvs_hier_test::log_of;
using lvs_hier_test::run;

lvs::RunOptions compat(bool on) {
  lvs::RunOptions options;
  options.netgen_compat = on;
  return options;
}

constexpr std::string_view kInvWithTest = R"(.subckt inv A Y VDD VSS TEST
M1 Y A VDD VDD pmos W=2u L=0.15u
M2 Y A VSS VSS nmos W=1u L=0.15u
.ends
)";

constexpr std::string_view kInv3 = R"(.subckt inv A Y VDD VSS
M1 Y A VDD VDD pmos W=2u L=0.15u
M2 Y A VSS VSS nmos W=1u L=0.15u
M3 n A VSS VSS nmos W=1u L=0.15u
.ends
)";

constexpr std::string_view kInvParallel = R"(.subckt inv A Y VDD VSS
M1 Y A VDD VDD pfet W=2 L=0.15
M2 Y A VSS VSS nfet W=1 L=0.15
M3 Y A VSS VSS nfet W=1 L=0.15
.ends
)";

}  // namespace

TEST_CASE("Console contents block and counts as captured", "[cap:lvs-reports][req:Log and console routing]") {
  for (const bool on : {true, false}) {
    const auto result = run(kInv, kInv, compat(on));
    const auto console = lvs::console_text(result, true);
    CHECK_FALSE(contains(console, "Logging"));  // the command, not the run, writes the log texts
    CHECK(contains(console, "\nContents of circuit 1:  Circuit: 'inv'\nCircuit inv contains 2 device instances.\n"));
    CHECK(contains(console, "  Class: nfet                  instances:   1\n"));
    CHECK(contains(console, "  Class: pfet                  instances:   1\n"));
    CHECK(contains(console, "Circuit contains 4 nets.\n"));
    CHECK(contains(console, "\nCircuit 1 contains 2 devices, Circuit 2 contains 2 devices.\n"
                            "Circuit 1 contains 4 nets,    Circuit 2 contains 4 nets.\n\n"));
    CHECK(contains(console, "\n\n\nFinal result: \nCircuits match uniquely.\n.\n"));
    CHECK(contains(log_of(result), "\nFinal result: Circuits match uniquely.\n.\n"));
  }
}

TEST_CASE("Console counts mark a mismatch and disconnected pins", "[cap:lvs-reports][req:Log and console routing]") {
  const auto result = run(kInvWithTest, kInv3, compat(true));
  const auto console = lvs::console_text(result, true);
  CHECK(contains(console, "Circuit contains 4 nets, and 1 disconnected pin.\n"));
  CHECK(contains(console, "Circuit 1 contains 2 devices, Circuit 2 contains 3 devices. *** MISMATCH ***\n"));
  CHECK_FALSE(contains(log_of(result), "MISMATCH ***"));
  // NG-ALG-02: a reduced pair shows its new contents after an empty line.
  const auto merged = lvs::console_text(run(kInvParallel, kInv, compat(true)), true);
  CHECK(contains(merged, "\nCircuit was modified by parallel/series device merging.\nNew circuit summary:\n\n"
                         "Contents of circuit 1:"));
}

TEST_CASE("A pair with an empty circuit shows only the no-devices line",
          "[cap:lvs-reports][req:Subcircuit summary section]") {
  // NG-HIER-16: circuit 2's `sub` holds no devices; no summary is logged
  // for that pair, and the console shows `Circuit sub contains no devices.`
  // after an empty line (this fails without the M9 R10 fix: the summary was
  // written unless both circuits were empty).
  const std::string a = ".subckt sub a b\nR1 a b 1k\nR2 a b 2k\n.ends\n.subckt top a b\nX1 a b sub\nR1 a b 5k\n.ends\n";
  const std::string b = ".subckt sub a b\n.ends\n.subckt top a b\nX1 a b sub\nR1 a b 5k\n.ends\n";
  for (const bool on : {true, false}) {
    const auto result = run(a, b, compat(on));
    const auto log = log_of(result);
    CHECK(log.find("Subcircuit summary:") == log.rfind("Subcircuit summary:"));  // the top pair's only
    const auto console = lvs::console_text(result, true);
    CHECK(contains(console, "\n\nCircuit sub contains no devices.\n"));
    CHECK_FALSE(contains(console, "Circuit was modified by parallel/series device merging."));
  }
}

TEST_CASE("Flatten and black-box notes are echoed to the console", "[cap:lvs-reports][req:Log and console routing]") {
  // NG-HIER-12: a mismatched subcell pair is flattened; the note is logged
  // and shown, then the console names the files.
  const std::string a = std::string{kInv} + ".subckt top A Y VDD VSS\nX1 A Y VDD VSS inv\n.ends\n";
  const std::string b = std::string{kInv3} + ".subckt top A Y VDD VSS\nX1 A Y VDD VSS inv\n.ends\n";
  const auto result = run(a, b, compat(true));
  const auto console = lvs::console_text(result, true);
  CHECK(contains(console, "  Flattening non-matched subcircuits inv inv\n\nFlattening instances of inv in file one.spice\n"
                          "Flattening instances of inv in file two.spice\n"));
  CHECK(contains(log_of(result), "  Flattening non-matched subcircuits inv inv\n"));
  CHECK_FALSE(contains(log_of(result), "Flattening instances of inv in file"));
}

TEST_CASE("noflatten hits and the lookup error per mode",
          "[cap:lvs-hierarchy][req:Black boxes and flattening prohibitions]") {
  const std::string a = std::string{kInv} + ".subckt top A Y VDD VSS\nX1 A Y VDD VSS inv\n.ends\n";
  const auto one = circuit(a, "a.spice", 0);
  const auto two = circuit(a, "b.spice", 1);
  for (const bool on : {true, false}) {
    auto options = compat(on);
    options.noflatten = {"inv"};
    CHECK_FALSE(lvs::noflatten_lookup_error(one.db, two.db, options).has_value());
    const auto hits = lvs::noflatten_hits(one.db, two.db, options);
    REQUIRE(hits.size() == 2);
    CHECK(hits[0] == lvs::NoFlattenHit{1, "inv", "a.spice"});
    CHECK(hits[1] == lvs::NoFlattenHit{2, "inv", "b.spice"});
    options.noflatten = {"in.*"};
    const auto error = lvs::noflatten_lookup_error(one.db, two.db, options);
    CHECK(error.has_value() == on);  // R6-21: ON ends lvs, OFF prohibits by pattern
    if (error) {
      CHECK(error->code == lvs::hier_codes::kNoSuchCell);
    }
    CHECK(lvs::noflatten_hits(one.db, two.db, options).size() == 2U);  // inv in each netlist
  }
}

TEST_CASE("run_lvs_in_place leaves the reduced databases with the caller",
          "[cap:lvs-hierarchy][req:lvs per-pair flow]") {
  auto one = circuit(kInvParallel, "a.spice", 0);
  auto two = circuit(kInv, "b.spice", 1);
  lvs::NullProgress progress;
  const auto result = lvs::run_lvs_in_place(one, two, {}, compat(true), progress);
  CHECK_FALSE(result.input_error);
  REQUIRE(one.top);
  CHECK(one.db.cells[*one.top].instances.size() == 2);  // M2 and M3 merged by the run
}
