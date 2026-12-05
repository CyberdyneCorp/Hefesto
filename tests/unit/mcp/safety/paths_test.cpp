// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Paths in tool arguments (agent-mcp-server "Path sandboxing"; Q-AGENT-24).

#include <catch2/catch_test_macros.hpp>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/safety/paths.hpp"
#include "mcp_test_dir.hpp"

namespace safety = hefesto::mcp::safety;
namespace codes = hefesto::mcp::codes;
using safety::PathAccess;

namespace {

hefesto::script::SandboxPolicy project_policy(const hefesto::platform::Path& project,
                                              const hefesto::platform::Path& pdk) {
  hefesto::script::SandboxPolicy policy;
  policy.granted_roots = {project};
  policy.read_only_roots = {pdk};
  return policy;
}

}  // namespace

TEST_CASE("Escape through a link", "[cap:agent-mcp-server][req:Path sandboxing]") {
  hefesto::mcp::test::TestDir dir;
  const auto project = dir.path() / "p";
  const auto outside = dir.path() / "etc";
  std::filesystem::create_directories(project);
  std::filesystem::create_directories(outside);
  std::filesystem::create_directory_symlink(outside, project / "out");
  const auto policy = project_policy(project, dir.path() / "pdk");
  const auto resolved = safety::resolve_tool_path("out/inv.mag", project, policy, PathAccess::write);
  REQUIRE_FALSE(resolved.ok());
  CHECK(resolved.error().code == codes::kPathOutsideSandbox);
  CHECK_FALSE(std::filesystem::exists(outside / "inv.mag"));
}

TEST_CASE("dot-dot and absolute paths outside the project are refused",
          "[cap:agent-mcp-server][req:Path sandboxing]") {
  hefesto::mcp::test::TestDir dir;
  const auto project = dir.path() / "p";
  std::filesystem::create_directories(project / "lib");
  const auto policy = project_policy(project, dir.path() / "pdk");
  CHECK(safety::resolve_tool_path("../x.mag", project, policy, PathAccess::write).error().code ==
        codes::kPathOutsideSandbox);
  CHECK(safety::resolve_tool_path("lib/../../x.mag", project, policy, PathAccess::read).error().code ==
        codes::kPathOutsideSandbox);
  CHECK(safety::resolve_tool_path((dir.path() / "x.mag").string(), project, policy, PathAccess::read).error().code ==
        codes::kPathOutsideSandbox);
  CHECK(safety::resolve_tool_path("", project, policy, PathAccess::read).error().code ==
        codes::kPathOutsideSandbox);
  CHECK(safety::resolve_tool_path(std::string_view{"a\0b", 3}, project, policy, PathAccess::read).error().code ==
        codes::kPathOutsideSandbox);
  // Inside the project: relative and absolute forms give the same path.
  const auto relative = safety::resolve_tool_path("lib/inv.mag", project, policy, PathAccess::write);
  REQUIRE(relative.ok());
  CHECK(relative.value() == project / "lib" / "inv.mag");
  const auto absolute = safety::resolve_tool_path((project / "lib/inv.mag").string(), project, policy,
                                                  PathAccess::write);
  REQUIRE(absolute.ok());
  CHECK(absolute.value() == relative.value());
}

TEST_CASE("the PDK store is read-only to tools", "[cap:agent-mcp-server][req:Path sandboxing]") {
  hefesto::mcp::test::TestDir dir;
  const auto project = dir.path() / "p";
  const auto pdk = dir.path() / "pdk";
  std::filesystem::create_directories(project);
  std::filesystem::create_directories(pdk / "lib");
  const auto policy = project_policy(project, pdk);
  CHECK(safety::resolve_tool_path((pdk / "lib" / "a.mag").string(), project, policy, PathAccess::read).ok());
  CHECK(safety::resolve_tool_path((pdk / "lib" / "a.mag").string(), project, policy, PathAccess::write)
            .error()
            .code == codes::kPathOutsideSandbox);
}

TEST_CASE("file URIs pass the same check and client roots never widen it",
          "[cap:agent-mcp-server][req:Path sandboxing]") {
  hefesto::mcp::test::TestDir dir;
  const auto project = dir.path() / "p";
  std::filesystem::create_directories(project);
  const auto policy = project_policy(project, dir.path() / "pdk");
  const auto inside = "file://" + (project / "a%20b.mag").generic_string();
  const auto ok = safety::resolve_tool_path(inside, project, policy, PathAccess::write);
  REQUIRE(ok.ok());
  CHECK(ok.value() == project / "a b.mag");
  // A client that announced "/" as a root still cannot reach outside the project.
  CHECK(safety::resolve_tool_path("file:///etc/passwd", project, policy, PathAccess::read).error().code ==
        codes::kPathOutsideSandbox);
  CHECK(safety::resolve_tool_path("file://otherhost/x", project, policy, PathAccess::read).error().code ==
        codes::kPathOutsideSandbox);
  CHECK_FALSE(safety::file_uri_path("file:///a%2").has_value());
  CHECK_FALSE(safety::file_uri_path("file:///a%00b").has_value());
  CHECK(safety::file_uri_path("file://localhost/tmp/x") == hefesto::platform::Path{"/tmp/x"});
}

TEST_CASE("file URIs of written files are absolute and read back", "[cap:agent-mcp-server][req:MCP input limits]") {
  // Regression: the cut netlist was linked as "file:" plus a relative path,
  // which is not a file URI.
  const hefesto::platform::Path path{"/p/a b/inv#1%.spice"};
  const std::string uri = safety::file_uri(path);
  CHECK(uri == "file:///p/a%20b/inv%231%25.spice");
  CHECK(safety::file_uri_path(uri) == path);
}
