// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `block` subcommands of the core workstream and `hefesto-cli
// --block-import` (openspec/changes/m10-digital-flow tasks.md 5.6;
// Q-DIGITAL-11).
//
// Owner: CLI (core workstream).

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>
#include <string_view>

#include "block/block_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/digital/cmd/commands.hpp"

#ifdef HEFESTO_DIGITAL_HAS_CLI
#include "cli/options.hpp"
#endif

namespace digital = hefesto::digital;
namespace fs = std::filesystem;
using hefesto::digital::test::BlockSession;
using hefesto::digital::test::first_error_code;

#define COMMANDS "[cap:digital-flow-block-import][req:Block commands]"

TEST_CASE("Representation switch from a script", COMMANDS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  CHECK(s.session.run("block info spm").value.to_string().find("representation full") != std::string::npos);
  REQUIRE(s.session.run("block representation spm abstract").ok());
  CHECK(s.store().find("spm")->active == digital::Representation::abstract);
  const std::string info = s.session.run("block info spm").value.to_string();
  CHECK(info.find("representation abstract") != std::string::npos);
  CHECK(info.find("name spm") != std::string::npos);
  REQUIRE(s.session.run("undo").ok());  // one undoable operation
  CHECK(s.store().find("spm")->active == digital::Representation::full);
}

TEST_CASE("block list and info answer Tcl lists; errors are coded", COMMANDS) {
  BlockSession s;
  REQUIRE(s.session.run("block import " + s.fixture("spm_final").string()).ok());
  REQUIRE(s.session.run("block import " + s.fixture("ctrl_final").string() + " -name ctrl").ok());
  CHECK(s.session.run("block list").value.to_string() == "ctrl spm");
  const std::string info = s.session.run("block info ctrl").value.to_string();
  CHECK(info.find("pdk sky130A") != std::string::npos);
  CHECK(info.find("views {gds lef}") != std::string::npos);
  CHECK(first_error_code(s.session.run("block info nope")) == "DIGITAL-BLOCK-013");  // no block of that name
  CHECK(first_error_code(s.session.run("block representation spm sideways")) == "CMD-USAGE-001");
  CHECK(first_error_code(s.session.run("block import")) == "CMD-USAGE-001");
  CHECK(first_error_code(s.session.run("block list extra")) == "CMD-USAGE-001");
}

TEST_CASE("block import from a MACROS entry and with -view overrides", COMMANDS) {
  BlockSession s;
  s.fixture("spm_final");
  REQUIRE(s.session.run("block import " + (s.fixture("macros") / "config.yaml").string() + " -macro spm").ok());
  CHECK(s.store().find("spm")->manifest->source.kind == digital::SourceKind::macro);
  BlockSession t;
  const fs::path src = t.fixture("spm_final");
  const auto result = t.session.run("block import -view " + (src / "lef" / "spm.lef").string() + " lef");
  REQUIRE(result.ok());
  CHECK(result.value.to_string() == "spm");
  const auto abstract = std::find_if(result.diagnostics.begin(), result.diagnostics.end(),
                                     [](const auto& d) { return d.code == "DIGITAL-BLOCK-004"; });
  CHECK(abstract != result.diagnostics.end());  // abstract-only warning travels with the result
}

TEST_CASE("block update without -yes lists the changes and changes nothing", COMMANDS) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  const std::string summary = s.session.run("block update spm").value.to_string();
  CHECK(summary.find("pins_removed {}") != std::string::npos);
  CHECK(s.session.run("block update spm -yes").ok());
  // `block detach` is wired to the PLACE workstream's digital::detach: an
  // editable copy, the block itself unchanged.
  CHECK(s.session.run("block detach spm spm_edit").ok());
  const hefesto::db::CellDef* copy = s.editor().cells.find("spm_edit");
  REQUIRE(copy != nullptr);
  CHECK_FALSE(copy->flags().no_edit);
  CHECK(s.editor().cells.find("spm")->flags().no_edit);
}

TEST_CASE("hefesto-cli --block-import on a hand-made final/ (exit 0 and 1)", COMMANDS) {
  BlockSession s;
  hefesto::diag::CollectingSink sink;
  digital::CliBlockImportOptions options;
  options.source = s.fixture("spm_final").string();
  options.name = "spm";
  options.project = s.project.string();
  CHECK(digital::run_cli_block_import(options, s.editor(), sink) == 0);
  CHECK(fs::exists(s.project / "blocks" / "spm" / "block.json"));
  options.source = (s.fixture("macros") / "no_lef.json").string();
  options.name.reset();
  CHECK(digital::run_cli_block_import(options, s.editor(), sink) == 1);
  const auto taken = sink.take();
  CHECK(std::any_of(taken.begin(), taken.end(), [](const auto& d) { return d.code == "DIGITAL-BLOCK-001"; }));
}

#ifdef HEFESTO_DIGITAL_HAS_CLI
TEST_CASE("hefesto-cli parses the block import and name options; name needs block import", COMMANDS) {
  const std::vector<std::string_view> ok{"--block-import", "run/final", "--name", "spm", "--project=/p"};
  const auto parsed = hefesto::cli::parse_args(ok);
  REQUIRE_FALSE(parsed.error);
  REQUIRE(parsed.options.block_import.has_value());
  CHECK(parsed.options.block_import->source == "run/final");
  CHECK(parsed.options.block_import->name == std::optional<std::string>{"spm"});
  CHECK(parsed.options.block_import->project == "/p");
  const std::vector<std::string_view> lone{"--name", "spm"};
  CHECK(hefesto::cli::parse_args(lone).error);
  const std::vector<std::string_view> mixed{"--block-import", "x", "script.tcl"};
  CHECK(hefesto::cli::parse_args(mixed).error);
}
#endif
