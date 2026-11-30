// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `snap`, `layer`, `cut`, `break`, `trim` and `attach` (schematic-command
// "Subcommand table"; schematic-editing "Snap and grid", "Graphics and
// text", "Wires", "Labels and ports"; tasks.md 9.2, M8 round 8). The
// handlers are EDIT's (schem::edit_operations()); the `schematic` option
// rows that reach them are CMD's, so these tests call the handlers
// directly with a command context on the fixture's session.
//
// Owner: EDIT.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "edit_fixture.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/schem/edit/operations.hpp"
#include "hefesto/schem/edit/wires.hpp"
#include "hefesto/schem/file/properties.hpp"
#include "sanitizers.hpp"

namespace schem = hefesto::schem;
namespace cmd = hefesto::cmd;
using hefesto::test::active;
using hefesto::test::new_schematic;
using hefesto::test::run;
using hefesto::test::SchemSession;

namespace {

constexpr const char* kSnap = "[cap:schematic-editing][req:Snap and grid]";
constexpr const char* kGraphics = "[cap:schematic-editing][req:Graphics and text]";
constexpr const char* kWires = "[cap:schematic-editing][req:Wires]";
constexpr const char* kLabels = "[cap:schematic-editing][req:Labels and ports]";

// Runs the EDIT handler of `args[0]` on the session of `s`.
class EditOps {
 public:
  explicit EditOps(SchemSession& s)
      : s_(s),
        services_(hefesto::platform::PortableOptions{.storage_root = s.folder().path() / "ops",
                                                     .pdk_roots = {},
                                                     .in_memory = false,
                                                     .inline_tasks = true}) {}

  cmd::CommandResult operator()(std::vector<std::string> args) {
    hefesto::diag::CollectingSink sink;
    cmd::CommandContext ctx(services_.view(), s_.project(), s_.script(), sink, registry_, &s_.editor());
    for (const schem::EditOperation& op : schem::edit_operations()) {
      if (op.option == args.front()) return op.handler(ctx, {"schematic", std::move(args), cmd::Origin::script, {}});
    }
    FAIL("no EDIT handler for " << args.front());
    return cmd::CommandResult::success();
  }

  std::string ok(std::vector<std::string> args) {
    const cmd::CommandResult result = (*this)(std::move(args));
    INFO(SchemSession::message(result));
    REQUIRE(result.ok());
    return result.value.to_string();
  }

 private:
  SchemSession& s_;
  hefesto::platform::PortableServices services_;
  cmd::CommandRegistry registry_;
};

std::size_t steps(SchemSession& s) {
  return s.schem().edit.histories[schem::active_document(s.schem())->id].records.size();
}

}  // namespace

TEST_CASE("snap: query, set, half and double; no undo step", kSnap) {
  SchemSession s;
  new_schematic(s);
  EditOps op(s);
  const std::size_t before = steps(s);
  CHECK(op.ok({"snap"}) == "10");
  CHECK(op.ok({"snap", "half"}) == "5");
  CHECK(op.ok({"snap", "double"}) == "10");
  CHECK(op.ok({"snap", "2.5"}) == "2.5");
  CHECK_FALSE(op({"snap", "0"}).ok());
  CHECK_FALSE(op({"snap", "-1"}).ok());
  CHECK(op.ok({"snap"}) == "2.5");
  CHECK(steps(s) == before);
}

// Scenario "Current layer of new graphics" (schematic-command) and
// "Default current layer".
TEST_CASE("Current layer of new graphics", kGraphics) {
  SchemSession s;
  new_schematic(s);
  EditOps op(s);
  CHECK(op.ok({"layer"}) == "4");
  run(s, {"box", "0", "0", "10", "10"});
  CHECK(op.ok({"layer", "7"}) == "7");
  run(s, {"box", "20", "0", "30", "10"});
  run(s, {"line", "0", "0", "10", "0", "-layer", "3"});  // -layer still wins
  REQUIRE(active(s).boxes.size() == 2);
  CHECK(active(s).boxes[0].layer == 4);
  CHECK(active(s).boxes[1].layer == 7);
  CHECK(active(s).lines[0].layer == 3);
  CHECK_FALSE(op({"layer", "22"}).ok());
  CHECK_FALSE(op({"layer", "x"}).ok());
  CHECK(op.ok({"layer"}) == "7");
}

TEST_CASE("layer moves the selected graphics in one undo step", kGraphics) {
  SchemSession s;
  new_schematic(s);
  EditOps op(s);
  run(s, {"box", "0", "0", "10", "10"});
  run(s, {"line", "0", "0", "10", "0"});
  run(s, {"wire", "0", "0", "10", "0"});
  run(s, {"select", "all"});
  const std::size_t before = steps(s);
  op.ok({"layer", "9"});
  CHECK(active(s).boxes[0].layer == 9);
  CHECK(active(s).lines[0].layer == 9);
  CHECK(steps(s) == before + 1);
  run(s, {"undo"});
  CHECK(active(s).boxes[0].layer == 4);
}

TEST_CASE("cut splits the wire under the point", kWires) {
  SchemSession s;
  new_schematic(s);
  EditOps op(s);
  run(s, {"wire", "0", "0", "100", "0", "-props", "lab=a"});
  CHECK(op.ok({"cut", "43", "0"}) == "0 1");  // snapped to 40
  REQUIRE(active(s).wires.size() == 2);
  CHECK(active(s).wires[0] == schem::WireRecord{{0, 0}, {40, 0}, "lab=a"});
  CHECK(active(s).wires[1] == schem::WireRecord{{40, 0}, {100, 0}, "lab=a"});
  CHECK(op.ok({"cut", "43", "0", "-nosnap"}) == "1 2");
  CHECK(active(s).wires[1].p2 == schem::Point{43, 0});
  const cmd::CommandResult missed = op({"cut", "50", "50"});
  REQUIRE_FALSE(missed.ok());
  CHECK(SchemSession::message(missed) == "schematic: no wire at 50 50");
  CHECK(missed.diagnostics.back().code == "SCHEM-EDIT-009");
  CHECK_FALSE(op({"cut", "0", "0"}).ok());  // an endpoint is not inside the wire
}

TEST_CASE("break splits the selected wires at touching endpoints and pins", kWires) {
  SchemSession s;
  new_schematic(s);
  EditOps op(s);
  run(s, {"wire", "-100", "0", "100", "0"});
  run(s, {"wire", "50", "0", "50", "50"});   // T at (50,0)
  run(s, {"place", "res.sym", "-50", "30"});  // pin P at (-50,0)
  run(s, {"select", "wire", "0"});
  op.ok({"break"});
  const auto& wires = active(s).wires;
  REQUIRE(wires.size() == 4);
  CHECK(wires[0] == schem::WireRecord{{-100, 0}, {-50, 0}, ""});
  CHECK(wires[2] == schem::WireRecord{{-50, 0}, {50, 0}, ""});
  CHECK(wires[3] == schem::WireRecord{{50, 0}, {100, 0}, ""});
  CHECK(s.schem().edit.selections[schem::active_document(s.schem())->id].size() == 3);
}

TEST_CASE("trim merges collinear wires and splits at T junctions", kWires) {
  schem::Document doc;
  doc.wires = {{{0, 0}, {50, 0}, "lab=a"},
               {{50, 0}, {100, 0}, ""},     // end to end: merged
               {{80, 0}, {150, 0}, ""},     // overlapping: merged
               {{100, 0}, {100, 50}, ""},   // T at (100,0): split there
               {{0, 50}, {20, 50}, ""},
               {{20, 50}, {40, 50}, ""},
               {{20, 50}, {20, 80}, ""}};  // three wires end at (20,50): not merged
  schem::trim_wires(doc);
  REQUIRE(doc.wires.size() == 6);
  CHECK(doc.wires[0] == schem::WireRecord{{0, 0}, {100, 0}, "lab=a"});
  CHECK(doc.wires[1] == schem::WireRecord{{100, 0}, {100, 50}, ""});
  CHECK(doc.wires[2] == schem::WireRecord{{0, 50}, {20, 50}, ""});
  CHECK(doc.wires[5] == schem::WireRecord{{100, 0}, {150, 0}, "lab=a"});
  schem::Document again = doc;
  schem::trim_wires(again);
  CHECK(again.wires == doc.wires);  // a trimmed document stays as it is
}

// M8 round 8 fix: merging erased inside a nested loop and restarted after
// each merge, each end-to-end merge scanned every wire, and breaking tested
// every wire against every endpoint, so a crafted document of tens of
// thousands of wires never finished `trim`. Both modes (no compat switch).
TEST_CASE("trim and break are not quadratic", kWires) {
  HEFESTO_SKIP_UNDER_TSAN();
  constexpr int kCount = 40'000;
  schem::Document doc;
  for (int i = 0; i < kCount; ++i) doc.wires.push_back({{double(i), 0}, {double(i + 1), 0}, {}});  // one chain
  for (int i = 0; i < kCount; ++i) doc.wires.push_back({{i + 0.5, 0}, {i + 0.5, 10}, {}});  // T junctions
  for (int i = 0; i < kCount; ++i) doc.wires.push_back({{0, 20.0 + i}, {5, 20.0 + i}, {}});  // overlapping pairs
  for (int i = 0; i < kCount; ++i) doc.wires.push_back({{3, 20.0 + i}, {9, 20.0 + i}, {}});
  const auto start = std::chrono::steady_clock::now();
  schem::trim_wires(doc);
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds{20});
  // The chain is one wire cut at each T: kCount + 1 pieces; the verticals
  // stay; each overlapping pair is one wire.
  REQUIRE(doc.wires.size() == static_cast<std::size_t>(3 * kCount + 1));
  CHECK(doc.wires[0] == schem::WireRecord{{0, 0}, {0.5, 0}, ""});
  CHECK(doc.wires[2 * kCount] == schem::WireRecord{{0, 20.0 + kCount - 1}, {9, 20.0 + kCount - 1}, ""});
  CHECK(doc.wires.back() == schem::WireRecord{{kCount - 0.5, 0}, {double(kCount), 0}, ""});
}

// The merge does not depend on the order of the wires: a third wire ending
// where two meet keeps them apart, whichever comes first, and a wire that
// meets the joined run end to end afterwards joins it.
TEST_CASE("trim merges end to end only where no other wire ends", kWires) {
  schem::Document doc;
  doc.wires = {{{0, 0}, {5, 0}, "lab=a"},
               {{5, 0}, {8, 0}, ""},
               {{9, 0}, {5, 0}, ""},  // reversed, overlaps the second: they join
               {{12, 0}, {9, 0}, ""}};
  schem::trim_wires(doc);
  REQUIRE(doc.wires.size() == 1);
  CHECK(doc.wires[0] == schem::WireRecord{{0, 0}, {12, 0}, "lab=a"});
  schem::Document kept;
  kept.wires = {{{5, 0}, {5, 7}, ""}, {{5, 0}, {0, 0}, ""}, {{5, 0}, {9, 0}, ""}};
  schem::trim_wires(kept);
  CHECK(kept.wires.size() == 3);
}

// M8 round 8 fix (task 9.2): the Auto-trim setting was specified but not
// implemented; placing a wire now trims when it is on, in the same undo step.
TEST_CASE("Auto-trim after placing a wire", kWires) {
  for (const bool compat : {true, false}) {
    INFO("xschem-compat " << compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    new_schematic(s);
    EditOps op(s);
    CHECK(op.ok({"trim", "auto"}) == "0");  // "Auto-trim off by default"
    run(s, {"wire", "0", "0", "50", "0"});
    CHECK(run(s, {"wire", "50", "0", "100", "0"}) == "1");
    CHECK(active(s).wires.size() == 2);
    run(s, {"undo"});
    const std::size_t before = steps(s);
    CHECK(op.ok({"trim", "auto", "on"}) == "1");
    CHECK(steps(s) == before);  // a setting: no undo step
    CHECK(run(s, {"wire", "50", "0", "100", "0"}) == "0");
    REQUIRE(active(s).wires.size() == 1);
    CHECK(active(s).wires[0] == schem::WireRecord{{0, 0}, {100, 0}, ""});
    run(s, {"undo"});  // one step: the placed wire and the trim
    REQUIRE(active(s).wires.size() == 1);
    CHECK(active(s).wires[0] == schem::WireRecord{{0, 0}, {50, 0}, ""});
    CHECK(op.ok({"trim", "auto", "off"}) == "0");
    CHECK_FALSE(op({"trim", "auto", "maybe"}).ok());
    CHECK_FALSE(op({"trim", "x"}).ok());
  }
}

// Q-SCHEM-76 (a), approved 2026-11-29 (scenario "Auto-trim not run after
// break or cut"): Auto-trim follows only the placing of a wire. Cut wire,
// Break wires and moving the pieces leave them split, where a trim would
// join them again (end to end at a point where no other wire ends). Both
// modes.
TEST_CASE("Auto-trim not run after break or cut", kWires) {
  for (const bool compat : {true, false}) {
    INFO("xschem-compat " << compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    new_schematic(s);
    EditOps op(s);
    run(s, {"wire", "-100", "0", "100", "0"});
    run(s, {"place", "res.sym", "-50", "30"});  // pin P at (-50,0)
    CHECK(op.ok({"trim", "auto", "on"}) == "1");
    run(s, {"select", "wire", "0"});
    op.ok({"break"});
    REQUIRE(active(s).wires.size() == 2);
    CHECK(active(s).wires[0] == schem::WireRecord{{-100, 0}, {-50, 0}, ""});
    CHECK(active(s).wires[1] == schem::WireRecord{{-50, 0}, {100, 0}, ""});
    CHECK(op.ok({"cut", "40", "0"}) == "1 2");
    REQUIRE(active(s).wires.size() == 3);
    CHECK(active(s).wires[1] == schem::WireRecord{{-50, 0}, {40, 0}, ""});
    CHECK(active(s).wires[2] == schem::WireRecord{{40, 0}, {100, 0}, ""});
    run(s, {"select", "clear"});
    run(s, {"select", "wire", "2"});
    run(s, {"move", "0", "10"});
    run(s, {"move", "0", "-10"});
    CHECK(active(s).wires.size() == 3);
    // Placing any wire trims the document, which joins the three pieces.
    run(s, {"wire", "500", "0", "500", "50"});
    CHECK(active(s).wires.size() == 2);
  }
}

// Review of PR #150: the scenario's own geometry (a T at (50,0)), each of
// Break wires and Cut wire one undo step that holds no trim, and the other
// operations Q-SCHEM-76 excludes (stretch, copy, paste, merge). Any trim of
// the document would join (0,0)-(25,0) and (25,0)-(50,0) again, since only
// those two end at (25,0). Both modes.
TEST_CASE("Auto-trim not run after break, cut, stretch, copy, paste or merge", kWires) {
  const schem::WireRecord left{{0, 0}, {25, 0}, ""};
  const schem::WireRecord middle{{25, 0}, {50, 0}, ""};
  const schem::WireRecord right{{50, 0}, {100, 0}, ""};
  const schem::WireRecord stem{{50, 0}, {50, 50}, ""};
  const auto split = [&](SchemSession& s) {
    const auto& w = active(s).wires;
    return std::find(w.begin(), w.end(), left) != w.end() && std::find(w.begin(), w.end(), middle) != w.end();
  };
  const auto holds = [](SchemSession& s, const std::vector<schem::WireRecord>& want) {
    const auto& w = active(s).wires;
    return std::is_permutation(w.begin(), w.end(), want.begin(), want.end());
  };
  for (const bool compat : {true, false}) {
    INFO("xschem-compat " << compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    new_schematic(s);
    EditOps op(s);
    run(s, {"wire", "0", "0", "100", "0"});
    run(s, {"wire", "50", "0", "50", "50"});
    CHECK(op.ok({"trim", "auto", "on"}) == "1");
    run(s, {"select", "wire", "0"});
    std::size_t before = steps(s);
    op.ok({"break"});
    CHECK(steps(s) == before + 1);
    before = steps(s);
    op.ok({"cut", "25", "0", "-nosnap"});
    CHECK(steps(s) == before + 1);
    CHECK(holds(s, {left, middle, stem, right}));
    run(s, {"undo"});  // the cut alone: the wire it split, nothing trimmed
    CHECK(holds(s, {{{0, 0}, {50, 0}, ""}, stem, right}));
    run(s, {"undo"});  // the break alone
    CHECK(holds(s, {{{0, 0}, {100, 0}, ""}, stem}));
    run(s, {"redo"});
    run(s, {"redo"});
    REQUIRE(split(s));
    run(s, {"select", "clear"});
    const auto& wires = active(s).wires;
    const auto at = std::find(wires.begin(), wires.end(), left);
    run(s, {"select", "wire", std::to_string(at - wires.begin())});
    run(s, {"move", "0", "10", "-stretch"});
    run(s, {"move", "0", "-10", "-stretch"});
    CHECK(split(s));
    run(s, {"copy", "0", "100"});
    CHECK(split(s));
    op.ok({"clipboard", "copy"});
    run(s, {"paste", "0", "200"});
    CHECK(split(s));
    s.folder().write("one.sch", "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
                                "N 0 300 100 300 {}\n");
    run(s, {"merge", s.folder().str("one.sch")});
    CHECK(split(s));
    run(s, {"wire", "500", "0", "500", "50"});  // placing a wire trims: the pieces join
    CHECK_FALSE(split(s));
  }
}

TEST_CASE("trim through the command is one undo step and returns the wire count", kWires) {
  SchemSession s;
  new_schematic(s);
  EditOps op(s);
  run(s, {"wire", "0", "0", "50", "0"});
  run(s, {"wire", "50", "0", "100", "0"});
  const std::size_t before = steps(s);
  CHECK(op.ok({"trim"}) == "1");
  CHECK(steps(s) == before + 1);
  CHECK(op.ok({"trim"}) == "1");
  CHECK(steps(s) == before + 1);  // nothing changed: no step
}

TEST_CASE("Attach labels to instance", kLabels) {
  SchemSession s;
  new_schematic(s);
  EditOps op(s);
  run(s, {"place", "res.sym", "0", "0"});
  run(s, {"wire", "0", "30", "0", "70"});  // pin M connected
  run(s, {"select", "instance", "R1"});
  const std::string names = op.ok({"attach", "-prefix", "X_"});
  CHECK(names == "p1");
  const auto& doc = active(s);
  REQUIRE(doc.instances.size() == 2);
  const schem::InstanceRecord& label = doc.instances[1];
  CHECK(label.symbol == "lab_pin.sym");
  CHECK(label.origin == schem::Point{0, -30});
  CHECK(label.rotation == 1);  // above the symbol: turned up
  CHECK(schem::get_token(label.props, "lab") == "X_P");
  run(s, {"select", "instance", "R1"});
  CHECK(op.ok({"attach"}).empty());  // every pin connected now
}
