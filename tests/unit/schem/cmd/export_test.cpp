// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `schematic export svg|pdf|png <file> [-selection]` (capability
// schematic-command "Subcommand table", row `export`; tasks.md 10.1, M8
// round 9): the headless SVG drawing; pdf and png answer CORE-NOTIMPL-007.
//
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "../sim/sim_support.hpp"
#include "cmd_fixture.hpp"

namespace schem = hefesto::schem;
using hefesto::test::SchemSession;

namespace {

constexpr const char* kTable = "[cap:schematic-command][req:Subcommand table]";

void open_divider(SchemSession& s) {
  s.folder().write("w/top.sch", "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
                                "B 4 -100 -100 -80 -80 {}\n"
                                "T {a<b & c} 50 -60 0 0 0.4 0.4 {}\n"
                                "T {hidden} 50 -90 0 0 0.4 0.4 {hide=true}\n"
                                "N 0 30 0 70 {lab=mid}\n"
                                "C {res.sym} 0 0 0 0 {name=R1 value=4.7k}\n"
                                "C {res.sym} 0 100 0 0 {name=R2 value=1k}\n");
  hefesto::test::sim::copy_devices(s.folder().path() / "w", {"res.sym"});
  REQUIRE(s.schematic({"open", s.folder().str("w/top.sch")}).ok());
}

std::size_t count(const std::string& text, const std::string& what) {
  std::size_t n = 0;
  for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n;
  return n;
}

}  // namespace

TEST_CASE("export svg draws the whole document headless", kTable) {
  for (const bool compat : {true, false}) {
    INFO("xschem-compat " << compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    open_divider(s);
    const auto result = s.schematic({"export", "svg", s.folder().str("w/top.svg")});
    INFO(SchemSession::message(result));
    REQUIRE(result.ok());
    CHECK(result.value.to_string() == s.folder().str("w/top.svg"));
    const std::string svg = s.folder().read("w/top.svg");
    CHECK(svg.rfind("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg ", 0) == 0);
    CHECK(svg.ends_with("</svg>\n"));
    CHECK(svg.find(">a&lt;b &amp; c</text>") != std::string::npos);  // escaped
    CHECK(svg.find(">hidden</text>") == std::string::npos);          // hide=true
    CHECK(svg.find(">4.7k</text>") != std::string::npos);  // the symbol's @value, substituted
    CHECK(svg.find(">R2</text>") != std::string::npos);
    CHECK(svg.find("x1=\"0\" y1=\"30\" x2=\"0\" y2=\"70\" stroke=\"#0044aa\"") != std::string::npos);  // the wire
    // The view covers the box at (-100,-100) with the 20-unit margin.
    CHECK(svg.find("viewBox=\"-120 -120 ") != std::string::npos);
    CHECK_FALSE(schem::active_document(s.schem())->document.modified);
  }
}

TEST_CASE("export svg -selection draws only the selected objects", kTable) {
  SchemSession s;
  open_divider(s);
  REQUIRE(s.schematic({"select", "instance", "R2"}).ok());
  REQUIRE(s.schematic({"export", "svg", s.folder().str("sel.svg"), "-selection"}).ok());
  const std::string svg = s.folder().read("sel.svg");
  CHECK(svg.find(">R2</text>") != std::string::npos);
  CHECK(svg.find(">R1</text>") == std::string::npos);
  CHECK(svg.find("stroke=\"#0044aa\"") == std::string::npos);  // the wire is not selected
  CHECK(count(svg, "<text ") == 3);  // R2's three symbol texts
}

// SR9-9 (approved 2026-11-29): export pdf|png is deferred past M8 and
// answers CORE-NOTIMPL-007 naming "after M8", in both modes; nothing is
// written.
TEST_CASE("PDF and PNG export deferred past M8", kTable) {
  for (const bool compat : {true, false}) {
    CAPTURE(compat);
    SchemSession s;
    s.project().compat.xschem_compat = compat;
    open_divider(s);
    for (const std::string format : {"pdf", "png"}) {
      const auto result = s.schematic({"export", format, s.folder().str("x.out")});
      CHECK_FALSE(result.ok());
      CHECK(result.diagnostics.back().code == "CORE-NOTIMPL-007");
      CHECK(SchemSession::message(result) == "not implemented yet: schematic export " + format + " (after M8)");
      CHECK_FALSE(std::filesystem::exists(s.folder().path() / "x.out"));
    }
    // "whatever the other arguments" (review of PR #150): the scenario's
    // `-selection`, a missing file and an extra word fail the same way.
    const std::string png = "not implemented yet: schematic export png (after M8)";
    const std::string pdf = "not implemented yet: schematic export pdf (after M8)";
    const auto selection = s.schematic({"export", "png", s.folder().str("out.png"), "-selection"});
    CHECK(selection.diagnostics.back().code == "CORE-NOTIMPL-007");
    CHECK(SchemSession::message(selection) == png);
    CHECK_FALSE(std::filesystem::exists(s.folder().path() / "out.png"));
    CHECK(SchemSession::message(s.schematic({"export", "pdf"})) == pdf);
    CHECK(SchemSession::message(s.schematic({"export", "pdf", "a.pdf", "extra"})) == pdf);
    CHECK(SchemSession::message(s.schematic({"export", "-selection", "png"})) == png);
    CHECK_FALSE(s.schem().documents.back().document.modified);
  }
  SchemSession s;
  open_divider(s);
  CHECK(SchemSession::message(s.schematic({"export", "svg"})) ==
        "Usage: schematic export svg|pdf|png <file> [-selection]");
  CHECK(SchemSession::message(s.schematic({"export", "gif", "x.gif"})).rfind("schematic: unknown option", 0) == 0);
}
