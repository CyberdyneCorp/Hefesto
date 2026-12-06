// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Waveform cross-probing (capability simulation-ui-and-crossprobe
// "Highlighting the layout net of a trace", "Probing a layout net";
// openspec/changes/m9-lvs-simulation tasks 16.2, 17.2, M9 R10): a selected
// trace highlights its layout net on the highlight layer, a current trace
// highlights nothing, and the layout probe carries the selected paint's type
// (the round-7 open item).

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

#include "../select/select_fixture.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/shell/waveform_probe.hpp"

using namespace hefesto;
using namespace hefesto::shell;
using hefesto::select::test::MtTech;

#define HIGHLIGHT_REQ "[cap:simulation-ui-and-crossprobe][req:Highlighting the layout net of a trace]"
#define PROBE_REQ "[cap:simulation-ui-and-crossprobe][req:Probing a layout net]"

namespace {

/// `inv` with net `Y` as metal1 (0,0)-(10,10), and an unrelated metal1 at
/// (50,0)-(60,10).
struct Layout {
  editor::EditorState editor;
  db::CellDef* inv = nullptr;
};

void build(Layout& l, const MtTech& mt) {
  l.editor.technology = mt.tech;
  auto inv = l.editor.cells.create("inv", mt.tech->plane_count());
  REQUIRE(inv.ok());
  l.inv = inv.value();
  hefesto::select::test::paint(*l.inv, mt, db::Rect{0, 0, 10, 10}, mt.m1);
  hefesto::select::test::paint(*l.inv, mt, db::Rect{50, 0, 60, 10}, mt.m1);
  db::recompute_bbox(*l.inv);
}

sim::Job job_of_inv() {
  sim::Job job;
  job.id = "job-1";
  job.state = sim::JobState::completed;
  job.dut = "inv";
  sim::NetNameEntry y;
  y.layout_name = "Y";
  y.spice_name = "Y";
  y.sim_name = "xdut.out";
  y.point = sim::LayoutPoint{{}, db::Point{5, 5}};
  job.names = std::make_shared<const sim::NetNameMap>(std::vector<sim::NetNameEntry>{y});
  return job;
}

}  // namespace

TEST_CASE("Trace to layout", HIGHLIGHT_REQ) {
  HEFESTO_SELECT_MT(mt);
  Layout l;
  build(l, mt);
  const sim::Job job = job_of_inv();
  const TraceHighlight h = trace_layout_highlight(job, "v(xdut.out)", *l.inv, *mt.tech, true);
  CHECK_FALSE(h.warning);
  CHECK(h.areas == std::vector<db::Rect>{db::Rect{0, 0, 10, 10}});
  CHECK(h.message == "Net Y (v(xdut.out))");
}

TEST_CASE("Current trace has no layout net", HIGHLIGHT_REQ) {
  HEFESTO_SELECT_MT(mt);
  Layout l;
  build(l, mt);
  const sim::Job job = job_of_inv();
  const TraceHighlight h = trace_layout_highlight(job, "@m.xdut.m1[id]", *l.inv, *mt.tech, true);
  CHECK(h.warning);
  CHECK(h.areas.empty());
  CHECK(h.message == "No layout net for @m.xdut.m1[id]");
}

TEST_CASE("A window rooted at another cell highlights nothing", HIGHLIGHT_REQ) {
  HEFESTO_SELECT_MT(mt);
  Layout l;
  build(l, mt);
  auto top = l.editor.cells.create("top", mt.tech->plane_count());
  REQUIRE(top.ok());
  const TraceHighlight h = trace_layout_highlight(job_of_inv(), "xdut.out", *top.value(), *mt.tech, true);
  CHECK(h.areas.empty());
  CHECK(h.message == "Net Y of inv is not in the shown layout top");
}

TEST_CASE("The layout probe names the node on the selected paint's type", PROBE_REQ) {
  HEFESTO_SELECT_MT(mt);
  Layout l;
  build(l, mt);
  const std::string type = selected_paint_type(*l.inv, db::Point{5, 5}, *mt.tech);
  CHECK(type == std::string{mt.tech->type_name(mt.m1)});
  CHECK(selected_paint_type(*l.inv, db::Point{30, 5}, *mt.tech).empty());
  const sim::ProbeTarget target = layout_probe_target(*l.inv, db::Rect{0, 0, 10, 10}, type, sim::NodeNaming{});
  CHECK(target.kind == sim::ProbeTarget::Kind::layout_net);
  CHECK(target.layout.root == l.inv);
  CHECK(target.layout.point.point == db::Point{5, 5});
  CHECK(target.layout.type == type);
}
