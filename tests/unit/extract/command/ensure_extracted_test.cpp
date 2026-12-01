// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ensure_extracted's tech/style staleness rule (M9 R5, MAPS;
// openspec/changes/m9-lvs-simulation design.md D16 "Incremental layout
// side"; lvs-command scenario "Extract style changed"): a `.ext` whose `tech`
// or `style` line differs from the current ones is stale for M9's entry, in
// addition to Magic's timestamp check; the `extract` command keeps Magic's
// timestamp-only check in both magic-compat modes.
//
// Owner: MAPS (this file).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/extract/command/run.hpp"
#include "run_fixture.hpp"

namespace extract = hefesto::extract;
using extcmd_test::mag;
using extcmd_test::Session;
using extcmd_test::use;

namespace {

// exttest.tech with a second extract style, `other`, identical but for its
// name.
std::string two_style_tech() {
  std::string tech = extcmd_test::case_input("EX-026", "exttest.tech");
  const std::string head = "extract\nstyle exttest\n";
  const auto start = tech.find(head);
  REQUIRE(start != std::string::npos);
  const auto end = tech.find("\nend\n", start);
  REQUIRE(end != std::string::npos);
  std::string body = tech.substr(start + head.size(), end - start - head.size());
  tech.insert(end, "\nstyle other\n" + body);
  return tech;
}

void two_level(Session& s) {
  s.file("leaf.mag", mag("<< metal1 >>\nrect 0 0 10 4\n<< labels >>\nrlabel metal1 2 2 2 2 0 a\n"));
  s.load("top", mag("<< metal1 >>\nrect 0 10 4 14\n" + use("leaf", "l0") + use("leaf", "l1", 20, 0)));
}

extract::RunRequest base(Session& s) {
  extract::RunRequest r;
  r.files = &s.files();
  r.loader = s.loader();
  return r;
}

std::vector<std::string> ensure(Session& s) {
  const auto done = extract::ensure_extracted(s.editor, "top", nullptr, base(s));
  REQUIRE(done.ok());
  return done.value().extracted;
}

}  // namespace

TEST_CASE("ensure_extracted re-extracts every cell after the extract style changed",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  for (const bool magic_compat : {true, false}) {
    Session s{magic_compat, true, "/w", two_style_tech()};
    two_level(s);
    CHECK(ensure(s) == std::vector<std::string>{"leaf", "top"});
    REQUIRE(s.read("leaf.ext").find("\nstyle exttest\n") != std::string::npos);
    REQUIRE(s.run("extract style other").ok());
    CHECK(ensure(s) == std::vector<std::string>{"leaf", "top"});
    CHECK(s.read("leaf.ext").find("\nstyle other\n") != std::string::npos);
    CHECK(s.read("top.ext").find("\nstyle other\n") != std::string::npos);
  }
}

TEST_CASE("ensure_extracted re-extracts nothing when nothing changed", "[cap:lvs-command][req:Layout netlist from extraction]") {
  for (const bool magic_compat : {true, false}) {
    Session s{magic_compat, true, "/w", two_style_tech()};
    two_level(s);
    CHECK(ensure(s) == std::vector<std::string>{"leaf", "top"});
    CHECK(ensure(s).empty());
  }
}

TEST_CASE("ensure_extracted treats a .ext of another technology as stale",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  Session s{true, true, "/w", two_style_tech()};
  two_level(s);
  CHECK(ensure(s) == std::vector<std::string>{"leaf", "top"});
  std::string leaf = s.read("leaf.ext");
  const auto tech = leaf.find("\ntech exttest\n");
  REQUIRE(tech != std::string::npos);
  leaf.replace(tech, 14, "\ntech othertech\n");
  s.file("leaf.ext", leaf);
  // Only the leaf is stale: the parent's own .ext is still current (lvs-command
  // scenario "One cell written under another technology").
  CHECK(ensure(s) == std::vector<std::string>{"leaf"});
}

TEST_CASE("the extract command keeps Magic's timestamp-only check after a style change",
          "[cap:extract-commands][req:Incremental extraction]") {
  for (const bool magic_compat : {true, false}) {
    Session s{magic_compat, true, "/w", two_style_tech()};
    two_level(s);
    REQUIRE(s.run("extract").ok());
    REQUIRE(s.read("leaf.ext").find("\nstyle exttest\n") != std::string::npos);
    REQUIRE(s.run("extract style other").ok());
    REQUIRE(s.run("extract").ok());
    // Magic's extTimestampMisMatch: the files are current, nothing is
    // re-extracted, so they still name the old style.
    CHECK(s.read("leaf.ext").find("\nstyle exttest\n") != std::string::npos);
    CHECK(s.read("top.ext").find("\nstyle exttest\n") != std::string::npos);
  }
}
