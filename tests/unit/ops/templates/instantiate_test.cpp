// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-onboarding-and-help "Template format and limits" (Q-TAPEOUT-148;
// m13-operations task 10.2): placeholder substitution, planning and writing
// on a temporary tree, and the path rules after substitution.
//
// Owner: PROJECT.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "../project/project_support.hpp"
#include "hefesto/ops/templates/codes.hpp"
#include "hefesto/ops/templates/instantiate.hpp"
#include "hefesto/ops/templates/registry.hpp"

namespace templates = hefesto::ops::templates;
namespace fs = std::filesystem;
using hefesto::test::ops::make_user_template;
using hefesto::test::ops::read_file;
using hefesto::test::ops::TempDir;
using hefesto::test::ops::tree_files;

namespace {

constexpr const char* kTag = "[cap:hefesto-onboarding-and-help][req:Template format and limits]";
const templates::Substitution kValues{"amp", "sky130A", "5740c4a81c42f9fe4af5ef2ee258a99151053d28"};

}  // namespace

TEST_CASE("the three placeholders are replaced in one pass", kTag) {
  CHECK(templates::substitute("{name}.mag on {pdk} at {pdk_version}", kValues) ==
        "amp.mag on sky130A at 5740c4a81c42f9fe4af5ef2ee258a99151053d28");
  // Other braces stay: xschem records are full of them.
  CHECK(templates::substitute("C {{name}.sym} 0 0 0 0 {name=x1} {pdk_ver} {", kValues) ==
        "C {amp.sym} 0 0 0 0 {name=x1} {pdk_ver} {");
  // A value is never scanned again.
  CHECK(templates::substitute("{name}", {"{pdk}", "sky130A", ""}) == "{pdk}");
  CHECK(templates::substitute("", kValues).empty());
}

TEST_CASE("a user template is planned and written on a temporary tree", kTag) {
  TempDir tmp;
  const auto folder = make_user_template(
      tmp.path() / "user", "mine",
      R"([{"source":"top.mag","dest":"layout/{name}.mag"},{"source":"notes.txt","dest":"{name}-{pdk}.txt","substitute":true}])",
      {{"top.mag", "magic\ntech {pdk}\n<< end >>\n"}, {"notes.txt", "{name} {pdk} {pdk_version}\n"}});
  const auto loaded = templates::read_template(folder);
  REQUIRE(loaded.ok());
  const auto planned = templates::plan_files(loaded.value(), kValues);
  REQUIRE(planned.ok());
  REQUIRE(planned.value().size() == 2);
  CHECK(planned.value()[0].dest == "layout/amp.mag");
  CHECK(planned.value()[0].bytes == "magic\ntech {pdk}\n<< end >>\n");  // not marked substitute
  CHECK(planned.value()[1].dest == "amp-sky130A.txt");
  CHECK(planned.value()[1].bytes == "amp sky130A 5740c4a81c42f9fe4af5ef2ee258a99151053d28\n");

  hefesto::platform::LocalFileSystem files;
  fs::create_directories(tmp.path() / "out");
  REQUIRE(templates::write_files(planned.value(), files, tmp.path() / "out").ok());
  CHECK(tree_files(tmp.path() / "out") == std::vector<std::string>{"amp-sky130A.txt", "layout/amp.mag"});
  CHECK(read_file(tmp.path() / "out" / "amp-sky130A.txt") == planned.value()[1].bytes);
}

TEST_CASE("the path rules hold after substitution", kTag) {
  TempDir tmp;
  const auto folder = make_user_template(tmp.path() / "user", "mine", R"([{"source":"top.mag","dest":"{name}/x"}])");
  const auto loaded = templates::read_template(folder);
  REQUIRE(loaded.ok());
  for (const char* name : {"..", "a/../..", ""}) {
    CAPTURE(name);
    const auto planned = templates::plan_files(loaded.value(), {name, "sky130A", "v"});
    REQUIRE_FALSE(planned.ok());
    CHECK(planned.error().code == templates::codes::kPath);
  }
}

TEST_CASE("nothing is written through a symbolic link in the target", kTag) {
  TempDir tmp;
  hefesto::platform::LocalFileSystem files;
  fs::create_directories(tmp.path() / "out");
  fs::create_directories(tmp.path() / "victim");
  fs::create_directory_symlink(tmp.path() / "victim", tmp.path() / "out" / "layout");
  const std::vector<templates::PlannedFile> planned = {{"layout/amp.mag", "x"}};
  const auto written = templates::write_files(planned, files, tmp.path() / "out");
  REQUIRE_FALSE(written.ok());
  CHECK(written.error().code == templates::codes::kSymlink);
  CHECK(fs::is_empty(tmp.path() / "victim"));
}

TEST_CASE("built-in templates instantiate with the expected files", kTag) {
  const auto registry = templates::Registry::builtin();
  const auto* analog = registry.find("analog-block", "gf180mcuD");
  REQUIRE(analog != nullptr);
  const auto planned = templates::plan_files(*analog, {"amp", "gf180mcuD", "v1"});
  REQUIRE(planned.ok());
  std::vector<std::string> dests;
  for (const auto& file : planned.value()) {
    dests.push_back(file.dest);
  }
  CHECK(dests == std::vector<std::string>{"README.md", "amp.mag", "amp.sch", "amp.sym", "tb_amp.sch"});
  CHECK(planned.value()[4].bytes.find("C {amp.sym} 300 0 0 0 {name=x1}") != std::string::npos);
  CHECK(planned.value()[4].bytes.find("write tb_amp.raw") != std::string::npos);
  CHECK(planned.value()[1].bytes.find("tech gf180mcuD\n") != std::string::npos);
}
