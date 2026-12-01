// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `*iroute` and `*mzroute` (capability router-maze-iroute "Interactive
// router diagnostics"; openspec/changes/m10-plot-route tasks.md 11.3): the
// texts of LEG-MZ-31, the debug flags, dumpEstimates (Q-LEGACY-124, one
// test per mode) and the rule that a diagnostic never changes the layout.
//
// Owner: IROUTE.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>
#include <string_view>

#include "../iroute/iroute_session.hpp"

namespace route = hefesto::route;
using route::test::IrouteSession;
using route::test::Printed;

#define DIAG_REQ "[cap:router-maze-iroute][req:Interactive router diagnostics]"

namespace {

bool contains(const std::string& text, std::string_view part) {
  return text.find(part) != std::string::npos;
}

/// The paint of the edit cell, as the area of each routed type.
struct Paint {
  std::int64_t metal1 = 0;
  std::int64_t metal2 = 0;
  bool operator==(const Paint&) const = default;
};

Paint paint_of(IrouteSession& s) {
  return Paint{s.area("metal1"), s.area("metal2")};
}

}  // namespace

TEST_CASE("*mzroute help and *iroute help print Magic's summaries", DIAG_REQ) {
  IrouteSession s;
  const Printed mz = s.run("*mzroute help");
  CHECK(contains(mz.out, "*mzroute debug - set or clear debug flags\n"));
  CHECK(contains(mz.out, "*mzroute version - identify mzrouter version\n"));
  CHECK(contains(mz.out, "\n*mzroute help [subcmd] - Print usage info for subcommand.\n"));
  const Printed ir = s.run("*iroute help");
  CHECK(ir.out ==
        "*iroute debug - set or clear debug flags\n"
        "*iroute help - summarize *iroute subcommands\n"
        "*iroute parms - print internal data structures\n"
        "\n*iroute help [subcmd] - Print usage info for subcommand.\n");
}

TEST_CASE("*iroute parms prints the route layers and contacts", DIAG_REQ) {
  IrouteSession s;
  const Printed p = s.run("*iroute parms");
  CHECK(p.err.empty());
  CHECK(contains(p.out, "ROUTE LAYER:\n\tROUTETYPE:\n\t\ttileType = metal2\n\t\tactive = TRUE\n"));
  CHECK(contains(p.out, " --more-- (Hit <RETURN> to continue)"));
  CHECK(contains(p.out, "ROUTE CONTACT:"));
}

TEST_CASE("diagnostics have no layout effect", DIAG_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  s.run("box 0 0 200 200");
  const Paint before = paint_of(s);
  for (const std::string_view line :
       {"*iroute parms", "*iroute debug", "*iroute debug endpts true", "*iroute help parms", "*mzroute parms",
        "*mzroute dumpEstimates", "*mzroute dumpTags", "*mzroute numberLine", "*mzroute plane metal1",
        "*mzroute version", "*mzroute debug maze false", "*mzroute nosuch"}) {
    INFO(line);
    (void)s.run(line);
    CHECK(paint_of(s) == before);
  }
  CHECK_FALSE(s.editor.edit_cell->flags().modified);
}

TEST_CASE("*iroute debug shows and sets the irouter flags", DIAG_REQ) {
  IrouteSession s;
  CHECK(s.run("*iroute debug").out == "FALSE endpts\nFALSE noclean\n");
  s.run("*iroute debug noclean true");
  CHECK(s.editor.iroute.iroute_debug.no_clean);
  CHECK(s.run("*iroute debug").out == "FALSE endpts\nTRUE  noclean\n");
  const Printed bad = s.run("*iroute debug nosuch true");
  CHECK(contains(bad.err, "Unrecognized flag 'nosuch' for client 'irouter' (ignored)"));
}

TEST_CASE("*iroute parms with magic-compat on shows effWidth 0 until a route derives it", DIAG_REQ) {
  // Q-LEGACY-125 (ON copies Magic): rt_effWidth and the bloats are zero
  // after the technology load and set by mzComputeDerivedParms on the
  // irouter copy by the first route.
  IrouteSession s(true);
  s.load(route::test::kTwoLabels);
  REQUIRE(s.editor.iroute.irouter.has_value());
  const int width = s.editor.iroute.irouter->layers.front().route.width;
  REQUIRE(width > 0);
  CHECK(contains(s.run("*iroute parms").out, "\t\teffWidth = 0\n"));
  REQUIRE(s.run("iroute route -slabel A -dlabel B").value() == "Route success");
  const std::string after = s.run("*iroute parms").out;
  CHECK(contains(after, "\t\teffWidth = " + std::to_string(width) + "\n"));
  CHECK(contains(s.run("*mzroute parms").out, "\t\teffWidth = " + std::to_string(width) + "\n"));
}

TEST_CASE("*iroute parms with magic-compat off shows the derived values before any route", DIAG_REQ) {
  IrouteSession s(false);
  s.load(route::test::kTwoLabels);
  REQUIRE(s.editor.iroute.irouter.has_value());
  const int width = s.editor.iroute.irouter->layers.front().route.width;
  CHECK(contains(s.run("*iroute parms").out, "\t\teffWidth = " + std::to_string(width) + "\n"));
}

TEST_CASE("*mzroute plane usage ends with Magic's blank partial line", DIAG_REQ) {
  // mzTestCmd.c: TxError("...visible)\n ") leaves " " on stderr.
  IrouteSession s;
  const Printed p = s.run("*mzroute plane");
  REQUIRE_FALSE(p.results.empty());
  const auto& diagnostics = p.results.back().diagnostics;
  REQUIRE(diagnostics.size() == 2);
  CHECK(diagnostics[0].text == "Usage:  *mzroute plane route-layermakes corresponding blockage plane visible)");
  CHECK(diagnostics[1].text == " ");
  CHECK(diagnostics[1].no_newline);
}

TEST_CASE("unknown and ambiguous *mzroute subcommands", DIAG_REQ) {
  IrouteSession s;
  CHECK(contains(s.run("*mzroute nosuch").err, "Unrecognized subcommand: \"nosuch\""));
  CHECK(contains(s.run("*mzroute d").err, "Ambiguous subcommand: \"d\""));
  CHECK(s.run("*mzroute").out == "Must specify subcommand.  (type '*mzroute help' for summary)\n");
  CHECK(s.run("*mzroute version").out == "\tMzrouter version 0.6\n");
}

TEST_CASE("*mzroute dumpEstimates after a route with magic-compat on prints No estimate plane!", DIAG_REQ) {
  // LEG-MZ-13: Magic's MZClean frees the estimate plane after the route.
  IrouteSession s(true);
  s.load(route::test::kTwoLabels);
  REQUIRE(s.run("iroute route -slabel A -dlabel B").value() == "Route success");
  s.run("box 0 0 104 44");
  const Printed p = s.run("*mzroute dumpEstimates");
  CHECK(p.out == "No estimate plane!\n(Must ``:*ir deb noclean true'' and do a route first.)\n");
}

TEST_CASE("*mzroute dumpEstimates with magic-compat off keeps the plane noclean asks for", DIAG_REQ) {
  // Q-LEGACY-124: `*iroute debug noclean true` keeps the last route's
  // estimate plane (Magic skips MZClean then); tiles are numbered.
  IrouteSession s(false);
  s.load(route::test::kTwoLabels);
  s.run("*iroute debug noclean true");
  REQUIRE(s.run("iroute route -slabel A -dlabel B").value() == "Route success");
  s.run("box 0 0 104 44");
  const Printed p = s.run("*mzroute dumpEstimates");
  CHECK(contains(p.out, "\ntile 1\t\t  (x: "));
  CHECK(contains(p.out, "\tEstimates:\n"));
  CHECK_FALSE(contains(p.out, "No estimate plane!"));
  // Clearing the flag frees the plane after the next route again.
  s.run("*iroute debug noclean false");
  s.run("iroute route -slabel A -dlabel B");
  CHECK(contains(s.run("*mzroute dumpEstimates").out, "No estimate plane!"));
}

TEST_CASE("*mzroute dumpTags and dumpEstimates need a box", DIAG_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  s.editor.box.reset();
  CHECK(s.run("*mzroute dumpEstimates").err == "No Box.\n");
  s.run("box 0 0 10 10");
  CHECK(contains(s.run("*mzroute dumpTags").out, "Can not dump tags, until mzRouteUse is initialed."));
}
