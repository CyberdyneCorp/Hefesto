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

  REQUIRE(fs.remove(project / "a.mag").ok());
  CHECK(std::filesystem::exists(project / "a.mag"));
  REQUIRE(fs.rename(project / "a.mag", project / "b.mag").ok());
  CHECK(read_file(project / "a.mag") == "a\n");
  CHECK_FALSE(std::filesystem::exists(project / "b.mag"));
  CHECK(read_file(root / "b.mag") == "a\n");
  REQUIRE(fs.append(project / "log.txt", "two\n").ok());
  CHECK(read_file(project / "log.txt") == "one\n");
  CHECK(fs.read(project / "log.txt").value() == "one\ntwo\n");
  // The listing shows the scratch files beside the project's.
  const auto listed = fs.list(project);
  REQUIRE(listed.ok());
  CHECK(std::find(listed.value().begin(), listed.value().end(), project / "b.mag") != listed.value().end());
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
