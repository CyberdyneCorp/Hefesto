// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M8 round 9 (tasks 10.1, 10.2): the EDIT operations behind `xschem setprop
// rect` and `xschem set header_text` (`schematic setprop box`, `schematic
// setprop schematic <text>`, each one undo step and none when nothing
// changes), and `schematic nets` / `schematic net <instance> <pin>`
// (schematic-command "Subcommand table").
//
// Owner: EDIT.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "edit_fixture.hpp"
#include "hefesto/schem/file/properties.hpp"

namespace schem = hefesto::schem;
using hefesto::test::active;
using hefesto::test::new_schematic;
using hefesto::test::run;
using hefesto::test::SchemSession;

namespace {

constexpr const char* kProps = "[cap:schematic-editing][req:Property editing]";
constexpr const char* kTable = "[cap:schematic-command][req:Subcommand table]";

std::size_t steps(SchemSession& s) {
  return s.schem().edit.histories[schem::active_document(s.schem())->id].records.size();
}

}  // namespace

TEST_CASE("setprop box sets a box attribute in one undo step, none when unchanged", kProps) {
  for (const bool compat : {true, false}) {
    INFO("xschem-compat " << compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    new_schematic(s);
    run(s, {"box", "0", "0", "10", "10", "-layer", "4"});
    run(s, {"box", "0", "0", "20", "20", "-layer", "7"});
    run(s, {"box", "0", "0", "30", "30", "-layer", "4", "-props", "fill=false"});
    const std::size_t before = steps(s);
    run(s, {"setprop", "box", "4", "1", "fill", "true"});  // the second box of layer 4
    CHECK(schem::get_token(active(s).boxes[2].props, "fill") == "true");
    CHECK(active(s).boxes[0].props.empty());
    CHECK(steps(s) == before + 1);
    run(s, {"setprop", "box", "4", "1", "fill", "true"});  // the same value: no step
    CHECK(steps(s) == before + 1);
    run(s, {"setprop", "box", "4", "1", "fill"});  // no value: removed
    CHECK_FALSE(schem::get_token(active(s).boxes[2].props, "fill").has_value());
    run(s, {"undo"});
    CHECK(schem::get_token(active(s).boxes[2].props, "fill") == "true");
    const auto missing = s.schematic({"setprop", "box", "7", "1", "fill", "true"});
    CHECK_FALSE(missing.ok());
    CHECK(SchemSession::message(missing) == "schematic: no box 1 on layer 7");
  }
}

TEST_CASE("setprop schematic without a tag sets the header text, one step only when it differs", kProps) {
  SchemSession s;
  new_schematic(s);
  const std::size_t before = steps(s);
  run(s, {"setprop", "schematic", "* Copyright 2026 X\n"});
  CHECK(active(s).header_text == "* Copyright 2026 X\n");
  CHECK(active(s).modified);
  CHECK(run(s, {"getprop", "schematic"}) == "* Copyright 2026 X\n");
  CHECK(steps(s) == before + 1);
  run(s, {"setprop", "schematic", "* Copyright 2026 X\n"});
  CHECK(steps(s) == before + 1);
  run(s, {"setprop", "schematic", "S", ".param a=1"});  // the tag form is unchanged
  CHECK(active(s).globals.s == ".param a=1");
}

TEST_CASE("nets lists the net names and net gives the net on one pin", kTable) {
  SchemSession s;
  new_schematic(s);
  // "Script builds a divider": res.sym pins P at (0,-30), M at (0,30).
  run(s, {"place", "res.sym", "0", "0"});
  run(s, {"place", "res.sym", "0", "100"});
  run(s, {"wire", "0", "30", "0", "70"});
  run(s, {"label", "0", "-30", "IN"});
  run(s, {"label", "0", "130", "0"});
  CHECK(run(s, {"nets"}) == "0 IN net1");
  CHECK(run(s, {"net", "R1", "P"}) == "IN");
  CHECK(run(s, {"net", "R1", "M"}) == "net1");
  CHECK(run(s, {"net", "R2", "M"}) == "0");
  CHECK(SchemSession::message(s.schematic({"net", "R1", "X"})) == "schematic: no pin \"X\" on instance \"R1\"");
  CHECK(SchemSession::message(s.schematic({"net", "R9", "P"})) == "schematic: no instance \"R9\"");
  CHECK(SchemSession::message(s.schematic({"nets", "x"})) == "Usage: schematic nets");
  CHECK(steps(s) == 5);  // the queries record no undo step
}
