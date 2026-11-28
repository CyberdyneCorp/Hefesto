// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The symbol `drc` attribute (capability schematic-symbols-and-libraries
// "Symbol property", Q-SCHEM-6; tasks.md 7.4): in M8 it is kept and written
// back unchanged and never evaluated, neither on load, in netlisting nor in
// a `schematic` command. `schematic` commands run through the cmd fixture
// (schem/cmd, read only here).
//
// Owner: SYMLIB.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "../cmd/cmd_fixture.hpp"

namespace {

constexpr const char* kSymbolProperty = "[cap:schematic-symbols-and-libraries][req:Symbol property]";

bool any_script_diagnostic(const hefesto::cmd::CommandResult& result) {
  for (const auto& d : result.diagnostics) {
    if (d.code.rfind("SCHEM-TCL-", 0) == 0 || d.code.rfind("SCRIPT-", 0) == 0) return true;
  }
  return false;
}

}  // namespace

TEST_CASE("the drc attribute is kept and never evaluated", kSymbolProperty) {
  for (const bool on : {true, false}) {
    INFO("xschem-compat " << on);
    hefesto::test::SchemSession s;
    s.project().compat.xschem_compat = on;
    // Evaluating either value would create a file in the (writable) project folder.
    const std::string symbol_drc = "tcleval([close [open " + s.folder().str("sym_ran") + " w]])";
    const std::string instance_drc = "tcleval([close [open " + s.folder().str("inst_ran") + " w]])";
    s.folder().write("r.sym",
                     "v {xschem version=3.4.8RC file_version=1.3}\nG {}\n"
                     "K {type=resistor\nformat=\"@name @pinlist @value\"\ntemplate=\"name=R1 value=1k\"\n"
                     "drc=\"" + symbol_drc + "\"}\nV {}\nS {}\nE {}\n"
                     "B 5 -2.5 -32.5 2.5 -27.5 {name=P dir=inout}\nB 5 -2.5 27.5 2.5 32.5 {name=M dir=inout}\n");
    const std::string instance = "C {r.sym} 0 0 0 0 {name=R1 value=1k drc=\"" + instance_drc + "\"}";
    s.folder().write("top.sch", "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n" +
                                    instance + "\n");
    const auto opened = s.schematic({"open", s.folder().str("top.sch")});
    REQUIRE(opened.ok());
    const auto netlisted = s.schematic({"netlist"});
    REQUIRE(netlisted.ok());
    const auto queried = s.schematic({"getprop", "instance", "R1", "drc"});
    REQUIRE(queried.ok());
    CHECK(queried.value.to_string() == instance_drc);
    REQUIRE(s.schematic({"save", s.folder().str("out.sch")}).ok());
    CHECK(s.folder().read("out.sch").find(instance) != std::string::npos);
    CHECK_FALSE(std::filesystem::exists(s.folder().path() / "sym_ran"));
    CHECK_FALSE(std::filesystem::exists(s.folder().path() / "inst_ran"));
    CHECK_FALSE(any_script_diagnostic(opened));
    CHECK_FALSE(any_script_diagnostic(netlisted));
  }
}
