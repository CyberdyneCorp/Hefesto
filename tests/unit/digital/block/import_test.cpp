// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Block import: sources, storage, limits and platform rules
// (openspec/changes/m10-digital-flow tasks.md 4.1, 4.2, 4.10; Q-DIGITAL-5,
// -13, -18; unit replays of DF-IMP-02, -03, -04, -14, -15 on the hand-made
// fixtures of tests/unit/digital/data).
//
// Owner: IMPORT (core workstream).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>

#include "block_fixture.hpp"
#include "hefesto/digital/block/import/macros.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"
#include "hefesto/digital/block/rep/rep.hpp"
#include "hefesto/digital/block/update/update.hpp"
#include "hefesto/digital/place/place.hpp"

namespace digital = hefesto::digital;
namespace fs = std::filesystem;
using hefesto::digital::test::BlockSession;
using hefesto::digital::test::read_file;
using hefesto::digital::test::write_file;

#define SOURCES "[cap:digital-flow-block-import][req:Import sources]"
#define STORAGE "[cap:digital-flow-block-import][req:Block storage and manifest]"
#define LIMITS "[cap:digital-flow-block-import][req:Block import input limits]"
#define UNTRUSTED "[cap:digital-flow-block-import][req:Untrusted block views]"
#define PLATFORM "[cap:digital-flow-block-import][req:Platform availability]"

namespace {

digital::Manifest stored_manifest(const fs::path& project, const std::string& name) {
  auto parsed = digital::parse_manifest(read_file(project / "blocks" / name / "block.json"), {});
  REQUIRE(parsed.ok());
  return parsed.value();
}

bool has_code(const std::vector<hefesto::diag::Diagnostic>& ds, std::string_view code) {
  return std::any_of(ds.begin(), ds.end(), [&](const auto& d) { return d.code == code; });
}

}  // namespace

TEST_CASE("Import from a run's final directory", SOURCES) {
  BlockSession s;
  auto status = s.import_final("spm_final");
  if (!status.ok()) {
    FAIL(status.error().code + ": " + status.error().text);
  }
  const digital::Manifest m = stored_manifest(s.project, "spm");
  CHECK(m.name == "spm");
  CHECK(m.source.kind == digital::SourceKind::run);
  CHECK(m.representation == digital::Representation::full);
  for (const std::string view : {"gds", "lef", "def", "pnl", "spef", "metrics", "klayout_gds"}) {
    INFO(view);
    CHECK(m.view(view) != nullptr);
  }
  const digital::ViewEntry* spef = m.view("spef");
  REQUIRE(spef != nullptr);
  REQUIRE(spef->corners.count("nom_*") == 1);  // corner key preserved
  CHECK(spef->corners.at("nom_*").front().path == "spef/nom__/spm.nom.spef");
  CHECK(fs::exists(s.project / "blocks" / "spm" / "spef" / "nom__" / "spm.nom.spef"));
  CHECK_FALSE(fs::exists(s.project / "blocks" / ".spm.tmp"));
}

TEST_CASE("stored copies are byte-identical to their sources (DF-IMP-02, DF-IMP-04)", STORAGE) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  const digital::Manifest m = stored_manifest(s.project, "spm");
  const fs::path source = s.fixture("spm_final");
  for (const auto& [from, to] : std::initializer_list<std::pair<const char*, const char*>>{
           {"gds/spm.gds", "gds/spm.gds"},
           {"lef/spm.lef", "lef/spm.lef"},
           {"metrics.json", "metrics/metrics.json"},
           {"klayout_gds/spm.klayout.gds", "klayout_gds/spm.klayout.gds"}}) {
    INFO(from);
    CHECK(read_file(source / from) == read_file(s.project / "blocks" / "spm" / to));
  }
  for (const digital::ViewFile* f : m.all_files()) {
    INFO(f->path);
    CHECK(read_file(s.project / "blocks" / "spm" / f->path).size() == f->bytes);
    CHECK(f->sha256.size() == 64);
  }
  // The manifest text is exactly what the writer produces.
  CHECK(read_file(s.project / "blocks" / "spm" / "block.json") == digital::write_manifest(m));
}

TEST_CASE("Macro declaration without LEF", SOURCES) {
  BlockSession s;
  digital::ImportSource source;
  source.kind = digital::ImportKind::macro;
  source.path = s.fixture("macros") / "no_lef.json";
  source.macro_key = "sram";
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-001");
  CHECK(plan.error().text.find("LEF view is required") != std::string::npos);
  CHECK_FALSE(fs::exists(s.project / "blocks" / "sram"));
}

TEST_CASE("Unsupported preprocessor expression", UNTRUSTED) {
  BlockSession s;
  digital::ImportSource source;
  source.kind = digital::ImportKind::macro;
  source.path = s.fixture("macros") / "refg.json";
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-001");  // no LEF view remains
  CHECK(plan.error().text.find("refg::") != std::string::npos);
  auto entry = digital::parse_macros_entry(read_file(source.path), digital::ConfigSyntax::json, "/cfg", "", {});
  REQUIRE(entry.ok());
  REQUIRE(entry.value().warnings.size() == 1);
  CHECK(entry.value().warnings.front().code == "DIGITAL-BLOCK-010");
  CHECK(entry.value().warnings.front().text.find("refg:: is not supported in block import") != std::string::npos);
  // Regression (golden DF-IMP-14): the refused import also reports the skip
  // itself as its own DIGITAL-BLOCK-010 warning, not only inside the 001 text.
  std::vector<hefesto::diag::Diagnostic> refused;
  REQUIRE_FALSE(digital::plan_import(source, s.view(), s.store().limits(), &refused).ok());
  CHECK(std::any_of(refused.begin(), refused.end(), [](const auto& d) { return d.code == "DIGITAL-BLOCK-010"; }));
  const auto result = s.session.run("block import " + source.path.string() + " -macro spm");
  CHECK(std::any_of(result.diagnostics.begin(), result.diagnostics.end(),
                    [](const auto& d) { return d.code == "DIGITAL-BLOCK-010"; }));
}

TEST_CASE("a MACROS entry imports from JSON and YAML with its instances", SOURCES) {
  for (const std::string config : {"config.json", "config.yaml"}) {
    INFO(config);
    BlockSession s;
    digital::ImportSource source;
    source.kind = digital::ImportKind::macro;
    source.path = s.fixture("macros") / config;
    s.fixture("spm_final");
    auto plan = digital::plan_import(source, s.view(), s.store().limits());
    if (!plan.ok()) {
      FAIL(plan.error().code + ": " + plan.error().text);
    }
    CHECK(plan.value().name == "spm");
    CHECK(plan.value().manifest.source.kind == digital::SourceKind::macro);
    CHECK(plan.value().views.count("gds") == 1);
    CHECK(plan.value().views.count("pnl") == 1);
    REQUIRE(plan.value().views.count("spef") == 1);
    CHECK(plan.value().views.at("spef").corners.count("nom_*") == 1);
    REQUIRE(plan.value().instances.size() == 1);
    CHECK(plan.value().instances.front() == digital::MacroInstance{"u_spm", "10", "20", "R0"});
    CHECK(digital::commit_import(s.editor(), plan.value()).ok());
  }
}

TEST_CASE("loose files infer their views and accept overrides", SOURCES) {
  CHECK(digital::infer_view("spm.gds") == "gds");
  CHECK(digital::infer_view("spm.gds.gz") == "gds");
  CHECK(digital::infer_view("spm.gdsii") == "gds");
  CHECK(digital::infer_view("spm.lef.gz") == "lef");
  CHECK(digital::infer_view("spm.pnl.v") == "pnl");
  CHECK(digital::infer_view("spm.nl.v") == "nl");
  CHECK(digital::infer_view("spm.v") == "nl");
  CHECK(digital::infer_view("spm.vh") == "vh");
  CHECK(digital::infer_view("spm.sp") == "spice");
  CHECK(digital::infer_view("spm.nom.spef.gz") == "spef");
  CHECK(digital::infer_view("metrics.json") == "metrics");
  CHECK(digital::infer_view("spm.json") == "json_h");
  CHECK(digital::infer_view("spm.def.gz") == std::nullopt);  // gzip only for gds, lef, vh, lib, spef
  CHECK(digital::infer_view("README") == std::nullopt);

  BlockSession s;
  const fs::path src = s.fixture("spm_final");
  digital::ImportSource source;
  source.kind = digital::ImportKind::files;
  source.files = {src / "gds" / "spm.gds", src / "lef" / "spm.lef"};
  source.overrides = {{src / "pnl" / "spm.pnl.v", "nl", {}}};
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE(plan.ok());
  CHECK(plan.value().views.count("nl") == 1);  // the override wins over `pnl`
  CHECK(plan.value().views.count("pnl") == 0);
}

TEST_CASE("a source with LEF but no GDS imports abstract-only (Q-DIGITAL-5, DF-IMP-14)", SOURCES) {
  BlockSession s;
  digital::ImportSource source;
  source.kind = digital::ImportKind::files;
  source.files = {s.fixture("spm_final") / "lef" / "spm.lef"};
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE(plan.ok());
  CHECK(plan.value().abstract_only);
  CHECK(has_code(plan.value().warnings, "DIGITAL-BLOCK-004"));
  CHECK(plan.value().manifest.representation == digital::Representation::abstract);
  REQUIRE(digital::commit_import(s.editor(), plan.value()).ok());
  CHECK(s.store().find("spm")->active == digital::Representation::abstract);
}

TEST_CASE("Name that is not an identifier refuses the import with no folder", STORAGE) {
  BlockSession s;
  const fs::path lef = s.scratch.dir / "my-block.lef";
  write_file(lef, "MACRO my-block\n  SIZE 1 BY 1 ;\nEND my-block\nEND LIBRARY\n");
  digital::ImportSource source;
  source.kind = digital::ImportKind::files;
  source.files = {lef};
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-013");
  CHECK_FALSE(fs::exists(s.project / "blocks"));
}

TEST_CASE("view file and block size limits stop the import with nothing written", LIMITS) {
  for (const bool per_file : {true, false}) {
    BlockSession s;
    digital::Limits limits;
    (per_file ? limits.view_file_bytes : limits.block_bytes) = 512;
    digital::ImportSource source;
    source.kind = digital::ImportKind::run_final;
    source.path = s.fixture("spm_final");
    auto plan = digital::plan_import(source, s.view(), limits);
    REQUIRE_FALSE(plan.ok());
    CHECK(plan.error().code == "DIGITAL-BLOCK-018");
    CHECK(plan.error().text.find("512") != std::string::npos);
    CHECK_FALSE(fs::exists(s.project / "blocks"));
  }
}

TEST_CASE("LEF pin count and configuration limits", LIMITS) {
  BlockSession s;
  digital::Limits limits;
  limits.lef_pins = 3;
  digital::ImportSource source;
  source.kind = digital::ImportKind::run_final;
  source.path = s.fixture("spm_final");
  auto plan = digital::plan_import(source, s.view(), limits);
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-018");
  limits = {};
  limits.config_bytes = 64;
  auto entry = digital::parse_macros_entry(read_file(s.fixture("macros") / "config.json"), digital::ConfigSyntax::json,
                                           "/cfg", "spm", limits);
  REQUIRE_FALSE(entry.ok());
  CHECK(entry.error().code == "DIGITAL-BLOCK-018");
  limits = {};
  limits.config_depth = 2;
  auto deep = digital::parse_macros_entry(read_file(s.fixture("macros") / "config.yaml"), digital::ConfigSyntax::yaml,
                                          "/cfg", "spm", limits);
  REQUIRE_FALSE(deep.ok());
  CHECK(deep.error().code == "DIGITAL-BLOCK-018");
}

TEST_CASE("a cancelled import leaves no folder", STORAGE) {
  BlockSession s;
  digital::ImportSource source;
  source.kind = digital::ImportKind::run_final;
  source.path = s.fixture("spm_final");
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE(plan.ok());
  int calls = 0;
  auto status = digital::commit_import(s.editor(), plan.value(), [&](std::uint64_t, std::uint64_t) {
    return ++calls < 3;  // cancel after two files
  });
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "UI-INTERRUPT-001");
  CHECK_FALSE(fs::exists(s.project / "blocks" / "spm"));
  CHECK_FALSE(fs::exists(s.project / "blocks" / ".spm.tmp"));
  CHECK(s.store().find("spm") == nullptr);
}

TEST_CASE("importing an existing block name is refused", STORAGE) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  auto again = s.import_final("spm_final");
  REQUIRE_FALSE(again.ok());
  CHECK(again.error().text.find("already exists") != std::string::npos);
}

// Regression (golden DF-IMP-08): map_pins was never called on import, so a
// LEF pin without a GDS label was not reported (DIGITAL-BLOCK-015).
TEST_CASE("an import reports LEF pins without a GDS label",
          "[cap:digital-flow-block-import][req:Pin mapping]") {
  BlockSession s;
  digital::ImportSource source;
  source.kind = digital::ImportKind::run_final;
  source.path = s.fixture("spm_final");
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE(plan.ok());
  const auto& w = plan.value().warnings;
  CHECK(std::any_of(w.begin(), w.end(), [](const auto& d) {
    return d.code == "DIGITAL-BLOCK-015" && d.text.find("LEF pin b") != std::string::npos;
  }));
}

// Regression (Q-DIGITAL-38, golden DF-IMP-02): the manifest recorded the
// technology's version line instead of the project's pinned PDK commit, so a
// block imported in a pinned sky130A project did not carry the store version.
TEST_CASE("the manifest records the project's pinned PDK version", STORAGE) {
  BlockSession s;
  const std::string pin = "5740c4a81c42f9fe4af5ef2ee258a99151053d28";
  write_file(s.project / "hefesto.project",
             R"({"format":"hefesto.project","pdk":{"family":"sky130","libraries":["sky130_fd_sc_hd"],)"
             R"("variant":"sky130A","version":")" +
                 pin + R"("},"version":1})");
  REQUIRE(s.import_final("spm_final").ok());
  const std::string manifest = read_file(s.project / "blocks" / "spm" / "block.json");
  CHECK(manifest.find(R"("version": ")" + pin + "\"") != std::string::npos);
  const auto& notes = s.store().find("spm")->notes;
  CHECK(std::none_of(notes.begin(), notes.end(), [](const auto& d) { return d.code == "DIGITAL-BLOCK-017"; }));
}

TEST_CASE("Block in a project opened on iPad (DF-IMP-15)", PLATFORM) {
  BlockSession desktop;
  REQUIRE(desktop.import_final("spm_final").ok());
  // The same project on iPadOS: the block loads and switches; import and update are refused.
  BlockSession ipad;
  hefesto::digital::test::copy_tree(desktop.project / "blocks", ipad.project / "blocks");
  REQUIRE(digital::open_project_blocks(ipad.editor(), ipad.project).empty());
  ipad.store().set_platform(digital::HostPlatform::ipados);
  REQUIRE(ipad.store().load(ipad.editor(), "spm").ok());
  CHECK(ipad.store().find("spm")->active == digital::Representation::full);
  CHECK(digital::set_representation(ipad.editor(), "spm", digital::Representation::abstract).ok());
  digital::ImportSource source;
  source.kind = digital::ImportKind::run_final;
  source.path = ipad.fixture("ctrl_final");
  auto plan = digital::plan_import(source, ipad.view(), ipad.store().limits());
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-011");
  CHECK(plan.error().text.find("desktop app") != std::string::npos);
  auto update = digital::plan_update(ipad.editor(), "spm");
  REQUIRE_FALSE(update.ok());
  CHECK(update.error().code == "DIGITAL-BLOCK-011");
}

// Regression (fuzz_macros_entry, CI 47272171627): a non-string instance
// field holding invalid UTF-8 made the JSON text conversion throw.
TEST_CASE("a MACROS instance field with invalid UTF-8 does not throw", UNTRUSTED) {
  const std::string yaml = "MACROS:\n  spm:\n    lef: [dir::spm.lef]\n    instances:\n      u_spm:\n"
                           "        location: [1, 2]\n        orientation: [\"\xff\xfe\"]\n";
  auto entry = digital::parse_macros_entry(yaml, digital::ConfigSyntax::yaml, "/cfg", "spm", {});
  REQUIRE(entry.ok());
  REQUIRE(entry.value().instances.size() == 1);
  CHECK(entry.value().instances.front().x == "1");
  CHECK_FALSE(entry.value().instances.front().orientation.empty());
}

// Regression: a corner key ".." stored a corner file at the block root
// (lib/../x.lib), and the manifest written then failed the path check.
TEST_CASE("a MACROS corner key \"..\" is refused", STORAGE) {
  BlockSession s;
  const fs::path config = s.fixture("macros") / "dots.json";
  write_file(config, "{\"MACROS\": {\"spm\": {\"lef\": [\"dir::../spm_final/lef/spm.lef\"], "
                     "\"lib\": {\"..\": [\"dir::x.lib\"]}}}}\n");
  digital::ImportSource source;
  source.kind = digital::ImportKind::macro;
  source.path = config;
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-013");
  CHECK_FALSE(fs::exists(s.project / "blocks"));
}

// Regression: two files of one view with the same file name were planned to
// the same stored path; the second copy overwrote the first and the manifest
// listed two hashes for one file.
TEST_CASE("two files of one view with the same name are refused", STORAGE) {
  BlockSession s;
  const fs::path src = s.fixture("spm_final");
  const fs::path other = s.scratch.dir / "other" / "spm.lef";
  write_file(other, read_file(src / "lef" / "spm.lef"));
  digital::ImportSource source;
  source.kind = digital::ImportKind::files;
  source.files = {src / "gds" / "spm.gds", src / "lef" / "spm.lef", other};
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-013");
  CHECK(plan.error().text.find("lef/spm.lef") != std::string::npos);
}

// Regression: the LEF read for the checks was capped only by the 8 GiB
// view-file limit, so a small .lef.gz could inflate to gigabytes.
TEST_CASE("the inflated LEF text and the GDS references are limited", LIMITS) {
  BlockSession s;
  digital::Limits limits;
  limits.lef_text_bytes = 256;
  digital::ImportSource source;
  source.kind = digital::ImportKind::run_final;
  source.path = s.fixture("spm_final");
  auto plan = digital::plan_import(source, s.view(), limits);
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == "DIGITAL-BLOCK-018");
  CHECK(plan.error().text.find("256") != std::string::npos);
  limits = {};
  limits.gds_references = 0;  // spm.gds has one SREF
  auto refs = digital::plan_import(source, s.view(), limits);
  REQUIRE_FALSE(refs.ok());
  CHECK(refs.error().code == "DIGITAL-BLOCK-018");
  CHECK(refs.error().text.find("reference") != std::string::npos);
  CHECK_FALSE(fs::exists(s.project / "blocks"));
}

// Regression: JSON configurations were not held to the key-count limit the
// YAML reader enforces.
TEST_CASE("a JSON MACROS configuration is held to the key-count limit", LIMITS) {
  BlockSession s;
  digital::Limits limits;
  limits.config_keys = 3;
  auto entry = digital::parse_macros_entry(read_file(s.fixture("macros") / "config.json"), digital::ConfigSyntax::json,
                                           "/cfg", "spm", limits);
  REQUIRE_FALSE(entry.ok());
  CHECK(entry.error().code == "DIGITAL-BLOCK-018");
  CHECK(entry.error().text.find("key count") != std::string::npos);
}

// Regression (Q-DIGITAL-48): check 4 took the grid from the first cifoutput
// style scaled by its expander while placement took the current style's
// gridlimit as written; a centimicron style made them differ tenfold.
TEST_CASE("check 4 and placement use the same manufacturing grid",
          "[cap:digital-flow-block-import][req:Name and geometry consistency checks]") {
  std::string tech{hefesto::digital::test::kBlockTech};
  const std::string nm = "style gds\n  scalefactor 10 nanometers\n  gridlimit 5\n";
  tech.replace(tech.find(nm), nm.size(), "style gds\n  scalefactor 1\n  gridlimit 5\n");
  BlockSession s{true, tech};
  CHECK(s.view().manufacturing_grid_nm == 5);
  CHECK(s.view().manufacturing_grid_nm == digital::placement_grid(s.editor()).manufacturing_nm);
}
