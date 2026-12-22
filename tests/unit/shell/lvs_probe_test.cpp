// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probe highlights of the desktop's LVS result browser and the LVS
// state the browser shares with the status chip
// (openspec/changes/m9-lvs-simulation task 17.2; SHELL, M9 R9): the places
// an `lvs probe` left in lvs::Session::probe are drawn on the M2 highlight
// layer after the command, a net of a flattened instance through its use
// path, with the box the view zooms to; `lvs probe clear`; places outside
// the shown root; the schematic `hilight` lines; a layout or schematic
// input edit makes the chip `LVS stale`; the Schematic tab's `Run LVS`
// line; and the Console panel's `lvs` during a run asks to replace it
// (hold_filter, decision R3-11). The netgen-compat setting changes none of
// it. Every layout and netlist is Hefesto-authored.
//
// Owner: SHELL (M9 R9).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "../select/select_fixture.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/run_host.hpp"
#include "hefesto/schem/session.hpp"
#include "hefesto/shell/lvs_probe.hpp"
#include "hefesto/shell/lvs_status.hpp"
#include "hefesto/shell/tcl_console.hpp"

using namespace hefesto;
using namespace hefesto::shell;
using hefesto::select::test::MtTech;

namespace {

/// `top` holds instance `x1` of `nand2` at (100, 0); in `nand2`, net `n3`
/// is the metal1 at (0,0)-(10,10) and an unrelated metal1 sits at
/// (50,0)-(60,10).
struct Layout {
  editor::EditorState editor;
  db::CellDef* top = nullptr;
  db::CellDef* nand2 = nullptr;
};

void build(Layout& l, const MtTech& mt) {
  l.editor.technology = mt.tech;
  auto top = l.editor.cells.create("top", mt.tech->plane_count());
  auto nand2 = l.editor.cells.create("nand2", mt.tech->plane_count());
  REQUIRE(top.ok());
  REQUIRE(nand2.ok());
  l.top = top.value();
  l.nand2 = nand2.value();
  hefesto::select::test::paint(*l.nand2, mt, db::Rect{0, 0, 10, 10}, mt.m1);
  hefesto::select::test::paint(*l.nand2, mt, db::Rect{50, 0, 60, 10}, mt.m1);
  db::PlaceOptions o;
  o.id = "x1";
  o.transform = db::translation(100, 0);
  REQUIRE(db::place(*l.top, *l.nand2, o).ok());
  db::recompute_bbox(*l.top);
  REQUIRE(l.editor.windows.open(l.top, view::ScreenRect{0, 0, 499, 499}).ok());
}

lvs::LayoutRef place(std::vector<std::string> use_path, db::Point point, std::string cell = {},
                     std::string type = {}) {
  lvs::LayoutRef ref;
  ref.use_path = std::move(use_path);
  ref.point = point;
  ref.cell = std::move(cell);
  ref.type = std::move(type);
  return ref;
}

/// What `lvs probe net 1 /x1/n3` leaves in the session (LVSCMD's probe()).
void leave_probe(lvs::Session& session, lvs::ObjectRef::Kind kind, std::string name,
                 std::vector<lvs::LayoutRef> layout) {
  lvs::ProbeResult probe;
  probe.request.kind = kind;
  probe.request.circuit = 1;
  probe.request.name = std::move(name);
  probe.layout = std::move(layout);
  session.probe = probe;
  ++session.probe_generation;
}

lvs::LvsResult match_of(const std::string& cell) {
  lvs::LvsResult r;
  lvs::PairResult p;
  p.cell1 = cell;
  p.cell2 = cell;
  p.status = lvs::PairStatus::match;
  r.pairs.push_back(p);
  r.clean = true;
  return r;
}

}  // namespace

TEST_CASE("Highlight unmatched net",
          "[cap:lvs-command][req:Cross-probing][cap:ui-feedback-and-highlights][req:Highlight layer and clients]") {
  HEFESTO_SELECT_MT(mt);
  Layout l;
  build(l, mt);
  LvsShellLink link{l.editor, nullptr, nullptr};

  // GIVEN fragment `Net: /x1/n3` in the layout circuit, WHEN the user taps
  // it (the browser runs `lvs probe net 1 /x1/n3`), THEN the paint of n3
  // inside x1 is highlighted and the view zooms to its bounding box.
  leave_probe(l.editor.lvs, lvs::ObjectRef::Kind::net, "/x1/n3", {place({"x1"}, db::Point{5, 5}, "", "metal1")});
  CHECK(link.sync_probe());
  const LvsProbeView& view = link.probe_view();
  CHECK(view.active);
  CHECK(view.areas == 1);
  REQUIRE(view.zoom);
  CHECK(*view.zoom == db::Rect{100, 0, 110, 10});
  CHECK(lvs_zoom_command(*view.zoom) == "box values 100i 0i 110i 10i; findbox zoom");
  CHECK(view.message == "Net /x1/n3: 1 area highlighted");
  CHECK(link.highlight().areas() == std::vector<db::Rect>{db::Rect{100, 0, 110, 10}});
  CHECK_FALSE(link.sync_probe());  // nothing new

  // The `lvs-probe` client draws it on the window's highlight layer.
  const view::LayoutWindow* window = l.editor.windows.current();
  REQUIRE(window != nullptr);
  const auto names = l.editor.highlights.client_names();
  CHECK(std::find(names.begin(), names.end(), std::string{kLvsProbeClient}) != names.end());
  const display::HighlightScene scene = l.editor.highlights.build(l.editor, *window);
  const bool drawn = std::any_of(scene.items.begin(), scene.items.end(), [](const display::HighlightItem& item) {
    return item.shape == display::HighlightShape::outline && item.rect == db::Rect{100, 0, 110, 10};
  });
  CHECK(drawn);
  CHECK(l.editor.highlights.has_pending());  // the windows redraw the area

  // `lvs probe clear`
  l.editor.lvs.probe.reset();
  ++l.editor.lvs.probe_generation;
  link.after_update();  // the post-command update draws it
  CHECK_FALSE(link.probe_view().active);
  CHECK(link.highlight().areas().empty());
}

TEST_CASE("A top-pair place is drawn only on the run's top cell", "[cap:lvs-command][req:Cross-probing]") {
  // Regression (M9 R9 review): a top-pair place (empty cell) was mapped onto
  // whatever layout cell was shown, while a subcell-pair place was withheld.
  HEFESTO_SELECT_MT(mt);
  Layout l;
  build(l, mt);
  LvsShellLink link{l.editor, nullptr, nullptr};
  leave_probe(l.editor.lvs, lvs::ObjectRef::Kind::net, "/x1/n3", {place({"x1"}, db::Point{5, 5}, "", "metal1")});
  l.editor.lvs.probe->layout_top = "other";  // the run compared cell `other`; `top` is shown
  CHECK(link.sync_probe());
  CHECK(link.probe_view().areas == 0);
  CHECK(link.probe_view().not_shown == 1);
  CHECK(link.highlight().areas().empty());
  leave_probe(l.editor.lvs, lvs::ObjectRef::Kind::net, "/x1/n3", {place({"x1"}, db::Point{5, 5}, "", "metal1")});
  l.editor.lvs.probe->layout_top = "top";  // the run's top cell is shown
  CHECK(link.sync_probe());
  CHECK(link.probe_view().areas == 1);
}

TEST_CASE("A probe outside the shown layout highlights nothing", "[cap:lvs-command][req:Cross-probing]") {
  HEFESTO_SELECT_MT(mt);
  Layout l;
  build(l, mt);
  LvsShellLink link{l.editor, nullptr, nullptr};
  // A place of a subcell pair (its use path starts at `nand2`), while `top` is shown.
  leave_probe(l.editor.lvs, lvs::ObjectRef::Kind::net, "n3", {place({}, db::Point{5, 5}, "nand2")});
  CHECK(link.sync_probe());
  CHECK(link.probe_view().areas == 0);
  CHECK(link.probe_view().not_shown == 1);
  CHECK_FALSE(link.probe_view().zoom);
  CHECK(link.probe_view().message == "Net n3: not in the shown layout");
  // No layout place at all (a schematic object without a partner).
  leave_probe(l.editor.lvs, lvs::ObjectRef::Kind::device, "M7", {});
  CHECK(link.sync_probe());
  CHECK(link.probe_view().message == "Device M7: no layout counterpart");
  // A device probe highlights the device's own region, not its whole net.
  leave_probe(l.editor.lvs, lvs::ObjectRef::Kind::device, "M1", {place({"x1"}, db::Point{55, 5})});
  CHECK(link.sync_probe());
  CHECK(link.highlight().areas() == std::vector<db::Rect>{db::Rect{150, 0, 160, 10}});
}

TEST_CASE("Use paths resolve through arrays", "[cap:lvs-command][req:Cross-probing]") {
  HEFESTO_SELECT_MT(mt);
  Layout l;
  build(l, mt);
  CHECK(use_path_transform(*l.top, {}) == db::kIdentity);
  CHECK(use_path_transform(*l.top, {"x1"}) == db::translation(100, 0));
  CHECK_FALSE(use_path_transform(*l.top, {"x9"}));
  db::PlaceOptions o;
  o.id = "xa";
  o.array = db::ArrayInfo{0, 3, 0, 0, 20, 0};
  REQUIRE(db::place(*l.top, *l.nand2, o).ok());
  const auto element = use_path_transform(*l.top, {"xa[2]"});
  REQUIRE(element);
  CHECK(db::apply(*element, db::Point{0, 0}) == db::Point{40, 0});
  const LvsProbeAreas none =
      lvs_probe_areas(*l.top, *mt.tech, lvs::ObjectRef::Kind::net, {place({"x1"}, db::Point{30, 30})}, true);
  CHECK(none.areas.empty());
  CHECK(none.unresolved == 1);
  CHECK(lvs_probe_command(lvs::ObjectRef::Kind::pin, 2, "A", "nand2") == "lvs probe pin 2 A nand2");
}

TEST_CASE("A probed schematic place is highlighted in the Schematic tab", "[cap:lvs-command][req:Cross-probing]") {
  schem::Document doc;
  doc.wires.resize(4);
  const netlist::SchematicRef wire{"inv.sch", schem::ObjectRef{schem::ObjectKind::wire, 3}};
  CHECK(schematic_probe_lines(wire, doc) ==
        std::vector<std::string>{"schematic hilight clear", "schematic hilight wire 3"});
  doc.wires.resize(2);
  CHECK(schematic_probe_lines(wire, doc).empty());  // not in this document
  doc.instances.push_back(schem::InstanceRecord{"inv.sym", {}, 0, 0, "name=x1"});
  CHECK(schematic_probe_lines(netlist::SchematicRef{"inv.sch", {schem::ObjectKind::instance, 0}}, doc) ==
        std::vector<std::string>{"schematic hilight clear", "schematic hilight instance x1"});
}

TEST_CASE("A schematic place is shown only in its own document", "[cap:lvs-command][req:Cross-probing]") {
  // Regression (M9 R9 review): the desktop matched the probed schematic by
  // file name alone, so a place of a/inv.sch was highlighted in b/inv.sch.
  const netlist::SchematicRef ref{"/w/a/inv.sch", schem::ObjectRef{schem::ObjectKind::wire, 0}};
  CHECK(same_schematic(ref, "/w/a/inv.sch"));
  CHECK(same_schematic(ref, "/w/b/../a/./inv.sch"));
  CHECK_FALSE(same_schematic(ref, "/w/b/inv.sch"));
  CHECK_FALSE(same_schematic(ref, ""));
}

TEST_CASE("A place in another schematic opens that file first", "[cap:lvs-command][req:Cross-probing]") {
  // M9 R10 (round-9 gap): the Schematic tab descends to the place's file
  // (`schematic open`) instead of leaving it unhighlighted.
  const netlist::SchematicRef ref{"/w/a/sub inv.sch", schem::ObjectRef{schem::ObjectKind::wire, 0}};
  CHECK(schematic_open_line(ref, "/w/top.sch") == std::optional<std::string>{"schematic open {/w/a/sub inv.sch}"});
  CHECK(schematic_open_line(ref, "") == std::optional<std::string>{"schematic open {/w/a/sub inv.sch}"});
  CHECK_FALSE(schematic_open_line(ref, "/w/a/sub inv.sch"));
  CHECK_FALSE(schematic_open_line(netlist::SchematicRef{"", ref.object}, "/w/top.sch"));
}

TEST_CASE("Edit after a match", "[cap:lvs-command][req:LVS status chip]") {
  // GIVEN the chip shows `LVS match` for the shown cell, WHEN the user
  // paints metal1 in it, THEN the chip shows `LVS stale`.
  HEFESTO_SELECT_MT(mt);
  Layout l;
  build(l, mt);
  l.editor.lvs.last_results["top"] = match_of("top");
  l.editor.lvs.layout_cells["top"] = {"top", "nand2"};
  l.editor.lvs.last_document = "top";
  LvsShellLink link{l.editor, nullptr, nullptr};
  CHECK(link.chip().text == "LVS match");
  CHECK(link.core_chip().state == lvs::ChipState::match);
  CHECK(link.shown_document() == "top");
  REQUIRE(link.shown_result() != nullptr);
  l.editor.edit_cell = l.top;
  link.after_update();  // takes the mark
  hefesto::select::test::paint(*l.top, mt, db::Rect{0, 0, 5, 5}, mt.m1);
  REQUIRE(l.editor.undo.close_step("paint metal1"));  // the paint's step moves the undo mark
  link.after_update();
  CHECK(link.chip().text == "LVS stale");
}

TEST_CASE("A schematic input edit makes the chip stale", "[cap:lvs-command][req:LVS status chip]") {
  lvs::Session session;
  session.last_results["inv"] = match_of("inv");
  session.inputs["inv"] = {lvs::Session::InputStamp{"/work/project/inv.sch", std::nullopt}};
  CHECK(lvs::status_chip(session, "inv", nullptr).text == "LVS match");
  schem::Session schematics;
  schem::OpenDocument open;
  open.id = 1;
  open.document.path = "/work/project/inv.sch";
  schematics.documents.push_back(open);
  LvsSchematicWatch watch{session};
  CHECK(watch.note_update(schematics) == 0);  // first sight: recorded only
  CHECK(watch.note_update(schematics) == 0);  // nothing moved
  schematics.edit.histories[1].records.push_back(std::make_shared<schem::UndoRecord>());
  schematics.edit.histories[1].position = 1;
  CHECK(watch.note_update(schematics) == 1);  // an edit of inv.sch, not saved
  CHECK(lvs::status_chip(session, "inv", nullptr).text == "LVS stale");
  schematics.edit.histories[1].position = 0;  // undo: still stale (a new run clears it)
  CHECK(watch.note_update(schematics) == 0);
  CHECK(session.changed.count("inv") == 1);
}

TEST_CASE("Run LVS from the Schematic tab", "[cap:lvs-command][req:LVS status chip]") {
  // The schematic LVS command (SCHEM, M9 R9): the active schematic, its PDK's setup by default.
  CHECK(schematic_lvs_line("inv", "/p/inv.sch") == "schematic lvs -layout inv");
  CHECK(schematic_lvs_line("my inv", "/my designs/inv.sch", "sky130A") == "schematic lvs -layout {my inv} sky130A");
  CHECK_FALSE(schematic_lvs_line("", "/p/inv.sch"));
  CHECK_FALSE(schematic_lvs_line("inv", ""));
}

namespace {

class BusyEvaluator final : public ConsoleEvaluator {
 public:
  bool complete(std::string_view /*text*/) override { return true; }
  ConsoleEvaluation evaluate(std::string_view command) override {
    evaluated.emplace_back(command);
    return ConsoleEvaluation{cmd::CommandResult::success(), false, std::nullopt, {}};
  }
  void interrupt() noexcept override {}
  [[nodiscard]] std::size_t undo_steps() const override { return 0; }
  [[nodiscard]] bool busy() const override { return busy_now; }

  bool busy_now = true;
  std::vector<std::string> evaluated;
};

const std::vector<std::string>& no_history() {
  static const std::vector<std::string> kEmpty;
  return kEmpty;
}

}  // namespace

TEST_CASE("Console lvs during a run asks to replace it", "[cap:lvs-command][req:Execution model]") {
  // Regression (round-4 open item): the Console panel held an `lvs` typed
  // while a run was in progress and ran it afterwards, instead of asking to
  // replace the running run as the command bar does (decision R3-11).
  BusyEvaluator evaluator;  // an LVS run is in progress (external busy)
  TclConsole console{evaluator, []() -> const std::vector<std::string>& { return no_history(); }};
  lvs::Session session;
  session.running = "inv";
  int asked = 0;
  LvsReplaceFlow flow{session, [&](const PromptDialog&) {
                        ++asked;
                        return false;  // Keep running
                      }};
  console.hold_filter = [&](const std::string& line) { return flow.offer(line) != LvsLineAction::run; };
  console.set_input("lvs inv.spice inv.sch");
  CHECK(console.press_return(false) == ConsoleReturn::queued);
  CHECK(asked == 1);
  CHECK(console.held() == 0);  // taken, not held
  console.set_input("box 0 0 1 1");
  (void)console.press_return(false);
  CHECK(asked == 1);           // not an lvs line: no question
  CHECK(console.held() == 1);  // other lines still wait behind the run
  evaluator.busy_now = false;
  session.running.reset();
  CHECK(console.run_held() == 1);
  CHECK(evaluator.evaluated == std::vector<std::string>{"box 0 0 1 1"});  // the kept-run lvs never ran
}
