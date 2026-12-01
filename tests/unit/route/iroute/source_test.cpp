// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Sourcing an `iroute saveParameters` file in the project's Tcl session
// (capability router-maze-iroute "saveParameters file format", Round trip;
// "iroute behaviour with magic-compat off"; Q-LEGACY-44, compat per
// LEG-MZ-11): with magic-compat ON the first `:iroute` line fails with
// `invalid command name ":iroute"`, as Magic's Tcl `source`; with it OFF
// the leading `:` is accepted and the parameters are restored. One test per
// mode.
//
// Owner: IROUTE.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/script/interp.hpp"
#include "iroute_session.hpp"

namespace route = hefesto::route;
using route::test::IrouteSession;

#define SAVE_REQ "[cap:router-maze-iroute][req:saveParameters file format]"
#define OFF_REQ "[cap:router-maze-iroute][req:iroute behaviour with magic-compat off]"

namespace {

/// metal2's hCost in the session's irouter style.
int metal2_h_cost(IrouteSession& s) {
  for (const route::RouteLayer& layer : s.style().layers) {
    if (s.editor.technology->type_name(layer.route.type) == "metal2") {
      return layer.h_cost;
    }
  }
  FAIL("no metal2 route layer");
  return -1;
}

/// Saves hCost 40, reloads the technology and sources the file.
hefesto::cmd::CommandResult round_trip(IrouteSession& s, const std::string& name) {
  REQUIRE(s.run("iroute layers metal2 hCost 40").err.empty());
  const std::string file = route::test::scratch_file(name).string();
  REQUIRE(s.run("iroute saveParameters " + file).err.empty());
  for (const hefesto::cmd::CommandResult& loaded : s.run("tech load /t/route.tech -noprompt").results) {
    REQUIRE(loaded.ok());
  }
  REQUIRE(metal2_h_cost(s) == 32);
  return s.tcl().evaluate("source {" + file + "}", hefesto::cmd::Origin::script);
}

}  // namespace

TEST_CASE("sourcing a saved file with magic-compat on fails on the leading colon", SAVE_REQ OFF_REQ) {
  IrouteSession s(true);
  const hefesto::cmd::CommandResult r = round_trip(s, "compat_on.ir");
  CHECK_FALSE(r.ok());
  std::string text = r.value.to_string();
  for (const hefesto::diag::Diagnostic& d : r.diagnostics) {
    text += d.text;
  }
  CHECK(text.find("invalid command name \":iroute\"") != std::string::npos);
  CHECK(metal2_h_cost(s) == 32);  // LEG-MZ-11: the reloaded values stay
}

TEST_CASE("sourcing a saved file with magic-compat off restores the parameters", SAVE_REQ OFF_REQ) {
  IrouteSession s(false);
  const hefesto::cmd::CommandResult r = round_trip(s, "compat_off.ir");
  CHECK(r.ok());
  CHECK(metal2_h_cost(s) == 40);
  CHECK(s.run("iroute layers metal2 hCost").out == "      40 \n");
}

TEST_CASE("a leading colon is only stripped from a sourced script's command", OFF_REQ) {
  IrouteSession s(false);
  // Outside a sourced file the unknown handler keeps Tcl's error.
  const hefesto::cmd::CommandResult r = s.tcl().evaluate(":iroute verbosity 1", hefesto::cmd::Origin::script);
  CHECK_FALSE(r.ok());
}
