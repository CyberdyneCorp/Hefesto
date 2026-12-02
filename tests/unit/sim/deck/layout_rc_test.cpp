// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A layout DUT in parasitic mode `rc`, extracted for real (M9 R7, SIMLAYOUT;
// the three gaps M10 3D PR #160's end-to-end test
// tests/unit/view3d/overlay/sim_run_field_test.cpp recorded). The cell is
// NL-RES-01's `wire` (an inverter driving a 400-unit metal1 wire to two nfet
// gates; restest technology), prepared with sim::prepare_layout: extraction,
// `extresist` (which kills net `out` and writes rnodes `out.t0`..`out.t3`
// and resistors R0..R2), the netlister and the net-name map.
// - The netlister writes the `.res.ext` resistors without `w=`, as Magic;
//   the map carries each one's segment width and thickness, measured on
//   the layout, and sim::read_resistor_edges takes them from it.
// - The netlister lists the rnodes as nets of their own; they are rnode
//   entries of `out`, which extresist killed.
// - `out.t0` lies on the pfet drain inside the n-well and the `.res.ext`
//   rnode line has no layer, so it is named on the paint that reaches the
//   other rnodes, never the well; a net with a layer (`VDD`) is named on it.
//
// Owner: SIMLAYOUT (M9 R7).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../extract/command/run_fixture.hpp"
#include "hefesto/sim/cmd/testbench_state.hpp"
#include "hefesto/sim/deck/deck.hpp"
#include "hefesto/sim/probe/overlay_feed.hpp"
#include "hefesto/sim/probe/probe.hpp"
#include "hefesto/sim/probe/resistor_edges.hpp"
#include "sim/deck/layout_dut.hpp"

namespace sim = hefesto::sim;

using extcmd_test::read_source;
using extcmd_test::Session;

namespace {

std::string nl_res01(const std::string& relative) {
  return read_source("tests/golden/NETLIST/cases/NL-RES-01/" + relative);
}

/// `wire` prepared in mode rc in a fresh session.
sim::PreparedDeck prepare_wire(Session& s, bool compat) {
  std::string mag = nl_res01("input/wire.mag");
  const std::string label = "rlabel metal1 0 -8 0 -8 0 in\n";
  mag.replace(mag.find(label), label.size(), label + "port 1 nsew\n");  // `in` a DUT port
  s.load("wire", mag);
  sim::Testbench tb;
  tb.name = "tb";
  tb.corner = "tt";
  tb.dut = sim::CircuitSource{sim::CircuitSource::Kind::layout, "wire", sim::ParasiticMode::rc};
  tb.lines = {".op"};
  tb.bindings = {sim::PortBinding{"in", "in"}};
  sim::DeckContext context;
  context.editor = &s.editor;
  context.files = &s.files();
  context.magic_compat = compat;
  auto deck = sim::prepare_layout(tb, context);
  INFO((deck.ok() ? std::string{} : deck.error().text));
  REQUIRE(deck.ok());
  return std::move(deck).value();
}

const sim::NetNameEntry& entry(const sim::PreparedDeck& d, const std::string& spice_name) {
  const sim::NetNameEntry* e = d.names.find_spice_name(spice_name);
  REQUIRE(e != nullptr);
  return *e;
}

}  // namespace

TEST_CASE("Extresist resistors of a layout DUT carry the segment width and thickness of the layout",
          "[cap:simulation-ui-and-crossprobe][req:Data feed to 3D overlays]") {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Session s(compat, true, "/w", nl_res01("input/restest.tech"));
    const sim::PreparedDeck d = prepare_wire(s, compat);
    // The text stays the netlister's: no `w=` on the overlay resistors.
    std::size_t resistors = 0;
    for (const std::string& line : d.lines) {
      if (line.starts_with("R")) {
        ++resistors;
        CHECK(line.find("w=") == std::string::npos);
      }
    }
    CHECK(resistors == 3);
    // Each runs along the 2-unit metal1 wire (0.2 µm; metal1 is 0.05 µm
    // thick in restest's `height metal1 1.0 0.5`, at 0.1 µm per unit).
    REQUIRE(d.names.segments().size() == 3);
    const std::vector<sim::ResistorEdge> edges = sim::read_resistor_edges(d.lines, d.names);
    REQUIRE(edges.size() == 3);
    for (const sim::ResistorEdge& e : edges) {
      CAPTURE(e.name);
      REQUIRE(e.width_um.has_value());
      CHECK(std::fabs(*e.width_um - 0.2) < 1e-9);
      REQUIRE(e.thickness_um.has_value());
      CHECK(std::fabs(*e.thickness_um - 0.05) < 1e-9);
    }
  }
}

TEST_CASE("The rnodes of a net extresist killed are rnode entries of that net",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Session s(compat, true, "/w", nl_res01("input/restest.tech"));
    const sim::PreparedDeck d = prepare_wire(s, compat);
    CHECK(d.names.find_spice_name("out") == nullptr);  // killed: no node of its own
    for (const std::string name : {"out.t0", "out.t1", "out.t2", "out.t3"}) {
      CAPTURE(name);
      const sim::NetNameEntry& e = entry(d, name);
      CHECK(e.rnode == name);
      CHECK(e.sim_name == "xdut." + name);
    }
    // Each keeps its own `rnode` point (the killed net has none).
    CHECK(entry(d, "out.t0").point.point == hefesto::db::Point{2, 12});
    CHECK(entry(d, "out.t2").point.point == hefesto::db::Point{402, 21});
  }
}

TEST_CASE("A node is named on its own paint, never the well under its point",
          "[cap:simulation-netlist-preparation][req:Net name map]") {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Session s(compat, true, "/w", nl_res01("input/restest.tech"));
    const sim::PreparedDeck d = prepare_wire(s, compat);
    // out.t0 at (2,12) is on the pfet drain inside the n-well.
    for (const std::string name : {"out.t0", "out.t1", "out.t2", "out.t3"}) {
      CAPTURE(name);
      CHECK(entry(d, name).layout_name == "out");
    }
    // VDD's map point lies inside the n-well too; its `.ext` layer names it.
    CHECK(entry(d, "VDD").layout_name == "VDD");
    CHECK(entry(d, "well_n8_8#").layout_name == "well_n8_8#");
  }
}

// --- probes of the real map (task 14.2) ------------------------------------------

namespace {

/// A completed op job of the prepared `wire` with a fake engine's vectors:
/// the rnodes of `out` from 1.0 V down, `in` at 0.9 V, and the pfet's
/// drain current.
sim::Job wire_job(const sim::PreparedDeck& d) {
  sim::Job job;
  job.id = "j1";
  job.state = sim::JobState::completed;
  job.dut = "wire";
  job.names = std::make_shared<const sim::NetNameMap>(d.names);
  job.resistors = std::make_shared<const std::vector<sim::ResistorEdge>>(sim::read_resistor_edges(d.lines, d.names));
  job.vectors = std::make_shared<const std::vector<sim::Vector>>(std::vector<sim::Vector>{
      sim::Vector{"v(xdut.out.t0)", "voltage", false, {1.0}, {}},
      sim::Vector{"v(xdut.out.t1)", "voltage", false, {0.9}, {}},
      sim::Vector{"v(xdut.out.t3)", "voltage", false, {0.85}, {}},
      sim::Vector{"v(xdut.out.t2)", "voltage", false, {0.8}, {}},
      sim::Vector{"v(in)", "voltage", false, {0.9}, {}},
      sim::Vector{"@m.xdut.m1003[id]", "current", false, {1.6e-4}, {}},
  });
  return job;
}

sim::ProbeTarget layout_probe(Session& s, bool compat, hefesto::db::Point at, std::string type = {}) {
  sim::ProbeTarget t;
  t.kind = sim::ProbeTarget::Kind::layout_net;
  t.layout.root = s.editor.cells.find("wire");
  t.layout.point = sim::LayoutPoint{{}, at};
  t.layout.naming = sim::NodeNaming{s.editor.technology.get(), s.editor.extract.current.get(), true, compat};
  t.layout.type = std::move(type);
  return t;
}

}  // namespace

TEST_CASE("Probing a net of an extracted layout DUT in mode rc",
          "[cap:simulation-ui-and-crossprobe][req:Probing a layout net]") {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    Session s(compat, true, "/w", nl_res01("input/restest.tech"));
    const sim::Job job = wire_job(prepare_wire(s, compat));
    // On the metal1 wire: layout name `out`, which extresist split into
    // rnodes; the probe takes the first rnode entry of `out`.
    const auto wire = sim::probe_vectors(job, layout_probe(s, compat, {300, 7}));
    REQUIRE(wire.ok());
    REQUIRE(wire.value().entry.has_value());
    CHECK(wire.value().entry->layout_name == "out");
    CHECK(wire.value().vectors == std::vector<std::string>{"v(xdut.out.t0)"});
    // On the pfet drain inside the n-well, the clicked layer picks the node.
    const auto drain = sim::probe_vectors(job, layout_probe(s, compat, {2, 12}, "pdiff"));
    REQUIRE(drain.ok());
    CHECK(drain.value().entry->layout_name == "out");
    // A DUT port probes the testbench node it is bound to (unbound: nc_in).
    const auto in = sim::probe_vectors(job, layout_probe(s, compat, {1, -6}));
    REQUIRE(in.ok());
    CHECK(in.value().entry->layout_name == "in");
  }
}

TEST_CASE("Device current of an extracted layout DUT",
          "[cap:simulation-ui-and-crossprobe][req:Probing device currents]") {
  Session s(true, true, "/w", nl_res01("input/restest.tech"));
  const sim::Job job = wire_job(prepare_wire(s, true));
  sim::ProbeTarget t;
  t.kind = sim::ProbeTarget::Kind::device_current;
  t.name = "M1003";
  const auto found = sim::probe_vectors(job, t);
  REQUIRE(found.ok());
  CHECK(found.value().vectors == std::vector<std::string>{"@m.xdut.m1003[id]"});
}

TEST_CASE("Highlighting the layout net of a trace of an extracted layout DUT",
          "[cap:simulation-ui-and-crossprobe][req:Highlighting the layout net of a trace]") {
  Session s(false, true, "/w", nl_res01("input/restest.tech"));
  const sim::Job job = wire_job(prepare_wire(s, false));
  const auto h = sim::trace_highlight(job, "v(xdut.out.t2)");
  REQUIRE(h.ok());
  CHECK(h.value().cell == "wire");
  CHECK(h.value().layout_name == "out");
  CHECK(h.value().points.size() == 4);  // the four rnodes' points
}

TEST_CASE("Operating-point labels and the 3D feed of an extracted layout DUT",
          "[cap:simulation-ui-and-crossprobe][req:Operating-point annotation]") {
  Session s(true, true, "/w", nl_res01("input/restest.tech"));
  const sim::Job job = wire_job(prepare_wire(s, true));
  const auto labels = sim::op_annotations(job, 0.0);
  REQUIRE(labels.ok());
  const auto t0 = std::find_if(labels.value().begin(), labels.value().end(),
                               [](const sim::OpAnnotation& a) { return a.point.point == hefesto::db::Point{2, 12}; });
  REQUIRE(t0 != labels.value().end());
  CHECK(t0->layout_name == "out");
  CHECK(t0->text == "1.00V");
  // The feed: R2 from out.t0 to out.t1, 0.1 V over its resistance, on a
  // 0.2 µm, 0.05 µm thick segment.
  const auto currents = sim::OverlayFeed{}.currents(job, 0.0);
  REQUIRE(currents.ok());
  REQUIRE(currents.value().size() == 3);
  const sim::EdgeCurrent& r2 = currents.value()[2];
  CHECK(r2.net == "out");
  CHECK(r2.node1 == "out.t0");
  REQUIRE(r2.linear_density.has_value());
  REQUIRE(r2.volumetric_density.has_value());
  CHECK(std::fabs(*r2.volumetric_density - *r2.linear_density / 0.05) < 1e-9 * *r2.linear_density);
}
