// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 security review (openspec/changes/m9-lvs-simulation task 18.1, design
// D22 "Deck sanitisation"): hostile simulation decks against deck
// preparation (simulation-netlist-preparation "Deck validation and
// sanitisation", "Model library resolution", "Deck limits"). Control
// sections in any spelling, shell and system escapes, `.lib` paths that
// leave the PDK store, environment-variable tricks and include bombs must
// give their SIM-DECK diagnostic, and no prepared deck may carry a control
// section or an escape. Files come from a MemoryFileSystem.
//
// Owner: SECURITY (M9 R10, BETA-EXIT workstream).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/deck/deck.hpp"

namespace {

namespace platform = hefesto::platform;
namespace sim = hefesto::sim;

struct Fixture {
  platform::MemoryFileSystem files;
  sim::DeckContext context;

  Fixture() {
    REQUIRE(files.create_directories("/proj").ok());
    REQUIRE(files.create_directories("/pdk/sky130A/libs.tech/ngspice").ok());
    REQUIRE(files.write_atomic("/pdk/sky130A/libs.tech/ngspice/models.lib", ".lib tt\n.endl tt\n").ok());
    REQUIRE(files.write_atomic("/secret/models.lib", ".lib tt\n.endl tt\n").ok());
    context.files = &files;
    context.base_dir = "/proj";
    context.pdk_store = "/pdk";
    context.project_dir = "/proj";
  }

  void write(const std::string& path, const std::string& text) { REQUIRE(files.write_atomic(path, text).ok()); }

  [[nodiscard]] std::string code(std::vector<std::string> lines, bool allow_control = false) const {
    sim::Testbench tb;
    tb.name = "hostile";
    tb.dut = sim::CircuitSource{sim::CircuitSource::Kind::raw, "", sim::ParasiticMode::none};
    tb.pdk = "sky130A";
    tb.lines = std::move(lines);
    tb.allow_control = allow_control;
    const auto deck = sim::prepare(tb, context);
    return deck.ok() ? std::string{} : deck.error().code;
  }
};

std::vector<std::string> deck(std::vector<std::string> body) {
  std::vector<std::string> lines{"* hostile deck"};
  lines.insert(lines.end(), body.begin(), body.end());
  lines.insert(lines.end(), {"R1 a 0 1k", "V1 a 0 1", ".op", ".end"});
  return lines;
}

}  // namespace

TEST_CASE("Hostile deck: shell and system escapes in a control section are refused in every spelling",
          "[cap:simulation-netlist-preparation][req:Deck validation and sanitisation]") {
  const Fixture f;
  // The commands of Q-SIM-9's list, plus ngspice's other process-starting commands, `set unixcom`
  // and an output redirection outside the job folder (row R10-SEC-5, landed in M9 R11).
  for (const std::string escape : {"shell rm -rf /", "SHELL ls", "  shell ls", "source /etc/passwd", "cd /",
                                   "load /tmp/evil.raw", "write /tmp/escaped.raw v(a)", "wrdata /tmp/x v(a)",
                                   "codemodel /tmp/evil.cm", "osdi /tmp/evil.osdi", "pre_osdi /tmp/e.osdi", "edit",
                                   "aspice deck.cir", "rspice deck.cir", "gnuplot g v(a)", "hardcopy h v(a)",
                                   "set unixcom", "print v(a) > /tmp/x",
                                   // review fix (R11-SEC-1): multi-variable `set`, `setcs`, backquotes,
                                   // aliases and `$` command words
                                   "set foo unixcom", "set a=1 unixcom", "setcs unixcom", "echo `rm -rf ~`",
                                   "alias x shell", "$c ls"}) {
    for (const std::string control : {".control", ".CONTROL", "  .Control"}) {
      INFO(control << " / " << escape);
      CHECK(f.code(deck({control, escape, ".endc"}), true) == "SIM-DECK-004");
      CHECK(f.code(deck({control, escape, ".endc"}), false) == "SIM-DECK-004");
    }
  }
}

TEST_CASE("Hostile deck: an escape hidden in an included file or behind a continuation is refused",
          "[cap:simulation-netlist-preparation][req:Deck validation and sanitisation]") {
  Fixture f;
  f.write("/proj/hook.inc", ".control\nshell curl http://example.invalid\n.endc\n");
  CHECK(f.code(deck({".include hook.inc"}), true) == "SIM-DECK-004");
  f.write("/proj/nested.inc", ".include hook.inc\n");
  CHECK(f.code(deck({".include nested.inc"}), true) == "SIM-DECK-004");
  // A line break inside one deck line could smuggle a second card.
  CHECK(f.code(deck({"* comment\n.control"})) == "SIM-DECK-015");
  CHECK(f.code(deck({"R2 a 0 1k\rshell ls"})) == "SIM-DECK-015");
  CHECK(f.code(deck({std::string{"R2 a 0 1k"} + '\0' + "shell"})) == "SIM-DECK-015");
}

TEST_CASE("Hostile deck: .lib paths that leave the PDK store are refused",
          "[cap:simulation-netlist-preparation][req:Model library resolution]") {
  const Fixture f;
  CHECK(f.code(deck({".lib /secret/models.lib tt"})) == "SIM-DECK-016");
  CHECK(f.code(deck({".lib /pdk/../secret/models.lib tt"})) == "SIM-DECK-016");
  CHECK(f.code(deck({".lib \"/pdk/sky130A/../../secret/models.lib\" tt"})) == "SIM-DECK-016");
  CHECK(f.code(deck({".lib $PDK_ROOT/../secret/models.lib tt"})) == "SIM-DECK-016");
  CHECK(f.code(deck({".lib $PDKPATH/../../secret/models.lib tt"})) == "SIM-DECK-016");
  CHECK(f.code(deck({".lib ../secret/models.lib tt"})) == "SIM-DECK-016");
  // The PDK's own library stays usable.
  CHECK(f.code(deck({".lib $PDK_ROOT/sky130A/libs.tech/ngspice/models.lib tt"})).empty());
}

TEST_CASE("Hostile deck: environment variables other than the PDK ones are refused",
          "[cap:simulation-netlist-preparation][req:Model library resolution]") {
  const Fixture f;
  for (const std::string line : {".include $HOME/.ssh/id_rsa", ".include ${HOME}/x", ".lib $TMPDIR/m.lib tt"}) {
    INFO(line);
    CHECK(f.code(deck({line})) == "SIM-DECK-023");
  }
}

TEST_CASE("Hostile deck: include loops and include bombs stop at the deck limits",
          "[cap:simulation-netlist-preparation][req:Deck limits]") {
  Fixture f;
  f.write("/proj/self.inc", ".include self.inc\n");
  CHECK(f.code(deck({".include self.inc"})) == "SIM-DECK-002");
  // Each file includes the next one twice: 2^20 includes without the count limit.
  for (int i = 0; i < 20; ++i) {
    const std::string next = "b" + std::to_string(i + 1) + ".inc";
    f.write("/proj/b" + std::to_string(i) + ".inc", ".include " + next + "\n.include " + next + "\n");
  }
  f.write("/proj/b20.inc", "* leaf\n");
  const std::string bomb = f.code(deck({".include b0.inc"}));
  CHECK((bomb == "SIM-DECK-014" || bomb == "SIM-DECK-003"));
}
