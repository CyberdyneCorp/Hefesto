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
