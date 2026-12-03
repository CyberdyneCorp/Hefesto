// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::OverlayFeed (task 14.2 "the 3D overlay feed"; simulation-ui-and-
// crossprobe "Data feed to 3D overlays") and sim::read_resistor_edges. The
// net-name maps and the vectors are built by hand (SIMDECK's layout DUT,
// task 13.4, lands in parallel).
//
// Owner: SIMPROBE.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/codes.hpp"
#include "hefesto/sim/probe/overlay_feed.hpp"
#include "hefesto/sim/probe/probe.hpp"
#include "hefesto/sim/probe/resistor_edges.hpp"

namespace sim = hefesto::sim;
using Catch::Approx;

namespace {

constexpr const char* kTags = "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]";

sim::NetNameEntry net(std::string layout, std::string spice, std::string rnode = {}) {
  sim::NetNameEntry e;
  e.layout_name = std::move(layout);
  e.spice_name = spice;
  e.sim_name = "xdut." + spice;
  e.rnode = std::move(rnode);
  return e;
}

sim::Vector vec(std::string name, std::vector<double> values) {
  return sim::Vector{std::move(name), "voltage", false, std::move(values), {}};
}

sim::Job job(std::vector<sim::NetNameEntry> entries, std::vector<sim::Vector> vectors,
             std::vector<sim::ResistorEdge> resistors = {}) {
  sim::Job j;
  j.id = "j1";
  j.state = sim::JobState::completed;
  j.dut = "wire";
  j.names = std::make_shared<const sim::NetNameMap>(std::move(entries));
  j.vectors = std::make_shared<const std::vector<sim::Vector>>(std::move(vectors));
  j.resistors = std::make_shared<const std::vector<sim::ResistorEdge>>(std::move(resistors));
  return j;
}

sim::ResistorEdge resistor(std::string a, std::string b, double ohms, std::optional<double> w = std::nullopt,
                           std::optional<double> t = std::nullopt) {
  return sim::ResistorEdge{"R1", std::move(a), std::move(b), ohms, w, t};
}

}  // namespace

TEST_CASE("Current density on a metal segment", kTags) {
  // An extresist resistor of 10 ohm between nodes at 1.000 V and 0.990 V,
  // width 0.5 um, thickness 0.36 um: I = 1 mA, Jw = 2 mA/um, J = 5.556 mA/um^2.
  const sim::Job j = job({net("out", "out"), net("out", "out.n1", "out.t1"), net("out", "out.n2", "out.t2")},
                         {vec("xdut.out.n1", {1.000}), vec("XDUT.OUT.N2", {0.990})},
                         {resistor("out.n1", "out.n2", 10.0, 0.5, 0.36)});
  const auto currents = sim::OverlayFeed{}.currents(j, 123.0);  // an op plot ignores the time
  REQUIRE(currents.ok());
  REQUIRE(currents.value().size() == 1);
  const sim::EdgeCurrent& e = currents.value().front();
  CHECK(e.net == "out");
  CHECK(e.node1 == "out.t1");
  CHECK(e.node2 == "out.t2");
  CHECK(e.amps == Approx(1e-3));
  REQUIRE(e.linear_density.has_value());
  CHECK(*e.linear_density == Approx(2.0));
  REQUIRE(e.volumetric_density.has_value());
  CHECK(*e.volumetric_density == Approx(5.556).epsilon(1e-3));
}

TEST_CASE("Resistor-edge currents: sign, unknown sizes and unsaved nodes", kTags) {
  const sim::Job j = job({net("a", "a"), net("a", "a.n1", "a.t1"), net("a", "a.n2", "a.t2"), net("a", "a.n3", "a.t3")},
                         {vec("v(xdut.a)", {2.0}), vec("xdut.a.n1", {1.0}), vec("xdut.a.n2", {1.5})},
                         {resistor("a.n1", "a.n2", 5.0, 0.2),  // current flows n2 -> n1: negative
                          resistor("a", "a.n1", 100.0),        // no width: I only
                          resistor("a.n2", "a.n3", 1.0, 1.0, 0.3)});  // a.n3 not saved: left out
  const auto currents = sim::OverlayFeed{}.currents(j, 0.0);
  REQUIRE(currents.ok());
  REQUIRE(currents.value().size() == 2);
  const sim::EdgeCurrent& reverse = currents.value()[0];
  CHECK(reverse.amps == Approx(-0.1));
  CHECK(*reverse.linear_density == Approx(500.0));  // |I| / w in mA/um
  CHECK_FALSE(reverse.volumetric_density.has_value());  // thickness unknown
  const sim::EdgeCurrent& net_edge = currents.value()[1];
  CHECK(net_edge.node1 == "a");  // a net entry is named by its layout name
  CHECK(net_edge.node2 == "a.t1");
  CHECK(net_edge.amps == Approx(0.01));
  CHECK_FALSE(net_edge.linear_density.has_value());
  CHECK_FALSE(net_edge.volumetric_density.has_value());
}

TEST_CASE("Time scrubbing", kTags) {
  // Net `out` at 0.2 V at 7 ns and 0.6 V at 8 ns: 0.4 V at 7.5 ns.
  const sim::Job j = job({net("out", "out"), net("in", "in"), net("q", "q"), net("out", "out.n1", "out.t1")},
                         {sim::Vector{"time", "time", false, {0.0, 7e-9, 8e-9}, {}},
                          vec("xdut.out", {0.0, 0.2, 0.6}), vec("xdut.in", {1.8, 1.8, 0.0}),
                          vec("xdut.out.n1", {0.0, 0.1, 0.5})});
  const sim::OverlayFeed feed;
  const auto at = feed.voltages(j, 7.5e-9);
  REQUIRE(at.ok());
  REQUIRE(at.value().size() == 2);  // `q` was not saved, the rnode is not a net
  CHECK(at.value()[0].layout_name == "in");
  CHECK(at.value()[0].volts == Approx(0.9));
  CHECK(at.value()[1].layout_name == "out");
  CHECK(at.value()[1].volts == Approx(0.4));
  CHECK(feed.voltages(j, 8e-9).value()[1].volts == 0.6);  // a sample point is exact
  CHECK(feed.voltages(j, 0.0).value()[1].volts == 0.0);

  const auto late = feed.voltages(j, 9e-9);
  REQUIRE_FALSE(late.ok());
  CHECK(late.error().code == "SIM-PROBE-006");
  CHECK(feed.currents(j, -1e-9).error().code == "SIM-PROBE-006");
  CHECK(feed.voltages(j, std::numeric_limits<double>::quiet_NaN()).error().code == "SIM-PROBE-006");
}

TEST_CASE("The 3D feed reads only a completed job with a net name map", kTags) {
  const sim::OverlayFeed feed;
  sim::Job j = job({net("out", "out")}, {vec("xdut.out", {1.0})});
  for (const auto state : {sim::JobState::queued, sim::JobState::running, sim::JobState::failed}) {
    j.state = state;
    CHECK(feed.voltages(j, 0.0).error().code == "SIM-PROBE-005");
  }
  j.state = sim::JobState::completed;
  j.vectors = nullptr;
  CHECK(feed.currents(j, 0.0).error().code == "SIM-PROBE-005");

  // A raw or imported deck (no map): the M10 overlay shows the reason.
  sim::Job raw;
  raw.id = "raw";
  raw.state = sim::JobState::completed;
  raw.vectors = std::make_shared<const std::vector<sim::Vector>>(std::vector{vec("out", {1.0})});
  const auto none = feed.currents(raw, 0.0);
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "SIM-PROBE-007");
  CHECK(none.error().text == "job raw has no net name map (a raw or imported deck)");

  // An AC plot is complex.
  sim::Job ac = job({net("out", "out")}, {sim::Vector{"frequency", "frequency", true, {1.0, 10.0}, {0.0, 0.0}},
                                          sim::Vector{"xdut.out", "voltage", true, {1.0, 0.5}, {0.0, 0.1}}});
  CHECK(feed.voltages(ac, 1.0).error().code == "SIM-PROBE-012");

  // Without resistor edges (parasitic mode none or c) there are no currents.
  sim::Job plain = job({net("out", "out")}, {vec("xdut.out", {1.0})});
  plain.resistors = nullptr;
  REQUIRE(feed.currents(plain, 0.0).ok());
  CHECK(feed.currents(plain, 0.0).value().empty());
  for (const char* code : {"SIM-PROBE-005", "SIM-PROBE-006", "SIM-PROBE-007", "SIM-PROBE-012"}) {
    CHECK(hefesto::diag::find_code(code).has_value());
  }
}

TEST_CASE("Resistor edges come from the DUT subcircuit of the deck", kTags) {
  const sim::NetNameMap map{{net("out", "out"), net("out", "out.n1", "out.t1"), net("out", "out.n2", "out.t2")}};
  const std::vector<std::string> deck{
      "* testbench",
      ".subckt other out out.n1",
      "R9 out out.n1 1",  // another subcircuit
      ".ends",
      ".subckt wire out",
      "R1 out out.n1 12.5 w=0.5u l=2u",
      "R2 out.n1",
      "+ out.n2 r=3k",  // continuation, `r=` value
      "* a comment",
      ".subckt inner out out.n1",
      "R3 out out.n1 7",  // a nested definition is not the DUT's body
      ".ends inner",
      "R4 out.n2 missing 1",  // `missing` is not in the map
      "R5 out out.n2 0",      // zero: left out
      "R6 out out.n2 {rval}",  // not a plain number
      ".ends wire",
      "Xdut out wire params: scale=1",
      "Rload out 0 1k",  // testbench level
      ".control",
      "R7 out out.n1 1",
      ".endc",
      ".end"};
  const std::vector<sim::ResistorEdge> edges = sim::read_resistor_edges(deck, map);
  REQUIRE(edges.size() == 2);
  CHECK(edges[0].name == "R1");
  CHECK(edges[0].node1 == "out");
  CHECK(edges[0].node2 == "out.n1");
  CHECK(edges[0].ohms == 12.5);
  REQUIRE(edges[0].width_um.has_value());
  CHECK(*edges[0].width_um == Approx(0.5));  // `w=` in metres
  CHECK_FALSE(edges[0].thickness_um.has_value());
  CHECK(edges[1].name == "R2");
  CHECK(edges[1].node2 == "out.n2");
  CHECK(edges[1].ohms == 3000.0);
  CHECK_FALSE(edges[1].width_um.has_value());

  // No Xdut card (a raw deck) or an empty map: no edges.
  CHECK(sim::read_resistor_edges(std::vector<std::string>{".subckt wire out", "R1 out out.n1 1", ".ends"}, map)
            .empty());
  CHECK(sim::read_resistor_edges(deck, sim::NetNameMap{}).empty());
}

// Fix pass (review of PR #155): resistor edges are DUT-level cards, so their
// node words are names of the DUT subcircuit itself. A spice name repeats in
// every instance below it (`mid` in the DUT and in `xinv_0`); the lookup must
// take the DUT's entry, whatever the map's order, and drop a node only an
// instance has (it took the instance's node and read the wrong voltage).
TEST_CASE("Resistor-edge nodes are the DUT's own, not an instance's", kTags) {
  sim::NetNameEntry inner = net("xinv_0/mid", "mid");
  inner.sim_name = "xdut.xinv_0.mid";
  sim::NetNameEntry port = net("A", "A");
  port.sim_name = "in";  // a DUT port: its testbench node
  // The instance's entry comes first in the map (equal spice names keep
  // their insertion order).
  const sim::Job both = job({inner, net("mid", "mid"), port},
                            {vec("xdut.xinv_0.mid", {0.2}), vec("xdut.mid", {0.5}), vec("in", {1.5})},
                            {resistor("A", "mid", 10.0)});
  const auto currents = sim::OverlayFeed{}.currents(both, 0.0);
  REQUIRE(currents.ok());
  REQUIRE(currents.value().size() == 1);
  CHECK(currents.value().front().amps == Approx(0.1));  // (1.5 - 0.5) / 10
  CHECK(currents.value().front().node2 == "mid");

  // `mid` only inside an instance: no DUT node, so the edge is dropped.
  const sim::Job inner_only =
      job({inner, port}, {vec("xdut.xinv_0.mid", {0.2}), vec("in", {1.5})}, {resistor("A", "mid", 10.0)});
  const auto none = sim::OverlayFeed{}.currents(inner_only, 0.0);
  REQUIRE(none.ok());
  CHECK(none.value().empty());
  const std::vector<std::string> deck{".subckt top A", "R1 A mid 10", "Xi A xinv_0 inv", ".ends top",
                                      "Xdut in top",   ".end"};
  CHECK(sim::read_resistor_edges(deck, sim::NetNameMap{{inner, port}}).empty());
  CHECK(sim::read_resistor_edges(deck, sim::NetNameMap{{inner, net("mid", "mid"), port}}).size() == 1);
}

// M9 R7 (SIMLAYOUT), bug found by M10 3D PR #160: the layout netlister
// writes `.res.ext` resistors without `w=` (as Magic), so a layout DUT's
// edges never had a width. The map's segment geometry gives it (and the
// thickness); a card's own `w=` wins for the width.
TEST_CASE("Resistor edges take their segment geometry from the net-name map", kTags) {
  const sim::NetNameMap map{{net("out", "out.t0", "out.t0"), net("out", "out.t1", "out.t1")},
                            {sim::ResistorSegment{"R2", 0.2, 0.05}, sim::ResistorSegment{"R3", 0.4, std::nullopt}}};
  const std::vector<std::string> deck{".subckt wire in",         "R2 out.t0 out.t1 1.1255",
                                      "R3 out.t0 out.t1 2 w=1u", "R4 out.t0 out.t1 3",
                                      ".ends",                   "Xdut in wire",
                                      ".end"};
  const std::vector<sim::ResistorEdge> edges = sim::read_resistor_edges(deck, map);
  REQUIRE(edges.size() == 3);
  CHECK(edges[0].width_um == 0.2);
  CHECK(edges[0].thickness_um == 0.05);
  REQUIRE(edges[1].width_um.has_value());
  CHECK(*edges[1].width_um == Approx(1.0));  // the card's `w=`
  CHECK_FALSE(edges[1].thickness_um.has_value());
  CHECK_FALSE(edges[2].width_um.has_value());  // no segment, no `w=`
  // With a width and a thickness, both densities.
  const sim::Job j = job({net("out", "out.t0", "out.t0"), net("out", "out.t1", "out.t1")},
                         {vec("xdut.out.t0", {1.0}), vec("xdut.out.t1", {0.9})}, {edges[0]});
  const auto currents = sim::OverlayFeed{}.currents(j, 0.0);
  REQUIRE(currents.ok());
  REQUIRE(currents.value().size() == 1);
  REQUIRE(currents.value()[0].linear_density.has_value());
  CHECK(*currents.value()[0].linear_density == Approx(0.1 / 1.1255 * 1e3 / 0.2));
  CHECK(currents.value()[0].volumetric_density.has_value());
}

// M9 R7 (SIMLAYOUT): when extresist killed a net, the map has only its
// rnode entries; the net still gets one voltage (and one op label), its
// first rnode's, and a net with a net entry keeps that entry's.
TEST_CASE("A net extresist killed gets the voltage of its first rnode", kTags) {
  const sim::Job j = job({net("out", "out.t1", "out.t1"), net("out", "out.t0", "out.t0"), net("in", "in"),
                          net("in", "in.t0", "in.t0")},
                         {vec("xdut.out.t0", {1.0}), vec("xdut.out.t1", {0.9}), vec("xdut.in", {0.5}),
                          vec("xdut.in.t0", {0.4})});
  const auto volts = sim::OverlayFeed{}.voltages(j, 0.0);
  REQUIRE(volts.ok());
  REQUIRE(volts.value().size() == 2);
  for (const sim::NetVoltage& v : volts.value()) {
    CHECK(v.volts == (v.layout_name == "out" ? 1.0 : 0.5));
  }
  const auto labels = sim::op_annotations(j, 0.0);
  REQUIRE(labels.ok());
  REQUIRE(labels.value().size() == 2);
  CHECK(labels.value()[0].text == "500mV");  // `in`, first in map order
  CHECK(labels.value()[1].text == "1.00V");  // `out`, from out.t0
}

// Decision R5-3 (c), approved 2026-12-01: a node's vector is `<simName>` or
// `v(<simName>)`, ignoring case.
TEST_CASE("Vector names match simName or v(simName), ignoring case", kTags) {
  const sim::Job j = job({net("a", "a"), net("b", "b"), net("c", "c")},
                         {vec("V(XDUT.A)", {1.0}), vec("Xdut.B", {2.0}), vec("v(xdut.cc)", {3.0})});
  const auto volts = sim::OverlayFeed{}.voltages(j, 0.0);
  REQUIRE(volts.ok());
  REQUIRE(volts.value().size() == 2);  // `c` has no vector
  CHECK(volts.value()[0].layout_name == "a");
  CHECK(volts.value()[0].volts == 1.0);
  CHECK(volts.value()[1].layout_name == "b");
  CHECK(volts.value()[1].volts == 2.0);
}
