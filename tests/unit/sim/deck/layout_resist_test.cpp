// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Mode rc's resistance extraction entry (M9 R5, task 13.4;
// simulation-netlist-preparation "Parasitic modes"): extresist::run_cell
// runs on the named cell, not the box cell, with the given options for
// this run only. The session is the `extresist` tests' (restest, in
// memory).
//
// Owner: SIMDECK.

#include <catch2/catch_test_macros.hpp>

#include "../../extresist/command/resist_fixture.hpp"

using namespace resist_test;  // NOLINT(google-build-using-namespace): the fixture's aliases

namespace {

const std::string kTwoNets =
    "timestamp 0\nversion 8.3\ntech restest\nstyle restest\nscale 1 1 1\n"
    "node \"a\" 20 30000 0 0 poly\nnode \"b\" 20 100000 5 0 poly\n"
    "port \"a\" 0 0 0 1 1 poly\nport \"b\" 1 5 0 6 1 poly\n";

}  // namespace

TEST_CASE("Resistance extraction for mode rc runs on the DUT cell with its own options",
          "[cap:simulation-netlist-preparation][req:Parasitic modes]") {
  for (const bool compat : {true, false}) {
    Session s(compat);
    REQUIRE(s.editor.cells.create("sub", s.editor.technology->plane_count()).ok());
    REQUIRE(s.files().write_atomic("sub.ext", kTwoNets).ok());
    const extresist::ResistOptions session = s.editor.extresist.options;
    extresist::ResistOptions run_options;
    run_options.include = {"nosuch"};  // every net passed over
    extresist::ResistRun r;
    r.magic_compat = compat;
    r.files = &s.files();
    REQUIRE(extresist::run_cell(s.editor, "sub", r, run_options, nullptr).ok());
    CHECK(s.file("sub.res.ext") == extresist::res_ext_scale(*s.editor.extract.current));
    CHECK_FALSE(s.files().exists(platform::Path{"top.res.ext"}));  // the box cell is not the target
    CHECK(s.editor.extresist.options.include == session.include);
    CHECK_FALSE(extresist::run_cell(s.editor, "nosuch", r, run_options, nullptr).ok());
  }
}
