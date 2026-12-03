// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Layout-net and device-current probes, trace highlighting and operating-
// point annotation over a completed job (task 14.2; simulation-ui-and-
// crossprobe). Core view-model form: the waveform viewer and the layout
// highlight are SHELL's (task 17.2). The net-name maps and the vectors are
// built by hand.
//
// Owner: SIMPROBE.

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/sim/probe/probe.hpp"
#include "probe_fixture.hpp"

namespace sim = hefesto::sim;
namespace db = hefesto::db;
using hefesto::test::simprobe::Layout;

namespace {

sim::NetNameEntry entry(std::string layout, std::string sim_name, db::Point p, std::vector<std::string> path = {},
                        std::string rnode = {}) {
  sim::NetNameEntry e;
  e.layout_name = std::move(layout);
  e.spice_name = sim_name.substr(sim_name.find('.') + 1);
  e.sim_name = std::move(sim_name);
  e.point = sim::LayoutPoint{std::move(path), p};
  e.rnode = std::move(rnode);
  return e;
}

sim::Vector vec(std::string name, std::vector<double> values = {1.0}) {
  return sim::Vector{std::move(name), "voltage", false, std::move(values), {}};
}

sim::Job completed(std::string dut, std::vector<sim::NetNameEntry> entries, std::vector<sim::Vector> vectors) {
  sim::Job j;
  j.id = "j1";
  j.state = sim::JobState::completed;
  j.dut = std::move(dut);
  if (!entries.empty()) {
    j.names = std::make_shared<const sim::NetNameMap>(std::move(entries));
  }
  j.vectors = std::make_shared<const std::vector<sim::Vector>>(std::move(vectors));
  return j;
}

/// DUT `buf` holding instance `inv_0` of `inv`, whose net is labelled `mid`.
struct Buffer {
  Layout l;
  db::CellDef& inv = l.cell("inv");
  db::CellDef& buf = l.cell("buf");

  Buffer() {
    l.paint(inv, "metal1", {0, 0, 10, 2});
    l.label(inv, "mid", "metal1", {1, 1, 1, 1});
    Layout::place(buf, inv, "inv_0", db::translation(100, 0));
  }

  [[nodiscard]] sim::ProbeTarget target(const db::CellDef& root) const {
    sim::ProbeTarget t;
    t.kind = sim::ProbeTarget::Kind::layout_net;
    t.layout = l.select(root, {"inv_0"}, {5, 1});
    return t;
  }
};

sim::ProbeTarget device(std::string name) {
  sim::ProbeTarget t;
  t.kind = sim::ProbeTarget::Kind::device_current;
  t.name = std::move(name);
  return t;
}

}  // namespace

TEST_CASE("Probe an internal net", "[cap:simulation-ui-and-crossprobe][req:Probing a layout net]") {
  Buffer b;
  REQUIRE(b.l.name(b.target(b.buf).layout) == "inv_0/mid");
  const sim::Job job = completed("buf", {entry("inv_0/mid", "xdut.xinv_0.mid", {1, 1}, {"inv_0"})},
                                 {sim::Vector{"time", "time", false, {0.0, 1.0}, {}}, vec("vdd", {1.8, 1.8}),
                                  vec("XDUT.XINV_0.MID", {0.0, 1.0})});
  const auto found = sim::probe_vectors(job, b.target(b.buf));
  REQUIRE(found.ok());
  CHECK(found.value().vectors == std::vector<std::string>{"XDUT.XINV_0.MID"});
  REQUIRE(found.value().entry.has_value());
  CHECK(found.value().entry->sim_name == "xdut.xinv_0.mid");
  const auto trace = sim::probe(job, b.target(b.buf));
  REQUIRE(trace.ok());
  CHECK(trace.value() == 2);  // its index in the plot
}

TEST_CASE("Net not saved", "[cap:simulation-ui-and-crossprobe][req:Probing a layout net]") {
  Buffer b;
  const sim::Job job = completed("buf", {entry("inv_0/mid", "xdut.xinv_0.mid", {1, 1}, {"inv_0"})}, {vec("vdd")});
  const auto found = sim::probe_vectors(job, b.target(b.buf));
  REQUIRE_FALSE(found.ok());
  CHECK(found.error().code == "SIM-PROBE-009");
  CHECK(found.error().text == "Net inv_0/mid was not saved in this run");
}

TEST_CASE("A probe in a window of another cell, a raw deck, or an unfinished job",
          "[cap:simulation-ui-and-crossprobe][req:Probing a layout net]") {
  Buffer b;
  db::CellDef& top = b.l.cell("top");
  Layout::place(top, b.inv, "inv_0", db::kIdentity);
  sim::Job job = completed("buf", {entry("inv_0/mid", "xdut.xinv_0.mid", {1, 1}, {"inv_0"})},
                           {vec("xdut.xinv_0.mid")});
  const auto other = sim::probe_vectors(job, b.target(top));
  REQUIRE_FALSE(other.ok());
  CHECK(other.error().code == "SIM-PROBE-008");
  CHECK(other.error().text == "Layout window shows top, but job simulated buf");

  // Step 5: without a map the node name, `/` as `.`, names the vector.
  const sim::Job raw = completed("", {}, {vec("v(INV_0.mid)")});
  const auto by_name = sim::probe_vectors(raw, b.target(top));
  REQUIRE(by_name.ok());
  CHECK(by_name.value().vectors == std::vector<std::string>{"v(INV_0.mid)"});
  CHECK_FALSE(by_name.value().entry.has_value());

  job.state = sim::JobState::running;
  CHECK(sim::probe(job, b.target(b.buf)).error().code == "SIM-PROBE-005");
}

TEST_CASE("Deep hierarchy: the probe adds the trace of a 600-byte name",
          "[cap:simulation-ui-and-crossprobe][req:Probe names without length limits]") {
  Layout l;
  db::CellDef& leaf = l.cell("leaf");
  l.paint(leaf, "metal1", {0, 0, 10, 2});
  l.label(leaf, "net", "metal1", {1, 1, 1, 1});
  db::CellDef* child = &leaf;
  std::vector<std::string> path;
  std::string name = "net";
  std::string sim_name = "net";
  for (int level = 0; level < 12; ++level) {
    db::CellDef& parent = l.cell("deep" + std::to_string(level));
    const std::string id = std::string(48, 'x') + std::to_string(level);
    Layout::place(parent, *child, id, db::kIdentity);
    path.insert(path.begin(), id);
    name = id + "/" + name;
    sim_name = "x" + id + "." + sim_name;
    child = &parent;
  }
  REQUIRE(name.size() >= 600);
  const sim::Job job = completed(child->name(), {entry(name, "xdut." + sim_name, {1, 1}, path)},
                                 {vec("xdut." + sim_name)});
  sim::ProbeTarget t;
  t.layout = l.select(*child, path, {5, 1});
  const auto trace = sim::probe(job, t);
  REQUIRE(trace.ok());
  CHECK(trace.value() == 0);
}

TEST_CASE("Drain current of a top-level MOSFET", "[cap:simulation-ui-and-crossprobe][req:Probing device currents]") {
  const sim::Job job = completed("inv", {}, {vec("xdut.y"), vec("@m.xdut.m1[id]"), vec("@m.xdut.m1[gm]"),
                                             vec("@m.xdut.m10[id]"), vec("@m.xdut.xm2.msky130_fd_pr__nfet_01v8[id]"),
                                             vec("@m3[id]")});
  const auto m1 = sim::probe_vectors(job, device("M1"));
  REQUIRE(m1.ok());
  CHECK(m1.value().vectors == std::vector<std::string>{"@m.xdut.m1[id]", "@m.xdut.m1[gm]"});
  CHECK(sim::probe(job, device("M1")).value() == 1);

  // A PDK wrapper subcircuit: the path ends at the primitive inside it.
  CHECK(sim::probe_vectors(job, device("XM2")).value().vectors ==
        std::vector<std::string>{"@m.xdut.xm2.msky130_fd_pr__nfet_01v8[id]"});
  // A raw deck's top-level device.
  CHECK(sim::probe_vectors(job, device("m3")).value().vectors == std::vector<std::string>{"@m3[id]"});

  const auto none = sim::probe_vectors(job, device("M4"));
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "SIM-PROBE-010");
  CHECK(none.error().text == "No current saved for device M4; enable \"save currents\" and run again");
  CHECK(sim::probe_vectors(job, device("")).error().code == "SIM-PROBE-010");
}

TEST_CASE("Trace to layout", "[cap:simulation-ui-and-crossprobe][req:Highlighting the layout net of a trace]") {
  const sim::Job job = completed("inv",
                                 {entry("Y", "xdut.out", {3, 4}), entry("Y", "xdut.out.n1", {7, 4}, {}, "out.t1"),
                                  entry("A", "xdut.a", {0, 0})},
                                 {vec("xdut.out"), vec("@m.xdut.m1[id]")});
  for (const char* vector : {"v(xdut.out)", "XDUT.OUT", "xdut.out.n1"}) {
    INFO(vector);
    const auto net = sim::trace_highlight(job, vector);
    REQUIRE(net.ok());
    CHECK(net.value().cell == "inv");
    CHECK(net.value().layout_name == "Y");
    CHECK(net.value().points ==
          std::vector<sim::LayoutPoint>{sim::LayoutPoint{{}, {3, 4}}, sim::LayoutPoint{{}, {7, 4}}});
  }
  const auto current = sim::trace_highlight(job, "@m.xdut.m1[id]");
  REQUIRE_FALSE(current.ok());
  CHECK(current.error().code == "SIM-PROBE-011");
  CHECK(current.error().severity == hefesto::diag::Severity::warning);
  CHECK(current.error().text == "No layout net for @m.xdut.m1[id]");
  CHECK(sim::trace_highlight(completed("", {}, {vec("out")}), "out").error().code == "SIM-PROBE-011");
}

TEST_CASE("Annotate divider", "[cap:simulation-ui-and-crossprobe][req:Operating-point annotation]") {
  Layout l;
  db::CellDef& divider = l.cell("divider");
  l.paint(divider, "metal1", {0, 0, 10, 2});
  l.label(divider, "Y", "metal1", {1, 1, 1, 1});
  const std::size_t labels = divider.labels().size();
  const sim::Job job = completed("divider", {entry("Y", "out", {1, 1}), entry("Y", "out.n1", {5, 1}, {}, "Y.t1")},
                                 {vec("v(out)", {1.2}), vec("out.n1", {1.1})});
  const auto annotations = sim::op_annotations(job, 0.0);
  REQUIRE(annotations.ok());
  REQUIRE(annotations.value().size() == 1);  // one label per net, not per rnode
  CHECK(annotations.value()[0].layout_name == "Y");
  CHECK(annotations.value()[0].text == "1.20V");
  CHECK(annotations.value()[0].point == sim::LayoutPoint{{}, {1, 1}});
  CHECK(divider.labels().size() == labels);  // view-only: nothing is written to the cell

  // At cursor A of a transient plot.
  const sim::Job tran = completed("divider", {entry("Y", "out", {1, 1})},
                                  {sim::Vector{"time", "time", false, {0.0, 1e-9}, {}}, vec("out", {0.0, 1.3})});
  CHECK(sim::op_annotations(tran, 0.5e-9).value()[0].text == "650mV");
  CHECK(sim::op_annotations(tran, 2e-9).error().code == "SIM-PROBE-006");
  CHECK(sim::op_annotations(completed("", {}, {vec("out")}), 0.0).error().code == "SIM-PROBE-007");
}

TEST_CASE("Operating-point labels have 3 significant digits",
          "[cap:simulation-ui-and-crossprobe][req:Operating-point annotation]") {
  CHECK(sim::format_op_voltage(1.2) == "1.20V");
  CHECK(sim::format_op_voltage(0.65) == "650mV");
  CHECK(sim::format_op_voltage(0.9996) == "1.00V");
  CHECK(sim::format_op_voltage(-3.3) == "-3.30V");
  CHECK(sim::format_op_voltage(0.0) == "0.00V");
  CHECK(sim::format_op_voltage(12.345) == "12.3V");
  CHECK(sim::format_op_voltage(1e-6) == "1.00uV");
  CHECK(sim::format_op_voltage(999.6) == "1.00kV");
  CHECK(sim::format_op_voltage(0.0123) == "12.3mV");
}

// M9 R7 integration (task 16.2): the schematic branch of probe_vectors went
// to CORE-NOTIMPL-009 before; it now finds the net's vector by its
// schem::vector_name.
TEST_CASE("Probe a schematic net", "[cap:schematic-simulation-integration][req:Waveform cross-probing]") {
  const sim::Job job = completed("tb", {}, {vec("time"), vec("v(out)"), vec("in")});
  sim::ProbeTarget t;
  t.kind = sim::ProbeTarget::Kind::schematic_net;
  t.name = "OUT";
  const auto out = sim::probe_vectors(job, t);
  REQUIRE(out.ok());
  CHECK(out.value().vectors == std::vector<std::string>{"v(out)"});
  CHECK_FALSE(out.value().entry.has_value());
  CHECK(sim::probe(job, t).value() == 1);
  t.name = "in";
  CHECK(sim::probe_vectors(job, t).value().vectors == std::vector<std::string>{"in"});
  t.name = "nosuch";
  const auto none = sim::probe_vectors(job, t);
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "SIM-PROBE-009");
  CHECK(none.error().text == "Net nosuch was not saved in this run");
}
