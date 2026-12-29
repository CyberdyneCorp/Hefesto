// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook R2 of m10-reliability (openspec/changes/m10-reliability design D3,
// D10; task 9.1): DeckContext::dut_post_processor is empty by default, so a
// layout DUT's deck is unchanged; when set, it replaces the DUT text before
// composition and adds net-name map entries. The backend is a fake
// netlister, as in layout_dut_test.cpp.
//
// Owner: SIMDECK (named exception for COSIM, m10-reliability design D3).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/sim/deck/deck.hpp"
#include "sim/deck/layout_dut.hpp"

namespace sim = hefesto::sim;
namespace deck = hefesto::sim::deck;
namespace db = hefesto::db;
namespace diag = hefesto::diag;

#define LAYOUT_DUT "[cap:simulation-netlist-preparation][req:Layout DUT netlist generation]"

namespace {

deck::LayoutBackend backend() {
  deck::LayoutBackend b;
  b.netlist = [](const deck::LayoutRequest&) -> diag::Outcome<deck::DutNetlist> {
    deck::DutNetlist n;
    n.text = ".subckt inv A Y VPWR VGND\nM0 Y A VPWR VPWR pfet\nM1 Y A VGND VGND nfet\n.ends\n";
    int x = 0;
    for (const char* net : {"A", "Y", "VPWR", "VGND"}) {
      n.nets.push_back(deck::DutNet{"inv", net, sim::LayoutPoint{{}, db::Point{x, x}}, {}});
      ++x;
    }
    return n;
  };
  b.layout_name = [](std::string_view, const sim::LayoutPoint& p, const deck::NodeHint&) -> diag::Outcome<std::string> {
    static const std::map<std::int64_t, std::string> names{{0, "A"}, {1, "Y"}, {2, "VPWR"}, {3, "VGND"}};
    return names.at(p.point.x);
  };
  return b;
}

sim::Testbench tb() {
  sim::Testbench t;
  t.name = "tb";
  t.corner = "tt";
  t.dut = sim::CircuitSource{sim::CircuitSource::Kind::layout, "inv", sim::ParasiticMode::c};
  t.bindings = {{"A", "in"}, {"Y", "out"}, {"VPWR", "vdd"}, {"VGND", "0"}};
  t.lines = {".tran 1n 10n"};
  return t;
}

bool has_line(const std::vector<std::string>& lines, const std::string& line) {
  return std::find(lines.begin(), lines.end(), line) != lines.end();
}

}  // namespace

TEST_CASE("hook R2: without a DUT post-processor the layout deck is unchanged", LAYOUT_DUT) {
  CHECK_FALSE(static_cast<bool>(sim::DeckContext{}.dut_post_processor));
  const auto plain = deck::prepare_layout(tb(), sim::DeckContext{}, backend());
  REQUIRE(plain.ok());
  sim::DeckContext identity;
  identity.dut_post_processor = [](const std::vector<std::string>& lines,
                                   const sim::NetNameMap&) -> diag::Outcome<sim::DutReplacement> {
    return sim::DutReplacement{lines, {}};
  };
  const auto same = deck::prepare_layout(tb(), identity, backend());
  REQUIRE(same.ok());
  CHECK(same.value().lines == plain.value().lines);
  CHECK(same.value().sha256 == plain.value().sha256);
  CHECK(same.value().names.entries().size() == plain.value().names.entries().size());
}

TEST_CASE("hook R2: the post-processor replaces the DUT text and adds map entries", LAYOUT_DUT) {
  sim::DeckContext ctx;
  std::vector<std::string> seen;
  bool had_port = false;
  ctx.dut_post_processor = [&](const std::vector<std::string>& lines,
                               const sim::NetNameMap& names) -> diag::Outcome<sim::DutReplacement> {
    seen = lines;
    had_port = names.find_spice_name("VPWR") != nullptr;
    sim::DutReplacement r;
    for (const std::string& line : lines) {
      if (line == "M0 Y A VPWR VPWR pfet") {
        r.lines.push_back("M0 Y A VPWR.g1 VPWR.g1 pfet");
        r.lines.push_back("R0 VPWR.g0 VPWR.g1 0.5");
        r.lines.push_back("R1 VPWR VPWR.g0 0");
      } else {
        r.lines.push_back(line);
      }
    }
    r.entries.push_back(sim::NetNameEntry{"VPWR", "VPWR.g1", "xdut.vpwr.g1", sim::LayoutPoint{{}, db::Point{4, 4}}, {}});
    return r;
  };
  const auto d = deck::prepare_layout(tb(), ctx, backend());
  REQUIRE(d.ok());
  CHECK(has_line(seen, "M0 Y A VPWR VPWR pfet"));
  CHECK(had_port);
  CHECK(has_line(d.value().lines, "M0 Y A VPWR.g1 VPWR.g1 pfet"));
  CHECK(has_line(d.value().lines, "R0 VPWR.g0 VPWR.g1 0.5"));
  CHECK_FALSE(has_line(d.value().lines, "M0 Y A VPWR VPWR pfet"));
  CHECK(has_line(d.value().lines, "Xdut in out vdd 0 inv"));
  const sim::NetNameEntry* added = d.value().names.find_spice_name("VPWR.g1");
  REQUIRE(added != nullptr);
  CHECK(added->sim_name == "xdut.vpwr.g1");
  CHECK(d.value().names.find_spice_name("VPWR") != nullptr);  // the netlister's entries stay
}

TEST_CASE("hook R2: an error of the post-processor fails the preparation", LAYOUT_DUT) {
  sim::DeckContext ctx;
  ctx.dut_post_processor = [](const std::vector<std::string>&,
                              const sim::NetNameMap&) -> diag::Outcome<sim::DutReplacement> {
    return diag::make("REL-IR-006", "refused");
  };
  const auto d = deck::prepare_layout(tb(), ctx, backend());
  REQUIRE_FALSE(d.ok());
  CHECK(d.error().code == "REL-IR-006");
}
