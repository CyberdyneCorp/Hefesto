// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The block manifest reader and writer, path safety and name rules
// (openspec/changes/m10-digital-flow tasks.md 3.1, 3.2; Q-DIGITAL-13, -14,
// -18; golden DF-IMP-05 replayed on hand-made text).
//
// Owner: BLOCK.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>
#include <vector>

#include "digital_fixture.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"

namespace digital = hefesto::digital;
namespace fs = std::filesystem;
using hefesto::digital::test::Scratch;
using hefesto::digital::test::write_file;

#define STORAGE "[cap:digital-flow-block-import][req:Block storage and manifest]"
#define LIMITS "[cap:digital-flow-block-import][req:Block import input limits]"

namespace {

const std::string kSha(64, 'a');

// A canonical manifest: the exact text the writer produces.
std::string canonical_text() {
  return "{\n"
         "  \"hefesto_block\": 1,\n"
         "  \"name\": \"spm\",\n"
         "  \"representation\": \"full\",\n"
         "  \"pdk\": {\"name\": \"sky130A\", \"version\": \"0fe599b2\", \"scl\": \"sky130_fd_sc_hd\"},\n"
         "  \"source\": {\"kind\": \"run\", \"origin\": \"/work/spm/runs/RUN_1/final\", \"librelane_version\": "
         "\"3.0.17\", \"run_tag\": \"RUN_1\"},\n"
         "  \"views\": {\n"
         "    \"gds\": [\n"
         "      {\"path\": \"gds/spm.gds\", \"sha256\": \"" + kSha + "\", \"bytes\": 1024}\n"
         "    ],\n"
         "    \"lef\": [\n"
         "      {\"path\": \"lef/spm.lef\", \"sha256\": \"" + kSha + "\", \"bytes\": 2048}\n"
         "    ],\n"
         "    \"lib\": {\n"
         "      \"*_tt_025C_1v80\": [\n"
         "        {\"path\": \"lib/__tt_025C_1v80/spm.lib\", \"sha256\": \"" + kSha + "\", \"bytes\": 5}\n"
         "      ],\n"
         "      \"max_ss_100C_1v60\": [\n"
         "        {\"path\": \"lib/max_ss_100C_1v60/spm.lib\", \"sha256\": \"" + kSha + "\", \"bytes\": 6}\n"
         "      ]\n"
         "    }\n"
         "  }\n"
         "}\n";
}

std::string replace(std::string text, const std::string& from, const std::string& to) {
  const auto at = text.find(from);
  REQUIRE(at != std::string::npos);
  return text.replace(at, from.size(), to);
}

digital::Manifest parsed(const std::string& text) {
  auto out = digital::parse_manifest(text, digital::ManifestLimits{});
  if (!out.ok()) {
    FAIL(out.error().code + ": " + out.error().text);
  }
  return out.value();
}

}  // namespace

TEST_CASE("manifest text round-trips byte for byte", STORAGE) {
  const digital::Manifest m = parsed(canonical_text());
  CHECK(m.name == "spm");
  CHECK(m.representation == digital::Representation::full);
  CHECK(m.pdk.scl == std::optional<std::string>{"sky130_fd_sc_hd"});
  CHECK(m.source.kind == digital::SourceKind::run);
  CHECK(m.views.size() == 3);
  CHECK(m.halo == "0");
  CHECK(m.extraction == digital::Extraction::abstract);
  CHECK(m.all_files().size() == 4);
  CHECK(digital::write_manifest(m) == canonical_text());
}

TEST_CASE("Corner key with wildcard", STORAGE) {
  const digital::Manifest m = parsed(canonical_text());
  const digital::ViewEntry* lib = m.view("lib");
  REQUIRE(lib != nullptr);
  REQUIRE(lib->cornered);
  REQUIRE(lib->corners.count("*_tt_025C_1v80") == 1);
  CHECK(lib->corners.at("*_tt_025C_1v80").front().path == "lib/__tt_025C_1v80/spm.lib");
  CHECK(digital::corner_folder("*_tt_025C_1v80") == "__tt_025C_1v80");
  CHECK(digital::write_manifest(m).find("\"*_tt_025C_1v80\": [") != std::string::npos);
}

TEST_CASE("Halo written to the manifest", STORAGE) {
  digital::Manifest m = parsed(canonical_text());
  m.halo = "2.5";
  const std::string text = digital::write_manifest(m);
  // The member follows `views`; no other member changes.
  CHECK(text == replace(canonical_text(), "    }\n  }\n}\n", "    }\n  },\n  \"halo\": \"2.5\"\n}\n"));
  CHECK(parsed(text).halo == "2.5");
}

TEST_CASE("optional members are written only when not default (Q-DIGITAL-14)", STORAGE) {
  digital::Manifest m = parsed(canonical_text());
  m.extraction = digital::Extraction::transistor;
  m.checks.push_back({4, false, "GDS extends 0.2 um beyond the LEF box on the right side"});
  const std::string text = digital::write_manifest(m);
  CHECK(text.find(",\n  \"extraction\": \"transistor\",\n  \"checks\": [\n    {\"check\": 4, \"severity\": "
                  "\"warning\", \"message\": \"GDS extends 0.2 um beyond the LEF box on the right side\"}\n  ]\n}\n") !=
        std::string::npos);
  CHECK(parsed(text) == m);
}

TEST_CASE("view entries and corner keys are written in byte order", STORAGE) {
  digital::Manifest m = parsed(canonical_text());
  m.views["def"] = digital::ViewEntry{false, {{"def/spm.def", kSha, 3}}, {}};
  const std::string text = digital::write_manifest(m);
  const auto def = text.find("\"def\":");
  const auto gds = text.find("\"gds\":");
  CHECK(def < gds);
  CHECK(text.find("\"*_tt_025C_1v80\"") < text.find("\"max_ss_100C_1v60\""));
}

TEST_CASE("a newer manifest version is refused naming both versions (DF-IMP-05)", STORAGE) {
  for (const std::string& text : {replace(canonical_text(), "\"hefesto_block\": 1", "\"hefesto_block\": 2"),
                                 replace(replace(canonical_text(), "\"hefesto_block\": 1", "\"hefesto_block\": 2"),
                                         "\"views\"", "\"future_member\": 1,\n  \"views\"")}) {
    auto out = digital::parse_manifest(text, digital::ManifestLimits{});
    REQUIRE_FALSE(out.ok());
    CHECK(out.error().code == "DIGITAL-BLOCK-002");
    CHECK(out.error().text.find("version 2") != std::string::npos);
    CHECK(out.error().text.find("version 1") != std::string::npos);
  }
}

TEST_CASE("an unknown version-1 member is refused naming it", STORAGE) {
  const std::string text = replace(canonical_text(), "\"views\"", "\"comment\": \"x\",\n  \"views\"");
  auto out = digital::parse_manifest(text, digital::ManifestLimits{});
  REQUIRE_FALSE(out.ok());
  CHECK(out.error().code == "DIGITAL-BLOCK-002");
  CHECK(out.error().text.find("\"comment\"") != std::string::npos);
  auto nested = digital::parse_manifest(replace(canonical_text(), "\"scl\"", "\"extra\": \"1\", \"scl\""),
                                        digital::ManifestLimits{});
  REQUIRE_FALSE(nested.ok());
  CHECK(nested.error().text.find("\"extra\"") != std::string::npos);
}

TEST_CASE("grammar violations are refused", STORAGE) {
  for (const auto& [from, to] : std::initializer_list<std::pair<std::string, std::string>>{
           {"\"representation\": \"full\"", "\"representation\": \"both\""},
           {"\"kind\": \"run\"", "\"kind\": \"tarball\""},
           {"\"bytes\": 1024", "\"bytes\": -1"},
           {"\"bytes\": 1024", "\"bytes\": 1.5"},
           {"\"name\": \"spm\"", "\"name\": 7"},
           {"\"hefesto_block\": 1,\n", ""},
           {"{\"path\": \"gds/spm.gds\", \"sha256\": \"" + kSha, "{\"path\": \"gds/spm.gds\", \"sha256\": \"ABC"},
           {"\"lef\": [\n      {\"path\": \"lef/spm.lef\", \"sha256\": \"" + kSha + "\", \"bytes\": 2048}\n    ]",
            "\"lef\": []"},
       }) {
    INFO(to);
    auto out = digital::parse_manifest(replace(canonical_text(), from, to), digital::ManifestLimits{});
    REQUIRE_FALSE(out.ok());
    CHECK(out.error().code == "DIGITAL-BLOCK-002");
  }
  CHECK_FALSE(digital::parse_manifest("not json", digital::ManifestLimits{}).ok());
  CHECK_FALSE(digital::parse_manifest(std::string(40, '[') + std::string(40, ']'), digital::ManifestLimits{}).ok());
  const std::string with_halo = replace(canonical_text(), "    }\n  }\n}\n", "    }\n  },\n  \"halo\": \"-1\"\n}\n");
  CHECK_FALSE(digital::parse_manifest(with_halo, digital::ManifestLimits{}).ok());
}

TEST_CASE("Manifest path escaping the block folder", STORAGE) {
  const std::string text = replace(canonical_text(), "lef/spm.lef", "../../etc/passwd");
  auto out = digital::parse_manifest(text, digital::ManifestLimits{});
  REQUIRE_FALSE(out.ok());
  CHECK(out.error().code == "DIGITAL-BLOCK-003");
  CHECK(out.error().text.find("../../etc/passwd") != std::string::npos);
  for (const std::string bad : {"/etc/passwd", "a/../b", "./a", "a//b", "a\\b", "a/", ""}) {
    INFO(bad);
    CHECK_FALSE(digital::is_safe_relative_path(bad));
  }
  CHECK(digital::is_safe_relative_path("lib/__tt_025C_1v80/spm.lib"));
  CHECK(digital::is_safe_relative_path("a..b/c"));
}

TEST_CASE("a symlink leaving the block folder is refused before any read", STORAGE) {
  Scratch scratch;
  const fs::path block = scratch.dir / "blocks" / "spm";
  write_file(scratch.dir / "outside.lef", "secret");
  fs::create_directories(block / "lef");
  fs::create_symlink(scratch.dir / "outside.lef", block / "lef" / "spm.lef");
  write_file(block / "gds" / "spm.gds", "x");
  digital::Manifest m = parsed(canonical_text());
  auto status = digital::check_manifest_paths(m, block);
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "DIGITAL-BLOCK-003");
  CHECK(status.error().text.find("lef/spm.lef") != std::string::npos);
  fs::remove(block / "lef" / "spm.lef");
  write_file(block / "lef" / "spm.lef", "LEF");
  CHECK(digital::check_manifest_paths(m, block).ok());
}

TEST_CASE("Name that is not an identifier", "[cap:digital-flow-block-import][req:Block storage and manifest]") {
  for (const std::string& bad : std::vector<std::string>{"my-block", "1spm", "", "module", "wire", "a b", std::string(129, 'a')}) {
    INFO(bad);
    CHECK_FALSE(digital::is_block_name(bad));
    auto status = digital::check_block_name(bad);
    REQUIRE_FALSE(status.ok());
    CHECK(status.error().code == "DIGITAL-BLOCK-013");
  }
  for (const std::string& good : std::vector<std::string>{"spm", "_x", "a$b", "spm_user_project_wrapper", std::string(128, 'a')}) {
    INFO(good);
    CHECK(digital::is_block_name(good));
  }
  auto out = digital::parse_manifest(replace(canonical_text(), "\"name\": \"spm\"", "\"name\": \"my-block\""),
                                     digital::ManifestLimits{});
  REQUIRE_FALSE(out.ok());
  CHECK(out.error().code == "DIGITAL-BLOCK-013");
}

TEST_CASE("corner keys outside the character set or colliding are refused (Q-DIGITAL-13)", STORAGE) {
  CHECK(digital::check_corner_keys("lib", {"nom_*", "max_*"}).ok());
  auto collide = digital::check_corner_keys("lib", {"a*b", "a_b"});
  REQUIRE_FALSE(collide.ok());
  CHECK(collide.error().code == "DIGITAL-BLOCK-013");
  CHECK(collide.error().text.find("\"a*b\" and \"a_b\"") != std::string::npos);
  auto chars = digital::check_corner_keys("spef", {"nom/x"});
  REQUIRE_FALSE(chars.ok());
  CHECK(chars.error().code == "DIGITAL-BLOCK-013");
  auto in_manifest = digital::parse_manifest(replace(canonical_text(), "\"max_ss_100C_1v60\"", "\"__tt_025C_1v80\""),
                                             digital::ManifestLimits{});
  REQUIRE_FALSE(in_manifest.ok());
  CHECK(in_manifest.error().code == "DIGITAL-BLOCK-013");
}

TEST_CASE("Oversized manifest text hits the 1 MiB limit", LIMITS) {
  const std::string big = canonical_text() + std::string(digital::kMiB, ' ');
  auto out = digital::parse_manifest(big, digital::ManifestLimits{});
  REQUIRE_FALSE(out.ok());
  CHECK(out.error().code == "DIGITAL-BLOCK-018");
  CHECK(out.error().text.find("1 MiB") != std::string::npos);
}

TEST_CASE("views, files and corner keys per view are limited", LIMITS) {
  digital::ManifestLimits small;
  small.views = 2;
  auto views = digital::parse_manifest(canonical_text(), small);
  REQUIRE_FALSE(views.ok());
  CHECK(views.error().code == "DIGITAL-BLOCK-018");
  small = {};
  small.corners_per_view = 1;
  auto corners = digital::parse_manifest(canonical_text(), small);
  REQUIRE_FALSE(corners.ok());
  CHECK(corners.error().code == "DIGITAL-BLOCK-018");
  small = {};
  small.files_per_view = 0;
  auto files = digital::parse_manifest(canonical_text(), small);
  REQUIRE_FALSE(files.ok());
  CHECK(files.error().code == "DIGITAL-BLOCK-018");
}

// Regression: a block folder whose path cannot be resolved (here a symlink
// loop) made every manifest path count as inside, skipping the symlink check.
TEST_CASE("an unresolvable block folder refuses every manifest path", STORAGE) {
  Scratch scratch;
  fs::create_directory_symlink(scratch.dir / "loop", scratch.dir / "loop");
  const fs::path block = scratch.dir / "loop" / "spm";
  std::error_code ec;
  (void)fs::weakly_canonical(block, ec);
  REQUIRE(ec);  // the folder cannot be resolved
  auto status = digital::check_manifest_paths(parsed(canonical_text()), block);
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "DIGITAL-BLOCK-003");
}

// Regression: "." and ".." were valid corner keys, so a corner folder could
// be the view folder or the block folder itself.
TEST_CASE("corner keys made only of dots are refused", STORAGE) {
  for (const std::string dots : {".", "..", "..."}) {
    INFO(dots);
    CHECK_FALSE(digital::is_corner_key(dots));
    auto status = digital::check_corner_keys("lib", {dots});
    REQUIRE_FALSE(status.ok());
    CHECK(status.error().code == "DIGITAL-BLOCK-013");
  }
  CHECK(digital::is_corner_key("nom.1"));
}
