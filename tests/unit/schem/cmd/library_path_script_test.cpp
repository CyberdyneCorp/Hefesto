// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// XSCHEM_LIBRARY_PATH seen and set by scripts (capability
// schematic-symbols-and-libraries "Library search path", paragraph "Seen by
// scripts", scenario "Script sets the search path"; golden case
// SCHEM-PR-05; tasks.md 7.2).
//
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "cmd_fixture.hpp"

using hefesto::test::SchemSession;

namespace {

constexpr const char* kSeen = "[cap:schematic-symbols-and-libraries][req:Library search path]";

std::string tcl(SchemSession& s, const std::string& script) {
  const auto result = s.tcl(script);
  INFO(SchemSession::message(result));
  REQUIRE(result.ok());
  return result.value.to_string();
}

constexpr const char* kSymbol = "v {xschem version=3.4.8RC file_version=1.3}\nK {type=resistor}\n";

}  // namespace

// Regression: a script that set XSCHEM_LIBRARY_PATH changed only the Tcl
// variable; the session kept its search path, so `abs_sym_path x.sym` did
// not find `/w/lib/x.sym`. Both modes of xschem-compat.
TEST_CASE("Script sets the search path", kSeen) {
  for (const bool on : {true, false}) {
    INFO("xschem-compat " << (on ? "ON" : "OFF"));
    SchemSession s;
    s.project().compat.xschem_compat = on;
    s.folder().write("w/top.sch", hefesto::test::kTwoInstances);
    s.folder().write("w/lib/x.sym", kSymbol);
    REQUIRE(s.schematic({"open", s.folder().str("w/top.sch")}).ok());
    CHECK(tcl(s, "abs_sym_path x.sym") != s.folder().str("w/lib/x.sym"));
    CHECK(tcl(s, "append XSCHEM_LIBRARY_PATH :" + s.folder().str("w/lib") + "; abs_sym_path x.sym") ==
          s.folder().str("w/lib/x.sym"));
    // The next `schematic` command sees the same path.
    CHECK(tcl(s, "schematic resolve x.sym") == s.folder().str("w/lib/x.sym"));
  }
}

TEST_CASE("schematic path set publishes XSCHEM_LIBRARY_PATH", kSeen) {
  SchemSession s;
  s.folder().write("w/top.sch", hefesto::test::kTwoInstances);
  s.folder().write("a/x.sym", kSymbol);
  s.folder().write("b/x.sym", kSymbol);
  REQUIRE(s.schematic({"open", s.folder().str("w/top.sch")}).ok());
  REQUIRE(s.schematic({"path", "set", s.folder().str("a") + ":" + s.folder().str("b")}).ok());
  CHECK(tcl(s, "set XSCHEM_LIBRARY_PATH") == s.folder().str("a") + ":" + s.folder().str("b"));
  // Not a script change: the path stays as `schematic path` set it.
  CHECK(tcl(s, "abs_sym_path x.sym") == s.folder().str("a/x.sym"));
  // A script that sets it afterwards wins from the next lookup on.
  CHECK(tcl(s, "set XSCHEM_LIBRARY_PATH " + s.folder().str("b") + "; abs_sym_path x.sym") == s.folder().str("b/x.sym"));
  CHECK(s.schematic({"path"}).value.to_string() == s.folder().str("b"));
}

TEST_CASE("XSCHEM_SHAREDIR set by a script changes nothing but the variable", kSeen) {
  SchemSession s;
  s.folder().write("w/top.sch", hefesto::test::kTwoInstances);
  s.folder().write("a/x.sym", kSymbol);
  REQUIRE(s.schematic({"open", s.folder().str("w/top.sch")}).ok());
  REQUIRE(s.schematic({"path", "set", s.folder().str("a")}).ok());
  CHECK(tcl(s, "set XSCHEM_SHAREDIR /nowhere; abs_sym_path x.sym") == s.folder().str("a/x.sym"));
}
