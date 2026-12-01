// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `layout <cell>` source through the real backend (M9 R5, task 13.4;
// simulation-netlist-preparation "Layout DUT netlist generation",
// "Parasitic modes"): ensure_extracted before netlisting, `extraction:
// reuse`, the netlister's text in the deck, and resistance extraction in
// mode rc. The session is the `extract` tests' (exttest technology, in
// memory).
//
// Owner: SIMDECK.

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>

#include "../../extract/command/run_fixture.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/sim/cmd/testbench_state.hpp"
#include "hefesto/sim/deck/deck.hpp"

namespace sim = hefesto::sim;

using extcmd_test::mag;
using extcmd_test::Session;

namespace {

std::string first_line(const std::string& text) {
  return text.substr(0, text.find('\n'));
}

const std::string kInv = mag("<< metal1 >>\nrect 0 0 10 4\n<< labels >>\nrlabel metal1 2 2 2 2 0 A\nport 1 nsew\n");

sim::Testbench tb_of(const std::string& cell, sim::ParasiticMode mode, bool reuse = false) {
  sim::Testbench tb;
  tb.name = "tb";
  tb.corner = "tt";
  tb.dut = sim::CircuitSource{sim::CircuitSource::Kind::layout, cell, mode};
  tb.lines = {".op"};
  auto extras = std::make_shared<sim::TestbenchExtras>();
  extras->layout.reuse = reuse;
  tb.extras = extras;
  return tb;
}

sim::DeckContext context_of(Session& s, bool compat) {
  sim::DeckContext ctx;
  ctx.files = &s.files();
  ctx.editor = &s.editor;
  ctx.magic_compat = compat;
  return ctx;
}

void edit(Session& s, const std::string& cell) {
  hefesto::db::CellDef& def = *s.editor.cells.find(cell);
  def.flags().no_edit = false;  // the in-memory file is read-only, and DBUpdateStamps skips such a cell
  const auto metal1 = s.editor.technology->find_type("metal1");
  REQUIRE(hefesto::db::paint(def, *s.editor.technology, hefesto::db::Rect{0, 20, 4, 24}, *metal1.id).ok());
  hefesto::db::mark_modified(def);
}

}  // namespace

TEST_CASE("Stale extraction refreshed", "[cap:simulation-netlist-preparation][req:Layout DUT netlist generation]") {
  for (const bool compat : {true, false}) {
    Session s(compat);
    s.load("inv", kInv);
    const auto first = sim::prepare(tb_of("inv", sim::ParasiticMode::none), context_of(s, compat));
    REQUIRE(first.ok());
    REQUIRE(s.exists("inv.ext"));
    CHECK(first.value().dut == "inv");
    const std::string extracted = first_line(s.read("inv.ext"));
    // The cell is edited after extraction: the next preparation re-extracts it.
    s.file("inv.ext", s.read("inv.ext") + "marker\n");
    edit(s, "inv");
    const auto second = sim::prepare(tb_of("inv", sim::ParasiticMode::none), context_of(s, compat));
    REQUIRE(second.ok());
    CHECK_FALSE(s.read("inv.ext").ends_with("marker\n"));
    CHECK(first_line(s.read("inv.ext")) != extracted);
    // No `extract all`: an unchanged cell keeps its file.
    s.file("inv.ext", s.read("inv.ext") + "marker\n");
    REQUIRE(sim::prepare(tb_of("inv", sim::ParasiticMode::none), context_of(s, compat)).ok());
    CHECK(s.read("inv.ext").ends_with("marker\n"));
    CHECK_FALSE(s.exists("inv.spice"));
  }
}

TEST_CASE("With extraction reuse an edited cell is not re-extracted",
          "[cap:simulation-netlist-preparation][req:Layout DUT netlist generation]") {
  Session s;
  s.load("inv", kInv);
  REQUIRE(sim::prepare(tb_of("inv", sim::ParasiticMode::none), context_of(s, true)).ok());
  s.file("inv.ext", s.read("inv.ext") + "marker\n");
  edit(s, "inv");
  const auto reused = sim::prepare(tb_of("inv", sim::ParasiticMode::none, true), context_of(s, true));
  REQUIRE(reused.ok());
  CHECK(s.read("inv.ext").ends_with("marker\n"));
  bool warned = false;
  for (const auto& d : reused.value().diagnostics) {
    warned = warned || (d.code == "SIM-DECK-019" && d.text == "Simulating stale extraction of inv");
  }
  CHECK(warned);
}

TEST_CASE("The deck holds the netlister's DUT subcircuit and its ports",
          "[cap:simulation-netlist-preparation][req:Layout DUT netlist generation]") {
  Session s;
  s.load("inv", kInv);
  sim::Testbench tb = tb_of("inv", sim::ParasiticMode::c);
  tb.bindings = {{"A", "in"}};
  const auto d = sim::prepare(tb, context_of(s, true));
  REQUIRE(d.ok());
  bool subckt = false;
  bool call = false;
  for (const std::string& line : d.value().lines) {
    subckt = subckt || line == ".subckt inv A";
    call = call || line == "Xdut in inv";
  }
  CHECK(subckt);
  CHECK(call);
  // The map's entry for the port: its layout name is the naming rule at the
  // netlister's point, and it maps to the bound testbench node.
  const sim::NetNameEntry* a = d.value().names.find_spice_name("A");
  REQUIRE(a != nullptr);
  CHECK(a->layout_name == "A");
  CHECK(a->sim_name == "in");
  CHECK(d.value().names.find_layout_name("A") == a);
}
