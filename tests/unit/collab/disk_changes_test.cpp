// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook C1 in the cell save path (capability hefesto-collaboration-and-diff
// "Document sync", scenario "Changed on disk before save"; Q-COLLAB-20;
// openspec/changes/m10-diff-collab task 8.2, design D3).

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>

#include "collab_fixture.hpp"
#include "fake_versions.hpp"
#include "hefesto/collab/codes.hpp"

namespace codes = hefesto::collab::codes;
using hefesto::collab::test::FakeVersions;
using hefesto::collab::test::mag;
using hefesto::collab::test::Session;

#define SYNC_TAGS "[cap:hefesto-collaboration-and-diff][req:Document sync]"

namespace {

struct Disk : Session {
  Disk() {
    editor.cell_session.host = hefesto::cell::make_memory_file_host(files(), "/w");
    editor.cell_session.disk.service = std::make_unique<FakeVersions>(files());
    write("/w/inv.mag", mag("<< metal1 >>\nrect 0 0 10 10\n"));
    REQUIRE(run("load /w/inv").ok());
    paint();
  }
  void paint() {
    REQUIRE(run("box 20 0 30 10").ok());
    REQUIRE(run("paint metal1").ok());
  }
  std::string on_disk(const std::string& path = "/w/inv.mag") { return files().read(path).value(); }
};

const std::string kOther = mag("<< metal1 >>\nrect 0 0 5 5\n");

}  // namespace

TEST_CASE("Changed on disk before save", SYNC_TAGS) {
  for (const bool compat : {true, false}) {
    Disk s;
    s.project.compat.magic_compat = compat;
    s.write("/w/inv.mag", kOther);
    const auto refused = s.run("save");
    CHECK(Session::texts(refused, codes::kSyncChanged).size() == 1);
    CHECK(s.on_disk() == kOther);
    CHECK(s.editor.cells.find("inv")->flags().modified);
    // Under the cell's name too, and still after the first refusal.
    CHECK(Session::texts(s.run("save inv"), codes::kSyncChanged).size() == 1);
    CHECK(s.on_disk() == kOther);
    // Reloading takes the file's state; saving is allowed again.
    REQUIRE(s.run("flush inv -noprompt").ok());
    s.paint();
    CHECK(Session::texts(s.run("save"), codes::kSyncChanged).empty());
    CHECK(s.on_disk() != kOther);
  }
}

TEST_CASE("the session's own saves are not changes on disk", SYNC_TAGS) {
  Disk s;
  for (int i = 0; i < 3; ++i) {
    const std::string before = s.on_disk();
    CHECK(Session::texts(s.run("save"), codes::kSyncChanged).empty());
    CHECK((i > 0 || s.on_disk() != before));
    REQUIRE(s.run("box " + std::to_string(50 + 20 * i) + " 0 " + std::to_string(60 + 20 * i) + " 10").ok());
    REQUIRE(s.run("paint metal1").ok());
  }
}

TEST_CASE("a file rewritten unchanged, removed or never loaded is saved over", SYNC_TAGS) {
  Disk s;
  s.write("/w/inv.mag", s.on_disk());
  CHECK(Session::texts(s.run("save"), codes::kSyncChanged).empty());
  s.paint();
  REQUIRE(s.files().remove("/w/inv.mag").ok());
  CHECK(Session::texts(s.run("save"), codes::kSyncChanged).empty());
  CHECK(s.files().exists("/w/inv.mag"));
}

TEST_CASE("writeall leaves a changed file alone and writes the others", SYNC_TAGS) {
  Disk s;
  s.write("/w/two.mag", mag("<< metal1 >>\nrect 0 0 1 1\n"));
  REQUIRE(s.run("load /w/two").ok());
  s.paint();
  const std::string two = s.on_disk("/w/two.mag");
  s.write("/w/inv.mag", kOther);
  const auto r = s.run("writeall force");
  CHECK(Session::texts(r, codes::kSyncChanged).size() == 1);
  CHECK(s.on_disk() == kOther);
  CHECK(s.on_disk("/w/two.mag") != two);
}

TEST_CASE("without a file-versions service nothing is checked", SYNC_TAGS) {
  Disk s;
  s.editor.cell_session.disk.service.reset();
  s.write("/w/inv.mag", kOther);
  CHECK(Session::texts(s.run("save"), codes::kSyncChanged).empty());
  CHECK(s.on_disk() != kOther);
}
