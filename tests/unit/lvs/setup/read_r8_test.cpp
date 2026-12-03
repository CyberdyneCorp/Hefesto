// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs-setup-file, M9 round 8 (user decisions of 2026-12-01): `-current`
// (R4-1), `readnet`/`readlib`/`writenet` during setup (R4-2), the printed
// form of `cells` (R4-3), the file number after a read detected by content
// (R6-14) and the `instanced` count of a placeholder defined later
// (R8-5). Netlists and setup texts are Hefesto-authored
// or the committed NG-READ inputs; nothing of netgen's source was read
// (Q-LVS-30).
//
// Owner: LVSSETUP.

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <set>
#include <sstream>

#include "hefesto/lvs/setup/codes.hpp"
#include "hefesto/platform/file_system.hpp"
#include "setup_fixture.hpp"

namespace {

using setup_test::logged;
using setup_test::logged_error;
using setup_test::Pair;
namespace lvs = hefesto::lvs;

constexpr std::string_view kRoot = "/lvs-setup-root";

/// A pair whose setup reads go through a memory file system behind a
/// sandbox that grants kRoot for reading.
struct Reads {
  Pair pair;
  hefesto::platform::MemoryFileSystem files;

  explicit Reads(std::string_view first = setup_test::kInverter, std::string_view second = {})
      : pair(first, second) {}

  void add(const std::string& name, std::string_view text) {
    REQUIRE(files.write_atomic(std::string{kRoot} + "/" + name, text).ok());
  }

  lvs::SetupContext context(bool compat) {
    auto ctx = pair.context(compat);
    ctx.files = &files;
    ctx.sandbox.read_only_roots.emplace_back(std::string{kRoot});
    return ctx;
  }

  lvs::SetupState ok(std::string_view setup, bool compat, std::size_t read_limit = lvs::kSetupReadLimit) {
    auto ctx = context(compat);
    ctx.read_limit = read_limit;
    auto state = lvs::evaluate_setup(lvs::Source{"setup.tcl", std::string{setup}}, ctx);
    if (!state.ok()) {
      FAIL(state.error().text);
    }
    INFO(setup_test::log_text(state.value()));
    return std::move(state).value();
  }
};

std::string path(std::string_view name) {
  return std::string{kRoot} + "/" + std::string{name};
}

constexpr std::string_view kLibrary = "* lib\n.subckt res a b\nR1 a b 1k\n.ends\n";

// ---------------------------------------------------------------- R4-1

/// Circuit 2 compares `nfet`, a cell other than its file's top `inv`: the
/// old rule (circuit 2's top) and R4-1 (the cell read last) differ.
void current_is_the_cell_read_last(bool compat) {
  Reads reads;
  const auto nfet = reads.pair.two.db.find_cell("nfet", 1);
  REQUIRE(nfet.has_value());
  reads.pair.two.top = *nfet;
  reads.add("lib.spice", kLibrary);
  const auto state =
      reads.ok("ports -current\nputs [readnet " + path("lib.spice") + "]\nports -current\nports {-current r}\n", compat);
  // Before the setup's read: the top cell of circuit 2's file, `inv`.
  CHECK(logged(state, "Cell inv contains 4 ports."));
  CHECK_FALSE(logged(state, "Cell nfet contains 4 ports."));
  // After it: the read's top cell.
  CHECK(logged(state, "2"));
  CHECK(logged(state, "Cell res contains 2 ports."));
  CHECK(logged(state, "Cell r contains 2 ports."));  // `{-current r}`: the netlist read last
  CHECK(state.errors == 0);
}

}  // namespace

TEST_CASE("R4-1: -current is the most recently read cell, netgen-compat ON",
          "[cap:lvs-setup-file][req:Cell reference syntax]") {
  current_is_the_cell_read_last(true);
}

TEST_CASE("R4-1: -current is the most recently read cell, netgen-compat OFF",
          "[cap:lvs-setup-file][req:Cell reference syntax]") {
  current_is_the_cell_read_last(false);
}

// ---------------------------------------------------------------- R4-2

namespace {

void setup_reads_through_the_sandbox(bool compat) {
  // Circuit 2 calls `blk` before any definition: a placeholder.
  Reads reads(setup_test::kInverter, ".subckt inv A Y VDD VSS\nX1 A Y blk\n.ends\n");
  reads.add("lib.spice", kLibrary);
  reads.add("defs.spice", "* defs\n.subckt blk p q\nR1 p q 2k\n.ends\n");
  reads.add("cells.spice", "* cells\n.subckt and2 a b y\n.ends\n");
  REQUIRE(reads.files.write_atomic("/outside/x.spice", kLibrary).ok());
  const auto state = reads.ok("puts [readnet spice " + path("lib.spice") + "]\n" +     // 1
                                  "puts [readnet " + path("lib.spice") + "]\n" +       // 2: read once
                                  "puts [readnet " + path("defs.spice") + " 1]\n" +    // 3: into circuit 2
                                  "puts [readlib spice " + path("cells.spice") + "]\n" +  // 4
                                  "readnet /outside/x.spice\n" +                       // 5: outside the sandbox
                                  "readnet " + path("lib.spice") + " 7\n" +            // 6
                                  "writenet " + path("out.spice") + "\n" +             // 7
                                  "readnet\n",                                         // 8
                              compat);
  CHECK(logged(state, "2"));
  CHECK(logged(state, "1"));
  CHECK(logged(state, "3"));
  // The read into circuit 2's number defines its placeholder.
  CHECK_FALSE(reads.pair.cell(2, "blk").flags.placeholder);
  CHECK(reads.pair.cell(2, "blk").instances.size() == 1);
  CHECK(logged_error(state, "Error setup.tcl:5 (ignoring), ReadNetlist: unable to find file '/outside/x.spice'"));
  CHECK(logged_error(state, "Error setup.tcl:6 (ignoring), File is already loaded as a different file number."));
  CHECK(logged_error(state, "Error setup.tcl:7 (ignoring), writenet: not available while a setup file is evaluated"));
  CHECK(logged_error(state,
                     "Error setup.tcl:8 (ignoring), wrong # args: should be \"readnet [<format>] <file> [<filenum>]\""));
  CHECK(state.errors == 4);
  CHECK_FALSE(reads.files.exists(path("out.spice")));
  // Nothing the setup read outside the compared numbers reaches circuit 1.
  CHECK_FALSE(reads.pair.one.db.find_cell("res", 2).has_value());
}

void read_limit_holds(bool compat) {
  Reads reads;
  reads.add("a.spice", kLibrary);
  reads.add("b.spice", "* b\n.subckt b x\n.ends\n");
  const auto state =
      reads.ok("readnet " + path("a.spice") + "\nreadnet " + path("a.spice") + "\nreadnet " + path("b.spice") + "\n",
               compat, 1);
  CHECK(logged_error(state, "Error setup.tcl:3 (ignoring), the limit of 1 netlist reads per setup evaluation is "
                            "reached"));
  CHECK(state.errors == 1);
  for (const std::size_t bad : {std::size_t{0}, 2 * lvs::kSetupReadLimit + 1}) {
    auto ctx = reads.context(compat);
    ctx.read_limit = bad;
    const auto refused = lvs::evaluate_setup(lvs::Source{"setup.tcl", std::string{"puts x\n"}}, ctx);
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == lvs::setup_codes::kBadContext);
  }
}

}  // namespace

TEST_CASE("R4-2: readnet and readlib read through the sandbox and writenet is refused, netgen-compat ON",
          "[cap:lvs-setup-file][req:Query and output commands available to setup files]") {
  setup_reads_through_the_sandbox(true);
}

TEST_CASE("R4-2: readnet and readlib read through the sandbox and writenet is refused, netgen-compat OFF",
          "[cap:lvs-setup-file][req:Query and output commands available to setup files]") {
  setup_reads_through_the_sandbox(false);
}

TEST_CASE("R4-2: the reads of one setup evaluation are limited, netgen-compat ON",
          "[cap:lvs-setup-file][req:Setup evaluation is bounded and cancellable]") {
  read_limit_holds(true);
}

TEST_CASE("R4-2: the reads of one setup evaluation are limited, netgen-compat OFF",
          "[cap:lvs-setup-file][req:Setup evaluation is bounded and cancellable]") {
  read_limit_holds(false);
}

// ---------------------------------------------------------------- R6-14

namespace {

void setup_read_numbers(bool compat, std::string_view star, std::string_view after) {
  Reads reads;
  reads.add("star", "* star\n.subckt st a b\nR1 a b 1k\n.ends\n");
  reads.add("x.spice", "* x\n.subckt xs a b\n.ends\n");
  const auto state =
      reads.ok("puts \"star [readnet " + path("star") + "]\"\nputs \"x [readnet " + path("x.spice") + "]\"\n", compat);
  CHECK(logged(state, "star " + std::string{star}));
  CHECK(logged(state, "x " + std::string{after}));
}

}  // namespace

TEST_CASE("R6-14: a setup read detected by content skips a file number, netgen-compat ON (NG-READ-01)",
          "[cap:lvs-netlist-input][req:Format selection]") {
  setup_read_numbers(true, "3", "4");
}

TEST_CASE("R6-14: a setup read detected by content takes the next number, netgen-compat OFF",
          "[cap:lvs-netlist-input][req:Format selection]") {
  setup_read_numbers(false, "2", "3");
}

TEST_CASE("R8-1: a failed setup read takes no file number in both modes",
          "[cap:lvs-netlist-input][req:Format selection]") {
  // Row R8-1 (was R8-DECIDE-1): no capture shows a read after a
  // failed one; the next good read takes the number the failed one would
  // have taken.
  for (const bool compat : {true, false}) {
    Reads reads;
    reads.add("x.spice", "* x\n.subckt xs a b\n.ends\n");
    const auto state =
        reads.ok("readnet " + path("missing.spice") + "\nputs \"x [readnet " + path("x.spice") + "]\"\n", compat);
    CHECK(state.errors == 1);
    CHECK(logged(state, "x 2"));
  }
}

TEST_CASE("R8-1: a setup read that fails after content detection takes no file number in both modes",
          "[cap:lvs-netlist-input][req:Format selection]") {
  // R8-1's second failure kind: `blob` has no known suffix and its first
  // character selects no format (`don't know type of file`). With
  // netgen-compat ON a read detected by content skips a number (R6-14);
  // a failed one must not, so the next good read still takes 2.
  for (const bool compat : {true, false}) {
    Reads reads;
    reads.add("blob", "hello\n");
    reads.add("x.spice", "* x\n.subckt xs a b\n.ends\n");
    const auto state =
        reads.ok("readnet " + path("blob") + "\nputs \"x [readnet " + path("x.spice") + "]\"\n", compat);
    CHECK(state.errors == 1);
    CHECK(logged_error(state, "Error setup.tcl:1 (ignoring), ReadNetlist: don't know type of file '" + path("blob") +
                                  "'"));
    CHECK(logged(state, "x 2"));
  }
}

// ---------------------------------------------------------------- R4-3

namespace {

std::string golden_input(std::string_view case_id, std::string_view file) {
  std::ifstream in(std::string{HEFESTO_SOURCE_DIR} + "/tests/golden/LVS/cases/" + std::string{case_id} + "/input/" +
                   std::string{file});
  REQUIRE(in.good());
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

/// A pair whose circuit 1 is the golden input read under its case name.
struct GoldenPair {
  lvs::Circuit one;
  lvs::Circuit two;
  bool read_ok = false;

  GoldenPair(std::string_view case_id, std::string_view file, bool compat) {
    lvs::ReadOptions options;
    options.netgen_compat = compat;
    options.file_number = 0;
    const std::string name = "input/" + std::string{file};
    const auto top = lvs::read_netlist(one.db, lvs::Source{name, golden_input(case_id, file)}, lvs::Format::spice,
                                       options);
    read_ok = top.ok();
    if (read_ok) {
      one.top = top.value();
    }
    Pair::read(two, "other.spice", setup_test::kInverter, 1);
  }

  lvs::SetupState cells(bool compat) {
    lvs::SetupContext ctx;
    ctx.first = &one;
    ctx.second = &two;
    ctx.netgen_compat = compat;
    auto state = lvs::evaluate_setup(lvs::Source{"setup.tcl", std::string{"cells 0\n"}}, ctx);
    REQUIRE(state.ok());
    return std::move(state).value();
  }
};

/// The stdout lines of the setup after its `Reading setup file` header.
std::vector<std::string> printed(const lvs::SetupState& state) {
  std::vector<std::string> lines;
  for (const auto& message : state.log) {
    if (message.stream == lvs::SetupMessage::Stream::out && !message.text.empty() &&
        !message.text.starts_with("Reading setup file")) {
      lines.push_back(message.text);
    }
  }
  return lines;
}

}  // namespace

TEST_CASE("R4-3: cells prints NG-READ-03's header and lines, netgen-compat ON",
          "[cap:lvs-setup-file][req:Query and output commands available to setup files]") {
  GoldenPair golden("NG-READ-03", "lex.spice", true);
  REQUIRE(golden.read_ok);
  // The capture's lines, byte for byte (R8-5: `res2` was called before
  // its definition and netgen counts it instanced 0 times).
  CHECK(printed(golden.cells(true)) == std::vector<std::string>{
                                           "Hash table: 4 of 1000 bins used; 4 cells total (1.00 per bin)",
                                           "Cell: input/lex.spice (instanced 0 times)",
                                           "Cell: top (instanced 0 times)",
                                           "Cell: res2 (instanced 0 times)",
                                       });
}

TEST_CASE("R4-3: cells prints NG-READ-03's header and lines, netgen-compat OFF",
          "[cap:lvs-setup-file][req:Query and output commands available to setup files]") {
  GoldenPair golden("NG-READ-03", "lex.spice", false);
  REQUIRE(golden.read_ok);
  // R8-5 OFF: every instance of `res2` counts.
  CHECK(printed(golden.cells(false)) == std::vector<std::string>{
                                            "Hash table: 4 of 1000 bins used; 4 cells total (1.00 per bin)",
                                            "Cell: input/lex.spice (instanced 0 times)",
                                            "Cell: top (instanced 0 times)",
                                            "Cell: res2 (instanced 1 times)",
                                        });
}

TEST_CASE("R4-3: cells prints NG-READ-07's header and lines as a set, netgen-compat ON",
          "[cap:lvs-setup-file][req:Query and output commands available to setup files]") {
  // netgen prints the `Cell:` lines in hash order; Hefesto in the Q-LVS-2
  // order, so the lines are compared as a set. The read keeps what came
  // before the self-instance (R8-6).
  GoldenPair golden("NG-READ-07", "calls.cdl", true);
  REQUIRE(golden.read_ok);
  const auto lines = printed(golden.cells(true));
  REQUIRE_FALSE(lines.empty());
  CHECK(lines.front() == "Hash table: 6 of 1000 bins used; 6 cells total (1.00 per bin)");
  CHECK(std::set<std::string>(lines.begin() + 1, lines.end()) == std::set<std::string>{
                                                                     "Cell: undef (instanced 1 times)",
                                                                     "Cell: input/calls.cdl (instanced 0 times)",
                                                                     "Cell: top (instanced 0 times)",
                                                                     "Cell: inv (instanced 4 times)",
                                                                     "Cell: self (instanced 0 times)",
                                                                 });
}

TEST_CASE("R4-3: cells prints the empty and the many-cell header in both modes",
          "[cap:lvs-setup-file][req:Query and output commands available to setup files]") {
  for (const bool compat : {true, false}) {
    Pair pair;
    const auto state = pair.ok("cells\ncells -all -circuit1\ncells -top -circuit2\n", compat);
    INFO(setup_test::log_text(state));
    CHECK(logged(state, "Hash table: 8 of 1000 bins used; 8 cells total (1.00 per bin)"));
    CHECK(logged(state, "Hash table: 4 of 1000 bins used; 4 cells total (1.00 per bin)"));
    CHECK(logged(state, "Cell: nfet (instanced 1 times)"));  // -all lists primitives
    CHECK(logged(state, "Cell: schematic.spice (instanced 0 times)"));
  }
  // 1500 cells: every bin is taken once, 1.50 per bin.
  std::string many = "* many\n";
  for (int i = 0; i < 1499; ++i) {
    many += ".subckt c" + std::to_string(i) + " a\n.ends\n";
  }
  Pair big(many, setup_test::kInverter);
  const auto state = big.ok("cells 0\n", true);
  CHECK(logged(state, "Hash table: 1000 of 1000 bins used; 1500 cells total (1.50 per bin)"));
}
