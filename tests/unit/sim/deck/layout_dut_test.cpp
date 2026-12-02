// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `layout <cell>` source with a hand-built netlist (M9 R5, task 13.4;
// capability simulation-netlist-preparation "Layout DUT netlist
// generation", "Parasitic modes", "Net name map", "Case-collision
// handling", "sg13g2 mismatch flag on extracted devices", "Deck limits").
// The backend is a fake: it records the request and returns the text and
// nets a netlister's map would give; its naming function names a node from
// its point, never from the netlist's string (design D4).
//
// Owner: SIMDECK.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/cmd/testbench_state.hpp"
#include "hefesto/sim/deck/deck.hpp"
#include "sanitizers.hpp"
#include "sim/deck/layout_dut.hpp"

namespace sim = hefesto::sim;
namespace deck = hefesto::sim::deck;
namespace spice = hefesto::netlist::spice;
namespace db = hefesto::db;

namespace {

/// A fake netlister and naming function: names are looked up by point.
struct Fake {
  std::string text;
  std::vector<deck::DutNet> nets;
  std::map<std::pair<int, int>, std::string> names;  // local point -> node name
  std::vector<deck::LayoutRequest> requests;
  std::vector<deck::DutResistor> resistors;            // M9 R7: the netlister's overlay resistors
  std::vector<deck::NodeHint> hints;                   // M9 R7: the hint of each naming call
  /// M9 R7: names that answer only with this hint type (a point with two
  /// paints: the well without a type, the net with it).
  std::map<std::pair<int, int>, std::pair<std::string, std::string>> typed;  // point -> (type, name)

  deck::LayoutBackend backend() {
    deck::LayoutBackend b;
    b.netlist = [this](const deck::LayoutRequest& r) -> hefesto::diag::Outcome<deck::DutNetlist> {
      requests.push_back(r);
      return deck::DutNetlist{text, nets, {}, resistors};
    };
    b.layout_name = [this](std::string_view, const sim::LayoutPoint& p,
                           const deck::NodeHint& hint) -> hefesto::diag::Outcome<std::string> {
      hints.push_back(hint);
      const std::pair<int, int> at{static_cast<int>(p.point.x), static_cast<int>(p.point.y)};
      if (const auto t = typed.find(at); t != typed.end() && t->second.first == hint.type) {
        return t->second.second;
      }
      const auto hit = names.find(at);
      if (hit == names.end()) {
        return hefesto::diag::make("SIM-PROBE-002", "no node here");
      }
      std::string prefix;
      for (const std::string& use : p.use_path) {
        prefix += use + "/";
      }
      return prefix + hit->second;
    };
    return b;
  }

  void net(const std::string& section, const std::string& name, int x, int y, std::string layout = {}) {
    nets.push_back(deck::DutNet{section, name, sim::LayoutPoint{{}, db::Point{x, y}}, {}});
    names[{x, y}] = layout.empty() ? name : layout;
  }
};

sim::Testbench layout_tb(const std::string& cell, sim::ParasiticMode mode = sim::ParasiticMode::c) {
  sim::Testbench tb;
  tb.name = "tb";
  tb.corner = "tt";
  tb.dut = sim::CircuitSource{sim::CircuitSource::Kind::layout, cell, mode};
  tb.lines = {".tran 1n 10n"};
  return tb;
}

sim::DeckContext context() {
  sim::DeckContext c;
  return c;
}

bool has_line(const std::vector<std::string>& lines, const std::string& line) {
  return std::find(lines.begin(), lines.end(), line) != lines.end();
}

std::size_t count_code(const std::vector<hefesto::diag::Diagnostic>& ds, const std::string& code) {
  return static_cast<std::size_t>(
      std::count_if(ds.begin(), ds.end(), [&](const hefesto::diag::Diagnostic& d) { return d.code == code; }));
}

const sim::NetNameEntry* by_spice(const sim::PreparedDeck& d, const std::string& name) {
  return d.names.find_spice_name(name);
}

}  // namespace

TEST_CASE("Renamed node keeps its layout name",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  for (const bool compat : {true, false}) {
    Fake f;
    f.text = "* NGSPICE file created from top.ext - technology: t\n\n.subckt top A VSS\n"
             "M0 OUT A VSS VSS nfet w=1 l=1\nM1 out OUT VSS VSS nfet w=1 l=1\n.ends\n";
    f.net("top", "A", 1, 1);
    f.net("top", "VSS", 2, 2);
    f.net("top", "OUT", 10, 10);
    f.net("top", "out", 20, 20);
    sim::Testbench tb = layout_tb("top");
    tb.bindings = {{"A", "in"}, {"VSS", "0"}};
    sim::DeckContext ctx = context();
    ctx.magic_compat = compat;
    const auto d = deck::prepare_layout(tb, ctx, f.backend());
    REQUIRE(d.ok());
    const sim::NetNameEntry* renamed = by_spice(d.value(), "out__c1");
    REQUIRE(renamed != nullptr);
    CHECK(renamed->layout_name == "out");
    CHECK(renamed->point.point == db::Point{20, 20});
    CHECK(renamed->sim_name == "xdut.out__c1");
    const sim::NetNameEntry* first = by_spice(d.value(), "OUT");
    REQUIRE(first != nullptr);
    CHECK(first->layout_name == "OUT");
    CHECK(d.value().names.find_layout_name("out") == renamed);
    CHECK(has_line(d.value().lines, "M1 out__c1 OUT VSS VSS nfet w=1 l=1"));
    CHECK(count_code(d.value().diagnostics, "SIM-DECK-018") == 1);
    CHECK(d.value().diagnostics.front().text == "Renamed node out to out__c1 (case collision)");
    CHECK(d.value().dut == "top");
    CHECK(f.requests.at(0).magic_compat == compat);
  }
}

TEST_CASE("The layout name comes from the naming function at the entry's point, not from the netlist",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Fake f;
  f.text = ".subckt top A\nM0 top_5_7# A A A nfet\n.ends\n";
  f.net("top", "A", 1, 1);
  f.net("top", "top_5_7#", 5, 7, "@=g5,7");
  const auto d = deck::prepare_layout(layout_tb("top"), context(), f.backend());
  REQUIRE(d.ok());
  const sim::NetNameEntry* e = by_spice(d.value(), "top_5_7#");
  REQUIRE(e != nullptr);
  CHECK(e->layout_name == "@=g5,7");
  CHECK(e->sim_name == "xdut.top_5_7#");
}

TEST_CASE("Port nets map to the testbench node they are bound to",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Fake f;
  f.text = ".subckt inv A Y VPWR\nM0 Y A VPWR VPWR pfet\n.ends\n";
  f.net("inv", "A", 1, 1);
  f.net("inv", "Y", 2, 2);
  f.net("", "VPWR", 3, 3);  // a top-level section entry is read as the DUT's
  sim::Testbench tb = layout_tb("inv");
  tb.bindings = {{"A", "in"}, {"VPWR", "Vdd"}};
  const auto d = deck::prepare_layout(tb, context(), f.backend());
  REQUIRE(d.ok());
  CHECK(by_spice(d.value(), "A")->sim_name == "in");
  CHECK(by_spice(d.value(), "VPWR")->sim_name == "vdd");
  CHECK(by_spice(d.value(), "Y")->sim_name == "nc_y");
  CHECK(has_line(d.value().lines, "Xdut in nc_Y Vdd inv"));
  CHECK(has_line(d.value().lines, "Rnc_Y nc_Y 0 1e+12"));
}

TEST_CASE("Internal node of a subcell",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Fake f;
  f.text = ".subckt inv in out VSS\nM0 out in mid VSS nfet\nM1 mid in VSS VSS nfet\n.ends\n\n"
           ".subckt buf A Y VSS\nXinv_0 A Y VSS inv\nXinv_1 Y Z VSS inv\n.ends\n";
  f.net("inv", "in", 30, 30);
  f.net("inv", "out", 31, 31);
  f.net("inv", "VSS", 32, 32);
  f.net("inv", "mid", 5, 5);
  f.net("buf", "A", 1, 1);
  f.net("buf", "Y", 2, 2);
  f.net("buf", "Z", 3, 3);
  f.net("buf", "VSS", 4, 4);
  const auto d = deck::prepare_layout(layout_tb("buf"), context(), f.backend());
  REQUIRE(d.ok());
  const sim::NetNameEntry* mid = d.value().names.find_layout_name("inv_0/mid");
  REQUIRE(mid != nullptr);
  CHECK(mid->sim_name == "xdut.xinv_0.mid");
  CHECK(mid->point.use_path == std::vector<std::string>{"inv_0"});
  CHECK(d.value().names.find_layout_name("inv_1/mid")->sim_name == "xdut.xinv_1.mid");
  CHECK(by_spice(d.value(), "Z")->sim_name == "xdut.z");
  // The ports of an instance are its parent's nodes, not nodes of their own.
  CHECK(d.value().names.find_layout_name("inv_0/in") == nullptr);
  CHECK(d.value().names.entries().size() == 6);  // A Y Z VSS + two mid
}

// Decision R5-2 (d), approved 2026-12-01: a `.global` net has one entry,
// named by the global, however many instances write it.
TEST_CASE("Global net", "[cap:simulation-netlist-preparation][req:Net name map]") {
  Fake f;
  f.text = ".global VDD\n.subckt inv in out\nM0 out in VDD VDD pfet\n.ends\n\n"
           ".subckt buf A Y\nXinv_0 A Y inv\nXinv_1 Y Z inv\n.ends\n";
  f.net("inv", "in", 30, 30);
  f.net("inv", "out", 31, 31);
  f.net("inv", "VDD", 9, 9);
  f.net("buf", "A", 1, 1);
  f.net("buf", "Y", 2, 2);
  f.net("buf", "Z", 3, 3);
  const auto d = deck::prepare_layout(layout_tb("buf"), context(), f.backend());
  REQUIRE(d.ok());
  const auto entries = d.value().names.entries();
  const auto vdd = std::count_if(entries.begin(), entries.end(),
                                 [](const sim::NetNameEntry& e) { return e.spice_name == "VDD"; });
  CHECK(vdd == 1);
  CHECK(by_spice(d.value(), "VDD")->sim_name == "vdd");
}

TEST_CASE("Nets A and a", "[cap:simulation-netlist-preparation][req:Case-collision handling]") {
  for (const bool compat : {true, false}) {
    Fake f;
    f.text = ".subckt top P\nR0 A P 1k\nR1 a P 1k\nR2 a A 2k\n.ends\n";
    f.net("top", "P", 1, 1);
    f.net("top", "A", 2, 2);
    f.net("top", "a", 3, 3);
    sim::DeckContext ctx = context();
    ctx.magic_compat = compat;
    const auto d = deck::prepare_layout(layout_tb("top"), ctx, f.backend());
    REQUIRE(d.ok());
    CHECK(has_line(d.value().lines, "R1 a__c1 P 1k"));
    CHECK(has_line(d.value().lines, "R2 a__c1 A 2k"));
    CHECK(d.value().names.find_layout_name("a")->sim_name == "xdut.a__c1");
    CHECK(d.value().names.find_layout_name("A")->sim_name == "xdut.a");
    CHECK(count_code(d.value().diagnostics, "SIM-DECK-018") == 1);
  }
}

TEST_CASE("Instance names that differ only in case are renamed, in their own namespace",
          "[cap:simulation-netlist-preparation][req:Case-collision handling]") {
  std::vector<std::string> lines = {".subckt top a", "M0 a a a a n", "m0 a a a a n", "R0 m0 a 1", ".ends"};
  const auto renames = deck::rename_case_collisions(lines);
  REQUIRE(renames.size() == 1);
  CHECK(renames[0].instance);
  CHECK(renames[0].to == "m0__c1");
  CHECK(lines[2] == "m0__c1 a a a a n");
  CHECK(lines[3] == "R0 m0 a 1");  // node m0 does not collide with instance M0
}

TEST_CASE("A collision rename skips a name already in use and works per subcircuit",
          "[cap:simulation-netlist-preparation][req:Case-collision handling]") {
  std::vector<std::string> lines = {".subckt s1 x", "R0 N x 1", "R1 n x 1", "R2 n__c1 x 1", ".ends",
                                    ".subckt s2 y", "R0 n y 1", ".ends"};
  const auto renames = deck::rename_case_collisions(lines);
  REQUIRE(renames.size() == 1);
  CHECK(renames[0].to == "n__c2");
  CHECK(renames[0].scope == "s1");
  CHECK(lines[2] == "R1 n__c2 x 1");
  CHECK(lines[6] == "R0 n y 1");
}

TEST_CASE("A renamed card with continuation lines is written as one line",
          "[cap:simulation-netlist-preparation][req:Case-collision handling]") {
  std::vector<std::string> lines = {".subckt t q Q", "R0 q Q", "+ 1k", ".ends"};
  (void)deck::rename_case_collisions(lines);
  CHECK(lines == std::vector<std::string>{".subckt t q Q__c1", "R0 q Q__c1 1k", ".ends"});
}

TEST_CASE("Parasitic modes set the netlister for the run only",
          "[cap:simulation-netlist-preparation][req:Parasitic modes]") {
  spice::SpiceSettings user;
  user.format = hefesto::extflat::SpiceDialect::hspice;
  user.cthresh = 7.0;
  const spice::SpiceSettings none = deck::simulation_settings(user, sim::ParasiticMode::none, 3.0);
  CHECK(none.cthresh == std::numeric_limits<double>::infinity());
  CHECK_FALSE(none.extresist);
  const spice::SpiceSettings c = deck::simulation_settings(user, sim::ParasiticMode::c, std::nullopt);
  CHECK(c.cthresh == 0.0);
  CHECK_FALSE(c.extresist);
  CHECK(deck::simulation_settings(user, sim::ParasiticMode::c, 0.5).cthresh == 0.5);
  const spice::SpiceSettings rc = deck::simulation_settings(user, sim::ParasiticMode::rc, 0.5);
  CHECK(rc.cthresh == 0.5);
  CHECK(rc.extresist);
  for (const spice::SpiceSettings& s : {none, c, rc}) {
    CHECK(s.format == hefesto::extflat::SpiceDialect::ngspice);
    CHECK(s.hierarchy);
    CHECK(s.subckt_top == spice::TopSubckt::on);
    CHECK(s.subckt_descend);
    CHECK_FALSE(s.scale);
    CHECK_FALSE(s.renumber);
    CHECK(s.global);
    CHECK_FALSE(s.blackbox);
    CHECK(s.merge == spice::MergeMode::none);
    CHECK(s.shorts == spice::ShortMode::resistor);
  }
}

TEST_CASE("User settings preserved", "[cap:simulation-netlist-preparation][req:Layout DUT netlist generation]") {
  hefesto::editor::EditorState editor;
  editor.netlist.spice.format = hefesto::extflat::SpiceDialect::hspice;
  const spice::SpiceSettings before = editor.netlist.spice;
  Fake f;
  f.text = ".subckt top A\n.ends\n";
  sim::Testbench tb = layout_tb("top", sim::ParasiticMode::rc);
  auto extras = std::make_shared<sim::TestbenchExtras>();
  extras->layout.cthresh = 0.25;
  tb.extras = extras;
  sim::DeckContext ctx = context();
  ctx.editor = &editor;
  REQUIRE(deck::prepare_layout(tb, ctx, f.backend()).ok());
  CHECK(editor.netlist.spice == before);
  REQUIRE(f.requests.size() == 1);
  CHECK(f.requests[0].settings.format == hefesto::extflat::SpiceDialect::ngspice);
  CHECK(f.requests[0].settings.cthresh == 0.25);
  CHECK(f.requests[0].settings.extresist);
  CHECK(f.requests[0].mode == sim::ParasiticMode::rc);
  CHECK_FALSE(f.requests[0].reuse);
}

TEST_CASE("Mode rc maps each rnode to its parent net's layout name",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Fake f;
  f.text = ".subckt top a b\nR0 a.t0 a.n0 2.0005\nR1 a.n0 b 1.0\nM0 b a.t0 b b n\n.ends\n";
  f.net("top", "a", 1, 1);
  f.net("top", "b", 2, 2);
  const auto rc = deck::prepare_layout(layout_tb("top", sim::ParasiticMode::rc), context(), f.backend());
  REQUIRE(rc.ok());
  const auto entries = rc.value().names.entries();
  const auto rnodes = std::count_if(entries.begin(), entries.end(), [](const sim::NetNameEntry& e) {
    return !e.rnode.empty();
  });
  CHECK(rnodes == 2);
  for (const sim::NetNameEntry& e : entries) {
    if (!e.rnode.empty()) {
      CHECK(e.layout_name == "a");
      CHECK(e.point.point == db::Point{1, 1});
      CHECK(e.sim_name == "xdut." + e.rnode);
    }
  }
  CHECK(has_line(rc.value().lines, "R0 a.t0 a.n0 2.0005"));
  const auto c = deck::prepare_layout(layout_tb("top", sim::ParasiticMode::c), context(), f.backend());
  REQUIRE(c.ok());
  CHECK(c.value().names.entries().size() == 2);
}

// Fix pass (review of PR #155): collecting the `<net>.<suffix>` nodes and
// finding a net's were quadratic (a linear search per node word, and a
// scan of every dotted word per net), so preparing a resistance-extracted
// DUT with many rnodes took minutes (4000 nets of 20 rnodes: 94 s in a
// debug build, 2.8 s after the fix). Half of that must take seconds.
TEST_CASE("Mode rc maps many rnodes without a quadratic search",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  constexpr int kNets = 2000;
  constexpr int kPerNet = 20;
  Fake f;
  std::string text = ".subckt top\n";
  for (int n = 0; n < kNets; ++n) {
    const std::string net = "n" + std::to_string(n);
    f.net("top", net, n, 0);
    for (int k = 0; k < kPerNet; ++k) {
      text += "R" + std::to_string(n) + "_" + std::to_string(k) + " " + net + ".t" + std::to_string(k) + " " + net +
              ".t" + std::to_string(k + 1) + " 1\n";
    }
  }
  f.text = text + ".ends\n";
  // M9 R7: a wall-clock bound, so not under ThreadSanitizer (10.1 s on
  // linux-tsan) and wider under AddressSanitizer.
  HEFESTO_SKIP_UNDER_TSAN();
  const auto start = std::chrono::steady_clock::now();
  const auto rc = deck::prepare_layout(layout_tb("top", sim::ParasiticMode::rc), context(), f.backend());
  const auto elapsed = std::chrono::steady_clock::now() - start;
  REQUIRE(rc.ok());
  CHECK(rc.value().names.entries().size() == static_cast<std::size_t>(kNets * (kPerNet + 2)));
  const sim::NetNameEntry* last = by_spice(rc.value(), "n1999.t20");
  REQUIRE(last != nullptr);
  CHECK(last->layout_name == "n1999");
  CHECK(elapsed < hefesto::test::kLinearTimeBound);
}

// M9 R7 (SIMLAYOUT), bug found by M10 3D PR #160: the netlister lists every
// rnode as a net of its own, so when extresist killed the parent net the
// rnodes were mapped as nets (no `rnode` name). A net `<parent>.<suffix>`
// that ends a `.res.ext` resistor is an rnode of `<parent>`.
TEST_CASE("Rnodes the netlister lists as nets are rnode entries of their killed net",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Fake f;
  f.text = ".subckt top b\nR0 a.t0 a.t1 2.0005\nR1 a.t1 b 1.0\nM0 b a.t0 b b n\n.ends\n";
  f.net("top", "a.t0", 1, 1, "a");
  f.net("top", "a.t1", 5, 1, "a");
  f.net("top", "b", 9, 9);
  f.resistors = {deck::DutResistor{"top", "R0", "a.t0", "a.t1"}, deck::DutResistor{"top", "R1", "a.t1", "b"}};
  const auto rc = deck::prepare_layout(layout_tb("top", sim::ParasiticMode::rc), context(), f.backend());
  REQUIRE(rc.ok());
  for (const std::string name : {"a.t0", "a.t1"}) {
    const sim::NetNameEntry* e = by_spice(rc.value(), name);
    REQUIRE(e != nullptr);
    CHECK(e->rnode == name);
    CHECK(e->layout_name == "a");
    CHECK(e->sim_name == "xdut." + name);
  }
  CHECK(by_spice(rc.value(), "a.t1")->point.point == db::Point{5, 1});  // its own point
  CHECK(by_spice(rc.value(), "b")->rnode.empty());
  // One naming call for the group, checking the next rnode's point.
  const auto named = std::count_if(f.hints.begin(), f.hints.end(),
                                   [](const deck::NodeHint& h) { return !h.also_on.empty(); });
  CHECK(named == 1);
  // In mode c the same nets are plain nets.
  const auto c = deck::prepare_layout(layout_tb("top", sim::ParasiticMode::c), context(), f.backend());
  REQUIRE(c.ok());
  CHECK(by_spice(c.value(), "a.t0")->rnode.empty());
}

// M9 R7 fix pass: Magic keeps a split net's own name for one node of its
// network (resis/ResRex.c), so a labelled net `bus.1` ends a resistor
// itself. Only `extresist`'s suffixes `.t<n>`, `.n<n>`, `.r<n>` make an
// rnode; `bus.1` stays a net, and `bus.1.t0` is its rnode.
TEST_CASE("A labelled net with a dot that ends a resistor is a net, not an rnode",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Fake f;
  f.text = ".subckt top bus.1 b\nR0 bus.1 bus.1.t0 2\nR1 bus.1.t0 b 1\n.ends\n";
  f.net("top", "bus", 7, 7);
  f.net("top", "bus.1", 1, 1);
  f.net("top", "bus.1.t0", 5, 1, "bus.1");
  f.net("top", "b", 9, 9);
  f.resistors = {deck::DutResistor{"top", "R0", "bus.1", "bus.1.t0"},
                 deck::DutResistor{"top", "R1", "bus.1.t0", "b"}};
  const auto rc = deck::prepare_layout(layout_tb("top", sim::ParasiticMode::rc), context(), f.backend());
  REQUIRE(rc.ok());
  const sim::NetNameEntry* own = by_spice(rc.value(), "bus.1");
  REQUIRE(own != nullptr);
  CHECK(own->rnode.empty());
  CHECK(own->layout_name == "bus.1");
  CHECK(own->point.point == db::Point{1, 1});
  const sim::NetNameEntry* rnode = by_spice(rc.value(), "bus.1.t0");
  REQUIRE(rnode != nullptr);
  CHECK(rnode->rnode == "bus.1.t0");
  CHECK(rnode->layout_name == "bus.1");
  const sim::NetNameEntry* bus = by_spice(rc.value(), "bus");
  REQUIRE(bus != nullptr);
  CHECK(bus->layout_name == "bus");
}

// M9 R7 (SIMLAYOUT), bug found by M10 3D PR #160: a point with two paints
// (a diffusion inside a well) was named on the first plane's, the well. The
// naming call gets the netlister map's layer of the net, and the rnodes of
// a killed net get the points of the next rnodes, which the well misses.
TEST_CASE("A net is named on its layer from the netlister's map",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Fake f;
  f.text = ".subckt top VDD\nR0 a.t0 a.t1 1\n.ends\n";
  f.net("top", "VDD", 1, 1, "well_n0_0#");
  f.nets.back().type = "metal1";
  f.typed[{1, 1}] = {"metal1", "VDD"};
  f.net("top", "a.t0", 3, 3, "well_n0_0#");
  f.net("top", "a.t1", 7, 3, "a");
  f.resistors = {deck::DutResistor{"top", "R0", "a.t0", "a.t1"}};
  const auto rc = deck::prepare_layout(layout_tb("top", sim::ParasiticMode::rc), context(), f.backend());
  REQUIRE(rc.ok());
  CHECK(by_spice(rc.value(), "VDD")->layout_name == "VDD");
  REQUIRE_FALSE(f.hints.empty());
  CHECK(f.hints.front().type == "metal1");
  const auto group = std::find_if(f.hints.begin(), f.hints.end(), [](const deck::NodeHint& h) {
    return h.also_on.size() == 1 && h.also_on.front().point == db::Point{7, 3};
  });
  CHECK(group != f.hints.end());
}

// M9 R7 (SIMLAYOUT): the map carries the segment geometry of the DUT's
// `.res.ext` resistors from the backend, one call per parent net, by the
// card name the deck writes; resistors inside subcircuits and mode c get
// none.
TEST_CASE("The map carries the segment geometry of the DUT's extresist resistors",
          "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]") {
  Fake f;
  f.text = ".subckt top b\nR0 a.t0 a.t1 2\nR1 a.t1 b 1\n.ends\n";
  f.net("top", "a.t0", 1, 1, "a");
  f.net("top", "a.t1", 5, 1, "a");
  f.net("top", "b", 9, 1);
  f.resistors = {deck::DutResistor{"top", "R0", "a.t0", "a.t1"}, deck::DutResistor{"top", "R1", "a.t1", "b"}};
  int calls = 0;
  deck::LayoutBackend backend = f.backend();
  backend.segments = [&calls](std::string_view, const sim::LayoutPoint&, const deck::NodeHint&,
                              const std::vector<sim::SegmentEnds>& ends)
      -> hefesto::diag::Outcome<std::vector<sim::SegmentSize>> {
    ++calls;
    std::vector<sim::SegmentSize> out;
    for (const sim::SegmentEnds& e : ends) {
      out.push_back(sim::SegmentSize{static_cast<double>(e.b.point.x - e.a.point.x), 0.5});
    }
    return out;
  };
  const auto rc = deck::prepare_layout(layout_tb("top", sim::ParasiticMode::rc), context(), backend);
  REQUIRE(rc.ok());
  CHECK(calls == 1);  // both resistors' first node is on `a`
  const sim::ResistorSegment* r0 = rc.value().names.find_segment("R0");
  REQUIRE(r0 != nullptr);
  CHECK(r0->width_um == 4.0);
  CHECK(r0->thickness_um == 0.5);
  REQUIRE(rc.value().names.find_segment("R1") != nullptr);
  CHECK(rc.value().names.find_segment("R1")->width_um == 4.0);
  const auto c = deck::prepare_layout(layout_tb("top", sim::ParasiticMode::c), context(), backend);
  REQUIRE(c.ok());
  CHECK(c.value().names.segments().empty());
}

TEST_CASE("Mismatch on an extracted sg13g2 pair",
          "[cap:simulation-netlist-preparation][req:sg13g2 mismatch flag on extracted devices]") {
  Fake f;
  f.text = ".subckt pair d1 d2 g1 g2 s b\nXM0 d1 g1 s b sg13_lv_nmos w=1u l=0.13u\n"
           "XM1 d2 g2 s b sg13_lv_nmos w=1u l=0.13u\nXM2 d2 g2 s b sg13_hv_pmos w=1u l=0.45u mm_ok=0\n"
           "M3 d2 g2 s b sg13_lv_pmos w=1u l=0.13u\nC0 d1 b 1.2f\n.ends\n";
  const std::string netlist = f.text;
  sim::Testbench tb = layout_tb("pair");
  tb.model_lines = {".lib \"/pdk/ihp-sg13g2/libs.tech/ngspice/models/cornerMOSlv.lib\" mos_tt"};  // defines the sg13 subcircuits
  auto extras = std::make_shared<sim::TestbenchExtras>();
  sim::MonteCarloSpec mc;
  mc.mode = sim::McMode::mismatch;
  mc.runs = 50;
  extras->monte_carlo = mc;
  tb.extras = extras;
  const auto d = deck::prepare_layout(tb, context(), f.backend());
  REQUIRE(d.ok());
  CHECK(has_line(d.value().lines, "XM0 d1 g1 s b sg13_lv_nmos w=1u l=0.13u mm_ok=1"));
  CHECK(has_line(d.value().lines, "XM1 d2 g2 s b sg13_lv_nmos w=1u l=0.13u mm_ok=1"));
  CHECK(has_line(d.value().lines, "XM2 d2 g2 s b sg13_hv_pmos w=1u l=0.45u mm_ok=0"));
  CHECK(has_line(d.value().lines, "M3 d2 g2 s b sg13_lv_pmos w=1u l=0.13u mm_ok=1"));
  CHECK(has_line(d.value().lines, "C0 d1 b 1.2f"));
  CHECK(f.text == netlist);  // the netlister's output is not changed

  for (const sim::McMode mode : {sim::McMode::process, sim::McMode::both}) {
    mc.mode = mode;
    auto other = std::make_shared<sim::TestbenchExtras>();
    other->monte_carlo = mc;
    tb.extras = other;
    const auto p = deck::prepare_layout(tb, context(), f.backend());
    REQUIRE(p.ok());
    CHECK(has_line(p.value().lines, "XM0 d1 g1 s b sg13_lv_nmos w=1u l=0.13u") == (mode == sim::McMode::process));
  }
  tb.extras.reset();
  const auto plain = deck::prepare_layout(tb, context(), f.backend());
  REQUIRE(plain.ok());
  CHECK(has_line(plain.value().lines, "XM0 d1 g1 s b sg13_lv_nmos w=1u l=0.13u"));
}

TEST_CASE("A layout deck is composed like a netlist source, without the netlister's .end",
          "[cap:simulation-netlist-preparation][req:Testbench composition]") {
  Fake f;
  f.text = "* NGSPICE file created from inv.ext - technology: t\n.subckt inv A Y\nM0 Y A 0 0 n\n.ends\n.end\n";
  sim::Testbench tb = layout_tb("inv");
  tb.bindings = {{"A", "in"}, {"Y", "out"}};
  tb.temperature = 27.0;
  const auto d = deck::prepare_layout(tb, context(), f.backend());
  REQUIRE(d.ok());
  const std::vector<std::string> expected = {"* hefesto testbench tb corner tt",
                                             ".temp 27",
                                             "* NGSPICE file created from inv.ext - technology: t",
                                             ".subckt inv A Y",
                                             "M0 Y A 0 0 n",
                                             ".ends",
                                             "Xdut in out inv",
                                             ".tran 1n 10n",
                                             ".end"};
  CHECK(d.value().lines == expected);
  CHECK(d.value().sha256.size() == 64);
}

TEST_CASE("A netlist without the DUT subcircuit is refused",
          "[cap:simulation-netlist-preparation][req:Layout DUT netlist generation]") {
  Fake f;
  f.text = ".subckt other A\n.ends\n";
  const auto d = deck::prepare_layout(layout_tb("inv"), context(), f.backend());
  REQUIRE_FALSE(d.ok());
  CHECK(d.error().code == "SIM-DECK-013");
}

TEST_CASE("A layout source needs the editor and a file system",
          "[cap:simulation-netlist-preparation][req:Circuit sources]") {
  hefesto::platform::MemoryFileSystem files;
  sim::DeckContext ctx;
  ctx.files = &files;
  const auto d = sim::prepare(layout_tb("inv"), ctx);
  REQUIRE_FALSE(d.ok());
  CHECK(d.error().code == "SIM-DECK-013");
}

TEST_CASE("Reusing the extraction warns that it may be stale",
          "[cap:simulation-netlist-preparation][req:Layout DUT netlist generation]") {
  Fake f;
  f.text = ".subckt top A\n.ends\n";
  sim::Testbench tb = layout_tb("top");
  auto extras = std::make_shared<sim::TestbenchExtras>();
  extras->layout.reuse = true;
  tb.extras = extras;
  const auto d = deck::prepare_layout(tb, context(), f.backend());
  REQUIRE(d.ok());
  CHECK(f.requests.at(0).reuse);
  REQUIRE(count_code(d.value().diagnostics, "SIM-DECK-019") == 1);
}

TEST_CASE("A net the naming function cannot name keeps its entry with a warning",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  Fake f;
  f.text = ".subckt top A\nR0 A B 1\n.ends\n";
  f.net("top", "A", 1, 1);
  f.nets.push_back(deck::DutNet{"top", "B", std::nullopt, {}});
  const auto d = deck::prepare_layout(layout_tb("top"), context(), f.backend());
  REQUIRE(d.ok());
  CHECK(by_spice(d.value(), "B")->layout_name.empty());
  CHECK(count_code(d.value().diagnostics, "SIM-DECK-020") == 1);
}

// Standing rule on crafted-input limits (2026-11-25): the map of a deeply
// instantiated DUT is bounded, in both magic-compat modes.
TEST_CASE("The net-name map limit ends preparation", "[cap:simulation-netlist-preparation][req:Deck limits]") {
  for (const bool compat : {true, false}) {
    Fake f;
    f.text = ".subckt leaf p\nR0 p n 1\n.ends\n.subckt top q\nX0 q leaf\nX1 q leaf\nX2 q leaf\n.ends\n";
    f.net("leaf", "n", 1, 1);
    f.net("top", "q", 2, 2);
    sim::DeckContext ctx = context();
    ctx.magic_compat = compat;
    ctx.limits.max_map_entries = 4;
    const auto d = deck::prepare_layout(layout_tb("top"), ctx, f.backend());
    REQUIRE_FALSE(d.ok());
    CHECK(d.error().code == "SIM-DECK-022");
    ctx.limits.max_map_entries = 16;
    REQUIRE(deck::prepare_layout(layout_tb("top"), ctx, f.backend()).ok());
  }
  sim::DeckLimits raised;
  raised.max_map_entries = 2 * sim::kMaxNetMapEntries + 1;
  CHECK(sim::check_limits(raised).error().code == "SIM-DECK-017");
}

TEST_CASE("Layout source on iPad", "[cap:simulation-netlist-preparation][req:Circuit sources]") {
  // The DUT text is the backend's, in memory: preparation writes no file.
  Fake f;
  f.text = ".subckt inv A\n.ends\n";
  hefesto::platform::MemoryFileSystem files;
  sim::DeckContext ctx = context();
  ctx.files = &files;
  REQUIRE(deck::prepare_layout(layout_tb("inv"), ctx, f.backend()).ok());
  auto listed = files.list(hefesto::platform::Path{"/"});
  CHECK((!listed.ok() || listed.value().empty()));
}
