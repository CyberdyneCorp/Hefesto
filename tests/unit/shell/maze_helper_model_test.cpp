// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze helper panel's view model (openspec/changes/m10-plot-route task
// 13.3; board docs/design/mockups/MazeHelper.dc.html; scripting-auxiliary-
// tools "Netlist maze-routing script"). The first cases drive a real scmos
// session through the project's interpreter, as the panel does: the
// netlist tests/data/shell/maze_helper.net over tests/data/shell/
// maze_helper.mag (Magic's scmos.tech from $HEFESTO_SCMOS_TECH or the
// reference build; skipped without it). The others use a scripted host for
// the script's command sequences and the per-mode branch points.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/shell/core_command_sink.hpp"
#include "hefesto/shell/gui_script.hpp"
#include "hefesto/shell/manager_views.hpp"
#include "hefesto/shell/maze_helper_model.hpp"
#include "hefesto/ui/line.hpp"
#include "shell_fixture.hpp"

using namespace hefesto;
using namespace hefesto::shell;
namespace fs = std::filesystem;

#define HELPER_REQ "[cap:scripting-auxiliary-tools][req:Netlist maze-routing script]"

namespace {

std::string read_text(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

fs::path scmos_tech() {
  if (const char* env = std::getenv("HEFESTO_SCMOS_TECH"); env != nullptr && fs::exists(env)) return env;
#ifdef HEFESTO_SCMOS_TECH_GENERATED
  if (fs::exists(HEFESTO_SCMOS_TECH_GENERATED)) return HEFESTO_SCMOS_TECH_GENERATED;
#endif
  const fs::path cached = fs::path(HEFESTO_SOURCE_DIR) / ".cache" / "golden" / "scmos.tech";
  return fs::exists(cached) ? cached : fs::path{};
}

fs::path data(std::string_view name) {
  return fs::path(HEFESTO_SOURCE_DIR) / "tests" / "data" / "shell" / std::string{name};
}

/// The panel's host over a desktop core session: each command is a Tcl line
/// in the project's interpreter (run_gui_script, as run_script_action).
struct SessionHost final : MazeHelperHost {
  CoreSession& core;
  std::vector<std::string> lines;
  std::vector<std::pair<std::string, bool>> printed;

  explicit SessionHost(CoreSession& c) : core(c) {}
  cmd::CommandResult run(const std::vector<std::string>& words) override {
    lines.push_back(command_line(words));
    auto r = run_gui_script(core.editor(), core.dispatcher(), lines.back());
    return r;
  }
  void print(const std::string& text, bool error) override { printed.emplace_back(text, error); }

  [[nodiscard]] std::vector<std::string> routes() const {
    std::vector<std::string> out;
    for (const std::string& l : lines) {
      if (l.starts_with("iroute route")) out.push_back(l);
    }
    return out;
  }
};

/// A desktop session with Magic's scmos technology and maze_helper.mag
/// loaded, editable, in a window.
struct ScmosSession {
  CoreSession core{platform::PortableOptions{.storage_root = "/app", .pdk_roots = {}, .in_memory = true,
                                             .inline_tasks = true}};

  explicit ScmosSession(const fs::path& tech, bool magic_compat = true) {
    core.project().compat.magic_compat = magic_compat;
    (void)test::bind_interpreter(core);
    REQUIRE(core.files().create_directories("/work").ok());
    REQUIRE(core.files().write_atomic("/work/scmos.tech", read_text(tech)).ok());
    REQUIRE(core.files().write_atomic("/work/top.mag", read_text(data("maze_helper.mag"))).ok());
    ok("tech load /work/scmos -noprompt");
    ok("load /work/top");
    editor::EditorState& e = core.editor();
    db::CellDef* def = e.cells.find("top");
    REQUIRE(def != nullptr);
    if (e.windows.current() == nullptr) REQUIRE(e.windows.open_frame(def).ok());
    def->flags().no_edit = false;  // in-memory files load read-only
    e.edit_cell = def;
    e.edit_root = def;
    e.edit_transform = db::kIdentity;
    e.box_root = def;
  }

  void ok(std::string_view line) {
    for (auto& r : hefesto::ui::run_command_line(core.dispatcher(), line, cmd::Origin::gui)) {
      INFO(line << " -> " << (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
      REQUIRE(r.ok());
    }
  }

  [[nodiscard]] const tech::Technology& s_tech() { return *core.editor().technology; }

  [[nodiscard]] bool has_paint_between_pins() {
    // metal1 painted by a route between A (0..4) and B (100..104) on y 0..4.
    const db::CellDef* def = core.editor().cells.find("top");
    bool found = false;
    for (std::size_t p = 0; p < def->plane_count() && !found; ++p) {
      def->plane(static_cast<tech::PlaneId>(p))
          .enumerate(db::Rect{40, -20, 60, 24}, tech::TypeMask::all(), [&](const db::TileView& v) {
            const std::string_view name = s_tech().type_name(v.type);
            found = found || name == "metal1" || name == "metal2" || name == "m2contact";
            return !found;
          });
    }
    return found;
  }
};

/// A host that answers from a script: each command's words joined by
/// spaces looks up its answer (empty value otherwise).
struct ScriptedHost final : MazeHelperHost {
  std::map<std::string, std::deque<cmd::Value>> answers;
  std::vector<std::string> lines;
  std::vector<std::pair<std::string, bool>> printed;
  std::function<bool()> interrupt;

  cmd::CommandResult run(const std::vector<std::string>& words) override {
    std::string line;
    for (const std::string& w : words) line += (line.empty() ? "" : " ") + w;
    lines.push_back(line);
    auto it = answers.find(line);
    if (it == answers.end() || it->second.empty()) return cmd::CommandResult::success();
    cmd::Value v = it->second.front();
    if (it->second.size() > 1) it->second.pop_front();
    return cmd::CommandResult::success(std::move(v));
  }
  void print(const std::string& text, bool error) override { printed.emplace_back(text, error); }
  bool interrupt_requested() override { return interrupt && interrupt(); }

  void answer(const std::string& line, cmd::Value value) { answers[line].push_back(std::move(value)); }
  void route(const std::string& from, const std::string& to, const std::string& result) {
    answer("iroute route -slabel " + from + " -dlabel " + to + " -timeout 3", cmd::Value{result});
  }
  [[nodiscard]] std::size_t count(std::string_view prefix) const {
    return static_cast<std::size_t>(
        std::count_if(lines.begin(), lines.end(), [prefix](const std::string& l) { return l.starts_with(prefix); }));
  }
};

std::vector<std::string> texts(const std::vector<MazeNet>& nets) {
  std::vector<std::string> out;
  for (const MazeNet& n : nets) out.push_back(net_text(n.pins));
  return out;
}


fs::path temp_dir() {
  std::random_device rd;
  fs::path dir = fs::temp_directory_path() / ("hefesto-maze-helper-" + std::to_string(rd()) + std::to_string(rd()));
  fs::create_directories(dir);
  return dir;
}

}  // namespace

// --- a real scmos session -------------------------------------------------------------------

TEST_CASE("Helper net with one pin", HELPER_REQ) {
  const fs::path tech = scmos_tech();
  if (tech.empty()) SKIP("no scmos technology ($HEFESTO_SCMOS_TECH or the reference build)");
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ScmosSession s{tech, compat};
    SessionHost host{s.core};
    MazeHelperModel model{compat};
    REQUIRE(model.load_netlist(data("maze_helper.net"), host));
    CHECK(model.netlist_label() == "maze_helper.net");
    // Loading verifies every net quietly: nothing is routed yet.
    CHECK(texts(model.nets(MazeList::unrouted)) == std::vector<std::string>{"{A B}", "{C}", "{D E F}"});
    CHECK(model.nets(MazeList::routed).empty());
    CHECK(host.printed.empty());
    // GIVEN n1 (pins A, B) and n2 (pin C only) selected in the unrouted list
    model.set_selected(MazeList::unrouted, 0, true);
    model.set_selected(MazeList::unrouted, 1, true);
    host.lines.clear();
    // WHEN the user runs Route
    const MazeRouteReport report = model.route(host);
    // THEN n2 stays in the unrouted list with a console note, and n1 is routed as a chain
    CHECK(host.routes() == std::vector<std::string>{"iroute route -slabel A -dlabel B -timeout 3"});
    CHECK(report.routed == 1);
    CHECK(report.one_pin == 1);
    CHECK(texts(model.nets(MazeList::routed)) == std::vector<std::string>{"{A B}"});
    CHECK(texts(model.nets(MazeList::unrouted)) == std::vector<std::string>{"{C}", "{D E F}"});
    CHECK(model.nets(MazeList::unrouted).front().one_pin);
    REQUIRE(host.printed.size() == 1);
    CHECK(host.printed.front() == std::make_pair(std::string{"Net {C} has fewer than two pins; left unrouted."}, true));
    CHECK(model.view().unrouted.front().warning);
    CHECK(s.has_paint_between_pins());
    // routenet turns DRC off for the run and back on (mazeroute.tcl:480-481, 537).
    CHECK(host.lines.front() == "drc status");
  }
}

TEST_CASE("the maze helper routes a chain, verifies it and rips it up on scmos", HELPER_REQ) {
  const fs::path tech = scmos_tech();
  if (tech.empty()) SKIP("no scmos technology ($HEFESTO_SCMOS_TECH or the reference build)");
  ScmosSession s{tech};
  SessionHost host{s.core};
  MazeHelperModel model;
  REQUIRE(model.load_netlist(data("maze_helper"), host));  // the .net fallback
  model.select_all(MazeList::unrouted);
  model.set_selected(MazeList::unrouted, 1, false);  // not {C}
  (void)model.route(host);
  CHECK(host.routes() == std::vector<std::string>{"iroute route -slabel A -dlabel B -timeout 3",
                                                  "iroute route -slabel D -dlabel E -timeout 3",
                                                  "iroute route -slabel E -dlabel F -timeout 3"});
  REQUIRE(texts(model.nets(MazeList::routed)) == std::vector<std::string>{"{A B}", "{D E F}"});
  // Verify prints VERIFIED for {A B} and keeps it routed.
  host.printed.clear();
  model.select_only(MazeList::routed, 0);
  model.verify(host);
  CHECK(host.printed == std::vector<std::pair<std::string, bool>>{{"VERIFIED", false}});
  CHECK(texts(model.nets(MazeList::routed)).front() == "{A B}");
  // A reloaded netlist moves the routed net right by the quiet verify.
  REQUIRE(model.load_netlist(data("maze_helper.net"), host));
  CHECK(texts(model.nets(MazeList::routed)).front() == "{A B}");
  // Rip up deletes the net (its paint and labels, as ripupnet's `delete`) and moves it back.
  model.select_only(MazeList::routed, 0);
  model.rip_up(host);
  CHECK(texts(model.nets(MazeList::unrouted)).back() == "{A B}");
  CHECK_FALSE(s.has_paint_between_pins());
}

// Regression (macOS sign-off 2026-12-04): Select all, Route, Select all
// (Routed), Verify reported {D E F} as not connected: the net selection from
// D's metal1 stopped where the route's m2contact abuts it.
TEST_CASE("Verify passes every net Route just connected through contacts", HELPER_REQ) {
  const fs::path tech = scmos_tech();
  if (tech.empty()) SKIP("no scmos technology ($HEFESTO_SCMOS_TECH or the reference build)");
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    ScmosSession s{tech, compat};
    SessionHost host{s.core};
    MazeHelperModel model{compat};
    REQUIRE(model.load_netlist(data("maze_helper.net"), host));
    model.select_all(MazeList::unrouted);
    (void)model.route(host);
    REQUIRE(texts(model.nets(MazeList::routed)) == std::vector<std::string>{"{A B}", "{D E F}"});
    model.select_all(MazeList::routed);
    host.printed.clear();
    model.verify(host);
    CHECK(host.printed == std::vector<std::pair<std::string, bool>>{{"VERIFIED", false}, {"VERIFIED", false}});
    CHECK(texts(model.nets(MazeList::routed)) == std::vector<std::string>{"{A B}", "{D E F}"});
  }
}

// --- the script's command sequences ---------------------------------------------------------

TEST_CASE("a failed net goes back where the selection started, first pin last", HELPER_REQ) {
  ScriptedHost host;
  MazeHelperModel model;
  model.load_netlist_text(" h\nx\ny\n\nVDD\np1/s\nn2/s\np3/s\n\nq\nr\n", "inv.net", host);
  host.lines.clear();
  host.answer("drc status", cmd::Value{1});
  host.route("VDD", "p1/s", "Route success");
  host.route("p1/s", "n2/s", "Route unroutable");
  host.route("q", "r", "Route already routed");
  model.set_selected(MazeList::unrouted, 1, true);
  model.set_selected(MazeList::unrouted, 2, true);
  const MazeRouteReport report = model.route(host);
  CHECK(report.failed == 1);
  CHECK(report.routed == 1);
  CHECK(texts(model.nets(MazeList::unrouted)) == std::vector<std::string>{"{x y}", "{p1/s n2/s p3/s VDD}"});
  CHECK(texts(model.nets(MazeList::routed)) == std::vector<std::string>{"{q r}"});
  CHECK(host.lines.front() == "drc status");
  CHECK(host.lines[1] == "drc off");
  CHECK(host.lines.back() == "drc on");
  // No obstruction layers in the technology: no endpoint obstructions.
  CHECK(host.count("paint obsm") == 0);
  CHECK_FALSE(model.endpoints_obstructed());
  // Q-LEGACY-54: no parameter window; nothing in the view offers one.
  CHECK(model.view().netlist == "inv.net");
}

TEST_CASE("the panel's Interrupt ends the run after the current route", HELPER_REQ) {
  ScriptedHost host;
  MazeHelperModel model;
  model.load_netlist_text(" h\na\nb\nc\n\nd\ne\n", "f.net", host);
  // Pressed during the first route of each run (once a route was issued).
  host.interrupt = [&host] { return host.count("iroute route") > 0; };
  host.answers.clear();
  host.answer("iroute route -slabel a -dlabel b -timeout 3", cmd::Value{"Route interrupted"});
  model.select_all(MazeList::unrouted);
  host.lines.clear();
  // The first route fails (`Route interrupted`): the net is put back, the run ends.
  MazeRouteReport report = model.route(host);
  CHECK(report.interrupted);
  CHECK(host.count("iroute route") == 1);
  CHECK(texts(model.nets(MazeList::unrouted)) == std::vector<std::string>{"{b c a}", "{d e}"});
  // An accepted route with more of the chain to go: the net stays as it was.
  host.answers.clear();
  host.answer("iroute route -slabel b -dlabel c -timeout 3", cmd::Value{"Route best before interrupt"});
  model.clear_selection(MazeList::unrouted);
  model.set_selected(MazeList::unrouted, 0, true);
  model.set_selected(MazeList::unrouted, 1, true);
  host.lines.clear();
  report = model.route(host);
  CHECK(report.interrupted);
  CHECK(host.count("iroute route") == 1);
  CHECK(texts(model.nets(MazeList::unrouted)) == std::vector<std::string>{"{b c a}", "{d e}"});
  CHECK(model.nets(MazeList::routed).empty());
  CHECK(model.nets(MazeList::unrouted)[1].selected);  // not attempted: still selected
}

TEST_CASE("Verify moves a routed net that fails back and prints Magic's errors", HELPER_REQ) {
  ScriptedHost host;
  MazeHelperModel model;
  model.load_netlist_text(" h\nn7\nm2/d\n", "f.net", host);
  // The quiet verify at load: `goto n7` finds nothing; the net stays unrouted.
  CHECK(model.nets(MazeList::unrouted).size() == 1);
  CHECK(host.printed.empty());
  host.answer("goto n7", cmd::Value{"metal1"});
  // what -list: {paint} {labels: {text layer instance}} {cells}
  host.answer("what -list", cmd::Value{cmd::Value::List{cmd::Value{"metal1"}, cmd::Value{"{n7 metal1 {}} {x metal1 {}}"},
                                                        cmd::Value{""}}});
  model.select_all(MazeList::unrouted);
  model.verify(host, MazeList::unrouted, true);
  CHECK(host.printed == std::vector<std::pair<std::string, bool>>{
                            {"ERROR:  Net entry x in layout is not in the netlist!", true},
                            {"ERROR:  Net entry m2/d in netlist is not in the layout!", true}});
  CHECK(model.nets(MazeList::unrouted).size() == 1);
  CHECK(host.count("select more box metal1,connect") == 3);
}

TEST_CASE("Sort puts nets with more pins first, then the leftmost", HELPER_REQ) {
  const bool compat = GENERATE(true, false);
  INFO("magic-compat " << compat);
  ScriptedHost host;
  MazeHelperModel model(compat);
  model.load_netlist_text(" h\nb1\nb2\n\nt1\nt2\nt3\n\na1\na2\n", "f.net", host);
  // Only the two-pin nets tie, so only their pins are looked up: b at x 50, a at 10.
  host.answer("box values", cmd::Value{"50 0 54 4"});
  host.answer("box values", cmd::Value{"50 0 54 4"});
  host.answer("box values", cmd::Value{"10 0 14 4"});
  host.answer("box values", cmd::Value{"10 0 14 4"});
  host.lines.clear();
  model.sort(host);
  CHECK(texts(model.nets(MazeList::unrouted)) == std::vector<std::string>{"{t1 t2 t3}", "{a1 a2}", "{b1 b2}"});
  CHECK(host.count("goto t1") == 0);
  CHECK(host.count("goto b1") == 1);
  CHECK(host.count("goto a1") == 1);
  CHECK(host.lines.back() == (compat ? "box values" : "popbox"));  // OFF restores the box
}

TEST_CASE("regression: Sort with magic-compat ON looks nets up in Tcl's merge order", HELPER_REQ) {
  // Q-LEGACY-141. Sort ran `goto` on every pin of every net before sorting,
  // so the console lines and the final box differed from Magic's, whose
  // `lsort -command routecomp` calls getnetleft on both nets of each tied
  // comparison, in its merge sort's order. Four two-pin nets x, y, z, w:
  // Tcl merges (x,y), then (z,w), then the two pairs.
  ScriptedHost host;
  MazeHelperModel model(true);
  model.load_netlist_text(" h\nx1\nx2\n\ny1\ny2\n\nz1\nz2\n\nw1\nw2\n", "f.net", host);
  const std::map<std::string, std::string> at = {{"x", "40 0 44 4"}, {"y", "10 0 14 4"}, {"z", "30 0 34 4"},
                                                 {"w", "20 0 24 4"}};
  // The comparisons: (x,y) -> y x; (z,w) -> w z; (y,w) -> y; (x,w) -> w; (x,z) -> z x.
  for (const char* net : {"x", "y", "z", "w", "y", "w", "x", "w", "x", "z"}) {
    host.answer("box values", cmd::Value{at.at(net)});
    host.answer("box values", cmd::Value{at.at(net)});
  }
  host.lines.clear();
  model.sort(host);
  CHECK(texts(model.nets(MazeList::unrouted)) == std::vector<std::string>{"{y1 y2}", "{w1 w2}", "{z1 z2}", "{x1 x2}"});
  std::vector<std::string> gotos;
  for (const std::string& line : host.lines) {
    if (line.starts_with("goto ")) gotos.push_back(line.substr(5, 1));
  }
  CHECK(gotos == std::vector<std::string>{"x", "x", "y", "y", "z", "z", "w", "w", "y", "y", "w", "w", "x", "x",
                                          "w", "w", "x", "x", "z", "z"});
  CHECK(host.lines.back() == "box values");  // the box stays at z, Magic's last goto
}

TEST_CASE("Fence paints a ring around the top cell, then erases it", HELPER_REQ) {
  ScriptedHost host;
  MazeHelperModel model;
  host.answer("box values", cmd::Value{"-1 -1 101 51"});
  host.answer("box values", cmd::Value{"-11 -11 111 61"});
  model.fence(host);
  CHECK(model.fenced());
  CHECK(host.count("paint fence") == 4);
  CHECK(std::find(host.lines.begin(), host.lines.end(), "box values -11i 51i 111i 61i") != host.lines.end());
  CHECK(host.lines.front() == "pushbox");
  CHECK(host.lines.back() == "popbox");
  host.lines.clear();
  model.fence(host);
  CHECK_FALSE(model.fenced());
  CHECK(host.lines == std::vector<std::string>{"pushbox", "select top cell", "box grow c 12i", "erase fence",
                                               "popbox"});
}

TEST_CASE("endpoints are obstructed before routing when the technology has obs layers", HELPER_REQ) {
  ScriptedHost host;
  MazeHelperModel model;
  model.load_netlist_text(" h\nA\nu1/B\n", "f.net", host);
  host.lines.clear();
  host.answer("tech layers *", cmd::Value{"metal1 metal2 obsm1 obsm2"});
  host.answer("goto A", cmd::Value{"metal1"});
  host.answer("goto u1/B", cmd::Value{"metal1"});
  host.answer("tech drc width m2c", cmd::Value{"4"});
  host.route("A", "u1/B", "Route success");
  model.select_all(MazeList::unrouted);
  (void)model.route(host);
  CHECK(model.endpoints_obstructed());
  CHECK(host.count("paint obsm2") == 2);   // both pins
  CHECK(host.count("erase obsm2") == 2);   // the endpoint before, the pin after
  CHECK(std::find(host.lines.begin(), host.lines.end(), "box size 4i 4i") != host.lines.end());
}

TEST_CASE("a new netlist keeps the obstruction flag with magic-compat ON", HELPER_REQ) {
  // Magic's `set $Opts(preproutes) 0` sets another variable (mazeroute.tcl:170).
  ScriptedHost host;
  host.answer("tech layers *", cmd::Value{"obsm1"});
  MazeHelperModel model{true};
  model.load_netlist_text(" h\nA\nB\n", "f.net", host);
  model.select_all(MazeList::unrouted);
  (void)model.route(host);
  REQUIRE(model.endpoints_obstructed());
  model.load_netlist_text(" h\nC\nD\n", "g.net", host);
  CHECK(model.endpoints_obstructed());
}

TEST_CASE("a new netlist clears the obstruction flag with magic-compat OFF", HELPER_REQ) {
  ScriptedHost host;
  host.answer("tech layers *", cmd::Value{"obsm1"});
  MazeHelperModel model{false};
  model.load_netlist_text(" h\nA\nB\n", "f.net", host);
  model.select_all(MazeList::unrouted);
  (void)model.route(host);
  REQUIRE(model.endpoints_obstructed());
  model.load_netlist_text(" h\nC\nD\n", "g.net", host);
  CHECK_FALSE(model.endpoints_obstructed());
}

TEST_CASE("netlist lines with magic-compat ON: only an empty line separates nets", HELPER_REQ) {
  const auto nets = parse_netlist(" h\n# c\na\n  \nb\r\n\r\nc\rd", tools::NetLineRules::script);
  CHECK(nets == std::vector<std::vector<std::string>>{{"# c", "a", "  ", "b"}, {"c", "d"}});
}

TEST_CASE("netlist lines with magic-compat OFF: blank lines separate, # lines are comments", HELPER_REQ) {
  const auto nets = parse_netlist(" h\n# c\na\n#x\nb\n \t \nc\nd\n", tools::NetLineRules::netlist);
  CHECK(nets == std::vector<std::vector<std::string>>{{"a", "b"}, {"c", "d"}});
  ScriptedHost host;
  MazeHelperModel off{false};
  off.load_netlist_text(" h\na\n \nb\n", "f.net", host);
  CHECK(off.nets(MazeList::unrouted).size() == 2);
  MazeHelperModel on{true};
  on.load_netlist_text(" h\na\n \nb\n", "f.net", host);
  CHECK(on.nets(MazeList::unrouted).size() == 1);
}

TEST_CASE("Save failed… and Load failed… write and read the unrouted nets", HELPER_REQ) {
  const fs::path dir = temp_dir();
  ScriptedHost host;
  MazeHelperModel model;
  model.load_netlist_text(" h\nA\nY/a\n\nVDD\np1/s\n\nsp ace\nx\n", "inv.net", host);
  CHECK(model.default_failed_file() == "inv.failed");  // not the netlist (Magic overwrites it)
  CHECK(model.failed_text() == "A Y/a\nVDD p1/s\n{sp ace} x\n");
  REQUIRE(model.save_failed(dir / "inv.failed", host));
  MazeHelperModel other;
  REQUIRE(other.load_failed(dir / "inv", host));  // the .failed fallback
  CHECK(texts(other.nets(MazeList::unrouted)) == texts(model.nets(MazeList::unrouted)));
  CHECK(other.netlist_label() == (dir / "inv").string());
  // Regression (macOS sign-off 2026-12-04): the label showed the whole path
  // and pushed Fence and Sort out of the panel; it keeps the path's end.
  const MazeHelperView shown = other.view();
  CHECK(shown.netlist_full == (dir / "inv").string());
  CHECK(shown.netlist.starts_with("…"));
  CHECK(shown.netlist.ends_with("/inv"));
  CHECK(shown.netlist.size() <= kMazeNetlistLabelChars + 2);  // "…" is three bytes
  CHECK_FALSE(other.load_failed(dir / "nothere", host));
  CHECK(host.printed.back() == std::make_pair("Can't read file of failed routes " + (dir / "nothere").string(), true));
  CHECK_FALSE(model.save_failed(dir / "no" / "such" / "dir.failed", host));
  CHECK(host.printed.back().first.starts_with("Can't write file of failed routes "));
  std::error_code ec;
  fs::remove_all(dir, ec);
}

TEST_CASE("the netlist label is elided at its start, by characters", HELPER_REQ) {
  CHECK(elide_start("maze_helper.net", kMazeNetlistLabelChars) == "maze_helper.net");
  CHECK(elide_start("/a/b/c/d.net", 8) == "…c/d.net");
  CHECK(elide_start("/a/b/c/d.net", 12) == "/a/b/c/d.net");
  CHECK(elide_start("/x/ação/net.failed", 14) == "…ão/net.failed");  // a character is not split
  CHECK(elide_start("abc", 0).empty());
}

TEST_CASE("netlist files over the size limit are refused", HELPER_REQ) {
  const fs::path dir = temp_dir();
  {
    std::ofstream big(dir / "big.net", std::ios::binary);
    big << " h\na\nb\n";
  }
  fs::resize_file(dir / "big.net", tools::kMaxNetFileBytes + 1);
  ScriptedHost host;
  MazeHelperModel model;
  CHECK_FALSE(model.load_netlist(dir / "big.net", host));
  CHECK(model.nets(MazeList::unrouted).empty());
  REQUIRE_FALSE(host.printed.empty());
  CHECK(host.printed.back().first.ends_with("is larger than 67108864 bytes; nothing loaded."));
  CHECK_FALSE(model.load_netlist(dir / "missing", host));
  CHECK(host.printed.back() == std::make_pair("Can't read netlist file " + (dir / "missing").string(), true));
  fs::rename(dir / "big.net", dir / "big.failed");
  model.load_netlist_text(" h\nA\nY/a\n", "inv.net", host);
  CHECK_FALSE(model.load_failed(dir / "big", host));  // the .failed fallback is over the limit too
  CHECK(host.printed.back().first.ends_with("is larger than 67108864 bytes; nothing loaded."));
  CHECK(model.nets(MazeList::unrouted).size() == 1);  // the loaded nets are kept
  std::error_code ec;
  fs::remove_all(dir, ec);
}

TEST_CASE("regression: the helper's read stops past the limit, not at the size check", HELPER_REQ) {
  // read_text checked file_size and then read to the end of the file, so a
  // file that grew between the two bypassed the Q-SCRIPT-71 limit. The read
  // itself is capped now; a stream stands in for the growing file.
  std::string text;
  std::istringstream at_limit(std::string(100, 'a'));
  CHECK(shell::read_capped(at_limit, 100, text));
  CHECK(text.size() == 100);
  std::istringstream grown(std::string(200000, 'a'));
  CHECK_FALSE(shell::read_capped(grown, 100, text));
  CHECK(text.empty());
  std::istringstream empty;
  CHECK(shell::read_capped(empty, 100, text));
  CHECK(text.empty());
}

TEST_CASE("the panel's empty state and buttons", HELPER_REQ) {
  ScriptedHost host;
  MazeHelperModel model;
  MazeHelperView view = model.view();
  CHECK(view.netlist == "(no netlist loaded)");
  CHECK(view.unrouted_empty == "Load a .net netlist");
  CHECK(view.routed_empty == "No routed nets");
  CHECK_FALSE(view.can_route);
  model.load_netlist_text(" h\nA\nY/a\n", "inv.net", host);
  model.select_only(MazeList::unrouted, 0);
  view = model.view();
  CHECK(view.can_route);
  CHECK_FALSE(view.can_rip_up);
  REQUIRE(view.unrouted.size() == 1);
  CHECK(view.unrouted.front() == MazeRow{"{A Y/a}", 2, true, false});
}

