// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Headless scratch mode (agent-mcp-server "Scratch-session isolation";
// Q-AGENT-20; design D15).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

#include "../safety/mcp_test_dir.hpp"
#include "hefesto/mcp/scratch/redirecting_file_system.hpp"
#include "hefesto/platform/file_system.hpp"

namespace scratch = hefesto::mcp::scratch;
using hefesto::mcp::test::read_file;
using hefesto::mcp::test::TestDir;
using hefesto::mcp::test::write_file;

TEST_CASE("Headless scratch save", "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  TestDir dir;
  const auto project = dir.path() / "p";
  write_file(project / "lib" / "inv.mag", "original\n");
  hefesto::platform::LocalFileSystem local;
  scratch::RedirectingFileSystem fs{local, project, "s1"};

  REQUIRE(fs.write_atomic(project / "lib" / "inv.mag", "edited\n").ok());
  CHECK(read_file(project / ".hefesto" / "mcp" / "scratch" / "s1" / "lib" / "inv.mag") == "edited\n");
  CHECK(read_file(project / "lib" / "inv.mag") == "original\n");
  // The agent reads back what it saved.
  CHECK(fs.read(project / "lib" / "inv.mag").value() == "edited\n");
  CHECK(scratch::scratch_path(project, "s1", "lib/inv.mag") ==
        project / ".hefesto" / "mcp" / "scratch" / "s1" / "lib" / "inv.mag");
}

TEST_CASE("scratch mode never changes or removes a project file",
          "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  TestDir dir;
  const auto project = dir.path() / "p";
  write_file(project / "a.mag", "a\n");
  write_file(project / "log.txt", "one\n");
  hefesto::platform::LocalFileSystem local;
  scratch::RedirectingFileSystem fs{local, project, "s2"};
  const auto root = fs.root();

  REQUIRE(fs.rename(project / "a.mag", project / "b.mag").ok());
  CHECK(read_file(project / "a.mag") == "a\n");
  CHECK_FALSE(std::filesystem::exists(project / "b.mag"));
  CHECK(read_file(root / "b.mag") == "a\n");
  REQUIRE(fs.remove(project / "b.mag").ok());
  CHECK_FALSE(std::filesystem::exists(root / "b.mag"));
  REQUIRE(fs.write_atomic(project / "b.mag", "b\n").ok());
  REQUIRE(fs.remove(project / "a.mag").ok());
  CHECK(std::filesystem::exists(project / "a.mag"));
  REQUIRE(fs.append(project / "log.txt", "two\n").ok());
  CHECK(read_file(project / "log.txt") == "one\n");
  CHECK(fs.read(project / "log.txt").value() == "one\ntwo\n");
  // The listing shows the scratch files beside the project's.
  const auto listed = fs.list(project);
  REQUIRE(listed.ok());
  CHECK(std::find(listed.value().begin(), listed.value().end(), project / "b.mag") != listed.value().end());
}

// Regression: save_cell with overwrite moves the old file aside before
// `save`; in scratch mode the project file stayed visible, so `save` asked
// whether to overwrite it and the call failed with MCP-TOOL-007.
TEST_CASE("a project file moved or removed in scratch mode is hidden from the session",
          "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  TestDir dir;
  const auto project = dir.path() / "p";
  write_file(project / "lib" / "inv.mag", "original\n");
  write_file(project / "lib" / "nand.mag", "nand\n");
  hefesto::platform::LocalFileSystem local;
  scratch::RedirectingFileSystem fs{local, project, "s4"};

  REQUIRE(fs.rename(project / "lib" / "inv.mag", project / "lib" / "inv.mag.aside").ok());
  CHECK_FALSE(fs.exists(project / "lib" / "inv.mag"));
  CHECK_FALSE(fs.read(project / "lib" / "inv.mag").ok());
  CHECK(fs.read(project / "lib" / "inv.mag.aside").value() == "original\n");
  REQUIRE(fs.write_atomic(project / "lib" / "inv.mag", "new\n").ok());  // a write shows it again
  CHECK(fs.read(project / "lib" / "inv.mag").value() == "new\n");
  CHECK(read_file(project / "lib" / "inv.mag") == "original\n");

  REQUIRE(fs.remove(project / "lib" / "nand.mag").ok());
  CHECK_FALSE(fs.exists(project / "lib" / "nand.mag"));
  const auto listed = fs.list(project / "lib");
  REQUIRE(listed.ok());
  CHECK(std::find(listed.value().begin(), listed.value().end(), project / "lib" / "nand.mag") ==
        listed.value().end());
  CHECK(read_file(project / "lib" / "nand.mag") == "nand\n");  // still on disk
  REQUIRE(fs.append(project / "lib" / "nand.mag", "fresh\n").ok());
  CHECK(fs.read(project / "lib" / "nand.mag").value() == "fresh\n");  // not the hidden content
}

TEST_CASE("scratch mode leaves paths outside the project alone",
          "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  TestDir dir;
  const auto project = dir.path() / "p";
  std::filesystem::create_directories(project);
  hefesto::platform::LocalFileSystem local;
  scratch::RedirectingFileSystem fs{local, project, "s3"};
  CHECK_FALSE(fs.redirect(dir.path() / "other" / "x.mag").has_value());
  CHECK_FALSE(fs.redirect(project / ".." / "x.mag").has_value());
  CHECK_FALSE(fs.redirect(fs.root() / "x.mag").has_value());
  CHECK(fs.redirect(project / "x" / ".." / "y.mag") == fs.root() / "y.mag");
}

TEST_CASE("scratch session ids are single path components",
          "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  CHECK(scratch::valid_session_id("s1"));
  CHECK(scratch::valid_session_id("20261204T101500Z-4f2a"));
  CHECK_FALSE(scratch::valid_session_id(""));
  CHECK_FALSE(scratch::valid_session_id(".."));
  CHECK_FALSE(scratch::valid_session_id("a/b"));
  CHECK_FALSE(scratch::valid_session_id(std::string(65, 'a')));
}
