// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Copies of the files a conflict resolution replaces (capability
// hefesto-collaboration-and-diff "Document sync"; Q-COLLAB-34), on the disk.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <string_view>

#include "hefesto/cell/replaced_files.hpp"
#include "hefesto/cell/session.hpp"
#include "hefesto/collab/codes.hpp"

namespace cell = hefesto::cell;
namespace fs = std::filesystem;

#define SYNC_TAGS "[cap:hefesto-collaboration-and-diff][req:Document sync]"

namespace {

struct Folder {
  fs::path path = fs::temp_directory_path() / ("hefesto-replaced-" + std::to_string(std::random_device{}()));
  Folder() { fs::create_directories(path); }
  ~Folder() {
    std::error_code ignored;
    fs::remove_all(path, ignored);
  }
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
};

cell::PathVariables variables(const std::string& home, std::optional<std::string> state) {
  cell::PathVariables vars;
  vars.variable = [state](std::string_view name) { return name == "XDG_STATE_HOME" ? state : std::nullopt; };
  vars.home_of = [home](std::string_view) { return home.empty() ? std::nullopt : std::optional{home}; };
  return vars;
}

}  // namespace

TEST_CASE("each replaced file is kept in a private folder of its own", SYNC_TAGS) {
  const Folder dir;
  hefesto::platform::LocalFileSystem files;
  cell::CellSession session;
  const fs::path file = dir.path / "work" / "inv.mag";
  fs::create_directories(file.parent_path());
  const auto vars = variables(dir.path.string(), std::nullopt);
  const auto none = cell::keep_replaced_file(files, session, vars, file);
  REQUIRE(none.ok());
  CHECK_FALSE(none.value());  // nothing to lose

  const std::string bytes("one\0two\r\n", 9);
  REQUIRE(files.write_atomic(file, bytes).ok());
  const auto first = cell::keep_replaced_file(files, session, vars, file);
  REQUIRE(first.ok());
  REQUIRE(first.value());
  REQUIRE(files.write_atomic(file, "later").ok());
  const auto second = cell::keep_replaced_file(files, session, vars, file);
  REQUIRE(second.ok());
  REQUIRE(second.value());
  CHECK(*first.value() != *second.value());
  CHECK(files.read(*first.value()).value() == bytes);
  CHECK(files.read(*second.value()).value() == "later");

  // Under the home folder's state, never beside the cell, and no cell name.
  CHECK(first.value()->filename() == "inv.mag.replaced");
  CHECK(first.value()->string().starts_with(dir.path.string()));
  CHECK_FALSE(first.value()->string().starts_with(file.parent_path().string()));
  CHECK(files.list(file.parent_path()).value().size() == 1);
  for (const fs::path& folder : {first.value()->parent_path(), first.value()->parent_path().parent_path()}) {
    CHECK((fs::status(folder).permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
  }
}

TEST_CASE("a replaced file that cannot be kept is an error", SYNC_TAGS) {
  const Folder dir;
  hefesto::platform::LocalFileSystem files;
  cell::CellSession session;
  const fs::path file = dir.path / "inv.mag";
  REQUIRE(files.write_atomic(file, "layout").ok());
  const auto refused = [&](const cell::PathVariables& vars) {
    const auto kept = cell::keep_replaced_file(files, session, vars, file);
    REQUIRE_FALSE(kept.ok());
    CHECK(kept.error().code == hefesto::collab::codes::kSyncBackup);
    CHECK(files.read(file).value() == "layout");
  };
  refused(variables("", std::nullopt));         // no home
  refused(variables(file.string(), std::nullopt));  // the folder cannot be made below a file
}
