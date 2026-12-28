// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-onboarding-and-help "New-project command and atomic creation"
// (Q-TAPEOUT-147; m13-operations task 10.3): name and folder rules, PDK
// resolution, the project file, atomic creation and its failure paths, in
// both magic-compat modes where the scenario says so.
//
// Owner: PROJECT.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "hefesto/app/project_file.hpp"
#include "hefesto/ops/project/codes.hpp"
#include "hefesto/ops/project/project.hpp"
#include "hefesto/ops/templates/registry.hpp"
#include "project_support.hpp"

namespace project = hefesto::ops::project;
namespace templates = hefesto::ops::templates;
namespace fs = std::filesystem;
using hefesto::test::ops::children;
using hefesto::test::ops::FailingFileSystem;
using hefesto::test::ops::FakePdks;
using hefesto::test::ops::kOpenPdksPin;
using hefesto::test::ops::read_file;
using hefesto::test::ops::TempDir;
using hefesto::test::ops::tree_files;
using hefesto::test::ops::write_file;

namespace {

constexpr const char* kTag = "[cap:hefesto-onboarding-and-help][req:New-project command and atomic creation]";

project::NewProjectRequest request_for(const fs::path& folder, std::string tpl = "analog-block",
                                       std::string pdk = "sky130A") {
  project::NewProjectRequest request;
  request.template_id = std::move(tpl);
  request.pdk = std::move(pdk);
  request.folder = folder;
  return request;
}

hefesto::diag::Outcome<project::ProjectCreated> run(const project::NewProjectRequest& request,
                                                    const project::PdkVersions& pdks = FakePdks{}) {
  static const auto registry = templates::Registry::builtin();
  hefesto::platform::LocalFileSystem files;
  return project::create(request, registry, pdks, files, {[] { return std::string{"00000000"}; }});
}

}  // namespace

TEST_CASE("project names follow [A-Za-z][A-Za-z0-9_]{0,63}", kTag) {
  for (const char* good : {"a", "amp_1", "Z9", "a234567890123456789012345678901234567890123456789012345678901234"}) {
    CAPTURE(good);
    CHECK(project::valid_project_name(good));
  }
  for (const char* bad : {"", "1amp", "_a", "a-b", "a.b", "a b", "ä",
                          "a2345678901234567890123456789012345678901234567890123456789012345"}) {
    CAPTURE(bad);
    CHECK_FALSE(project::valid_project_name(bad));
  }
  TempDir tmp;
  const auto created = run(request_for(tmp.path() / "1bad"));
  REQUIRE_FALSE(created.ok());
  CHECK(created.error().code == project::codes::kName);
  CHECK(children(tmp.path()).empty());
}

TEST_CASE("Folder not empty", kTag) {
  // Scenario: a folder that holds a file; `project new -template analog-block
  // -pdk sky130A <folder>` fails with OPS-PROJECT naming the folder, and
  // nothing is written. Both magic-compat modes.
  for (const bool magic_compat : {true, false}) {
    CAPTURE(magic_compat);
    TempDir tmp;
    write_file(tmp.path() / "proj" / "keep.txt", "mine");
    auto request = request_for(tmp.path() / "proj");
    request.magic_compat = magic_compat;
    const auto created = run(request);
    REQUIRE_FALSE(created.ok());
    CHECK(created.error().code == project::codes::kFolderNotEmpty);
    CHECK(created.error().text.find((tmp.path() / "proj").string()) != std::string::npos);
    CHECK(tree_files(tmp.path()) == std::vector<std::string>{"proj/keep.txt"});
    CHECK(read_file(tmp.path() / "proj" / "keep.txt") == "mine");
  }
}

TEST_CASE("a file, a link or a missing parent is refused before anything is written", kTag) {
  TempDir tmp;
  write_file(tmp.path() / "file", "x");
  CHECK(run(request_for(tmp.path() / "file")).error().code == project::codes::kFolderNotEmpty);
  fs::create_directories(tmp.path() / "empty_target");
  fs::create_directory_symlink(tmp.path() / "empty_target", tmp.path() / "link");
  CHECK(run(request_for(tmp.path() / "link")).error().code == project::codes::kFolderNotEmpty);
  CHECK(fs::is_empty(tmp.path() / "empty_target"));
  CHECK(run(request_for(tmp.path() / "no" / "proj")).error().code == project::codes::kParentMissing);
  CHECK_FALSE(fs::exists(tmp.path() / "no"));
}

TEST_CASE("an empty folder becomes the project", kTag) {
  TempDir tmp;
  fs::create_directories(tmp.path() / "amp");
  const auto created = run(request_for(tmp.path() / "amp" / ""));
  REQUIRE(created.ok());
  CHECK(created.value().name == "amp");
  CHECK(children(tmp.path()) == std::vector<std::string>{"amp"});
  CHECK(tree_files(tmp.path() / "amp") ==
        std::vector<std::string>{"README.md", "amp.mag", "amp.sch", "amp.sym", "hefesto.project", "tb_amp.sch"});
}

TEST_CASE("the project file pins the PDK and records the settings", kTag) {
  TempDir tmp;
  auto request = request_for(tmp.path() / "amp");
  request.units = "microns";
  request.magic_compat = false;
  const auto created = run(request);
  REQUIRE(created.ok());
  CHECK(created.value().top_cell == "amp");
  CHECK(created.value().pdk_version == kOpenPdksPin);
  hefesto::platform::LocalFileSystem files;
  const auto loaded = hefesto::app::load_project(files, tmp.path() / "amp");
  REQUIRE(loaded.ok());
  const auto& p = loaded.value();
  REQUIRE(p.pdk.has_value());
  CHECK(p.pdk->family == "sky130");
  CHECK(p.pdk->variant == "sky130A");
  CHECK(p.pdk->version == kOpenPdksPin);
  CHECK_FALSE(p.settings.compat.magic_compat);
  CHECK(p.extra_settings.at("units") == "microns");
  CHECK(p.workspace.empty());  // no per-user workspace in a new project (Q-COLLAB-28); top_cell says what opens
  CHECK(p.extra_settings.count("agent-provider") == 0);  // the default provider "none" writes nothing
}

TEST_CASE("magic-compat defaults to ON from the template", kTag) {
  TempDir tmp;
  REQUIRE(run(request_for(tmp.path() / "amp", "empty-layout", "gf180mcu")).ok());
  hefesto::platform::LocalFileSystem files;
  const auto loaded = hefesto::app::load_project(files, tmp.path() / "amp");
  REQUIRE(loaded.ok());
  CHECK(loaded.value().settings.compat.magic_compat);
  CHECK(loaded.value().pdk->variant == "gf180mcuD");  // a family name selects its default variant
}

TEST_CASE("bad setting values are refused", kTag) {
  TempDir tmp;
  auto request = request_for(tmp.path() / "amp");
  request.units = "furlongs";
  const auto created = run(request);
  REQUIRE_FALSE(created.ok());
  CHECK(created.error().code == project::codes::kSetting);
  CHECK(children(tmp.path()).empty());
}

TEST_CASE("a missing PDK names the install command", kTag) {
  TempDir tmp;
  const FakePdks none{{}};
  const auto created = run(request_for(tmp.path() / "amp"), none);
  REQUIRE_FALSE(created.ok());
  CHECK(created.error().code == project::codes::kPdkMissing);
  CHECK(created.error().text.find("pdk install sky130A latest") != std::string::npos);

  auto pinned = request_for(tmp.path() / "amp");
  pinned.pdk_version = "0123456789abcdef0123456789abcdef01234567";
  const auto missing_version = run(pinned);
  REQUIRE_FALSE(missing_version.ok());
  CHECK(missing_version.error().code == project::codes::kPdkMissing);
  CHECK(missing_version.error().text.find("pdk install sky130A 0123456789abcdef0123456789abcdef01234567") !=
        std::string::npos);
  CHECK(children(tmp.path()).empty());
}

TEST_CASE("the PDK version: given, prefix, enabled, or the only one", kTag) {
  const std::string other = "0fe599b2afb6708d281543108caf8310912f54af";
  const FakePdks two{{{"sky130", "sky130A", std::string{kOpenPdksPin}, {"sky130_fd_sc_hd"}, false},
                      {"sky130", "sky130A", other, {}, false}}};
  TempDir tmp;
  const auto ambiguous = run(request_for(tmp.path() / "a"), two);
  REQUIRE_FALSE(ambiguous.ok());
  CHECK(ambiguous.error().code == project::codes::kPdkVersion);

  auto by_prefix = request_for(tmp.path() / "b");
  by_prefix.pdk_version = "0fe599b";
  REQUIRE(run(by_prefix, two).ok());
  hefesto::platform::LocalFileSystem files;
  CHECK(hefesto::app::load_project(files, tmp.path() / "b").value().pdk->version == other);

  auto by_hash = request_for(tmp.path() / "c");
  by_hash.pdk_version = std::string{kOpenPdksPin};
  REQUIRE(run(by_hash, two).ok());
  CHECK(hefesto::app::load_project(files, tmp.path() / "c").value().pdk->libraries ==
        std::vector<std::string>{"sky130_fd_sc_hd"});

  const FakePdks enabled{{{"sky130", "sky130A", std::string{kOpenPdksPin}, {}, false},
                          {"sky130", "sky130A", other, {}, true}}};
  REQUIRE(run(request_for(tmp.path() / "d"), enabled).ok());
  CHECK(hefesto::app::load_project(files, tmp.path() / "d").value().pdk->version == other);
}

TEST_CASE("an unknown template for the PDK is refused", kTag) {
  TempDir tmp;
  const auto created = run(request_for(tmp.path() / "amp", "std-cell"));
  REQUIRE_FALSE(created.ok());
  CHECK(created.error().code == project::codes::kNoTemplate);
  CHECK(children(tmp.path()).empty());
}

TEST_CASE("an interrupted creation leaves no partial folder", kTag) {
  // The analog block writes five template files and hefesto.project: a
  // failure at each write leaves the parent folder as it was.
  const auto registry = templates::Registry::builtin();
  for (std::size_t fail_at = 1; fail_at <= 6; ++fail_at) {
    CAPTURE(fail_at);
    TempDir tmp;
    FailingFileSystem files{fail_at};
    const auto created = project::create(request_for(tmp.path() / "amp"), registry, FakePdks{}, files);
    REQUIRE_FALSE(created.ok());
    CHECK(created.error().code == project::codes::kWriteFailed);
    CHECK(created.error().text.find("injected write failure") != std::string::npos);
    CHECK(children(tmp.path()).empty());
  }
  TempDir tmp;
  FailingFileSystem files{7};
  REQUIRE(project::create(request_for(tmp.path() / "amp"), registry, FakePdks{}, files).ok());
  CHECK(files.writes() == 6);
  CHECK(children(tmp.path()) == std::vector<std::string>{"amp"});
}

TEST_CASE("a leftover temporary folder of the same name is not reused", kTag) {
  TempDir tmp;
  fs::create_directories(tmp.path() / ".amp.hefesto-new-00000000");
  const auto created = run(request_for(tmp.path() / "amp"));
  REQUIRE_FALSE(created.ok());
  CHECK(created.error().code == project::codes::kWriteFailed);
  CHECK(children(tmp.path()) == std::vector<std::string>{".amp.hefesto-new-00000000"});
}

TEST_CASE("the wizard's command line quotes what needs quoting", "[cap:hefesto-onboarding-and-help][req:New-project wizard]") {
  project::NewProjectRequest request;
  request.template_id = "analog-block";
  request.pdk = "sky130A";
  request.folder = "/home/me/my designs/amp";
  CHECK(project::command_line(request) == "project new -template analog-block -pdk sky130A {/home/me/my designs/amp}");
  request.pdk_version = "5740c4a";
  request.units = "microns";
  request.magic_compat = false;
  request.folder = "work/amp";
  CHECK(project::command_line(request) ==
        "project new -template analog-block -pdk sky130A@5740c4a -units microns -magic-compat off work/amp");
  request.folder = "a{b";
  CHECK(project::command_line(request).ends_with(" a\\{b"));
  request.folder = "work/amp";
  request.agent_provider = "offline";
  CHECK(project::command_line(request) ==
        "project new -template analog-block -pdk sky130A@5740c4a -units microns -magic-compat off -agent offline "
        "work/amp");
  CHECK(project::valid_agent_provider("offline"));
  CHECK_FALSE(project::valid_agent_provider("none;rm"));
  CHECK_FALSE(project::valid_agent_provider("Offline"));
  CHECK_FALSE(project::valid_agent_provider(std::string(33, 'a')));
}
