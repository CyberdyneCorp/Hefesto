// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// No side channels (agent-mcp-server "Tool classes and allowlist":
// "Technology reload is not a tool"; design D12; m11-agent-mcp-server task
// 9.5) and the audit log's hold on edit and run calls after a failed write
// ("Audit log and provenance"; task 9.4).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/cmd/host_access.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/safety/audit_log.hpp"
#include "hefesto/mcp/tools/call_context.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/platform/file_system.hpp"
#include "server/server_fixture.hpp"

namespace mcp = hefesto::mcp;
namespace tools = hefesto::mcp::tools;
namespace safety = hefesto::mcp::safety;
using hefesto::mcp::Json;

#define CLASSES_TAGS "[cap:agent-mcp-server][req:Tool classes and allowlist]"
#define AUDIT_TAGS "[cap:agent-mcp-server][req:Audit log and provenance]"

TEST_CASE("Technology reload is not a tool: no tool may run a side-channel command", CLASSES_TAGS) {
  tools::Registry registry;
  for (const char* command : {"source", "shell", "quit", "exit", "crash"}) {
    tools::ToolDescriptor d = mcp::test::descriptor("reach_" + std::string{command}, tools::ToolClass::edit);
    d.commands = {command};
    const auto added = registry.add(std::move(d), [](tools::CallContext&, const Json&) {
      return tools::ToolResult::ok("");
    });
    REQUIRE_FALSE(added.ok());
    CHECK(added.error().code == mcp::codes::kCommandRefused);
  }
  CHECK(registry.all().empty());
}

TEST_CASE("commands that change the technology or the PDKs are refused to agents", CLASSES_TAGS) {
  using hefesto::cmd::refused_for_agent;
  CHECK(refused_for_agent("tech", {"load", "sky130A"}));
  CHECK(refused_for_agent("tech", {"revert"}));
  CHECK(refused_for_agent("pdk", {"install", "sky130"}));
  CHECK(refused_for_agent("pdk", {"remove", "sky130A"}));
  CHECK(refused_for_agent("pdk", {"enable", "sky130A"}));
  CHECK(refused_for_agent("::magic::source", {"x.tcl"}));
  // Queries stay available.
  CHECK_FALSE(refused_for_agent("tech", {"name"}));
  CHECK_FALSE(refused_for_agent("pdk", {"list"}));
  CHECK_FALSE(refused_for_agent("paint", {"metal1"}));
}

TEST_CASE("Project settings cannot be changed by an agent command", CLASSES_TAGS) {
  using hefesto::cmd::refused_for_agent;
  CHECK(refused_for_agent("setting", {"set", "magic-compat", "off"}));
  CHECK(refused_for_agent("::magic::setting", {"set", "magic-compat", "on"}));
  CHECK_FALSE(refused_for_agent("setting", {"get", "magic-compat"}));
  CHECK_FALSE(refused_for_agent("setting", {}));
}

namespace {

// A file system whose appends fail once `fail` is set.
class SwitchableFileSystem final : public hefesto::platform::FileSystem {
 public:
  bool fail = false;
  hefesto::diag::Outcome<std::string> read(const hefesto::platform::Path& p) override { return mem_.read(p); }
  hefesto::diag::Status write_atomic(const hefesto::platform::Path& p, std::string_view d) override {
    return mem_.write_atomic(p, d);
  }
  hefesto::diag::Status append(const hefesto::platform::Path& p, std::string_view d) override {
    return fail ? hefesto::diag::Status{hefesto::diag::make("PLATFORM-IO-001", "disk full")} : mem_.append(p, d);
  }
  bool exists(const hefesto::platform::Path& p) override { return mem_.exists(p); }
  hefesto::diag::Outcome<std::uint64_t> size(const hefesto::platform::Path& p) override { return mem_.size(p); }
  hefesto::diag::Outcome<std::vector<hefesto::platform::Path>> list(const hefesto::platform::Path& p) override {
    return mem_.list(p);
  }
  hefesto::diag::Status create_directories(const hefesto::platform::Path& p) override {
    return mem_.create_directories(p);
  }
  hefesto::diag::Status rename(const hefesto::platform::Path& a, const hefesto::platform::Path& b) override {
    return mem_.rename(a, b);
  }
  hefesto::diag::Status remove(const hefesto::platform::Path& p) override { return mem_.remove(p); }

 private:
  hefesto::platform::MemoryFileSystem mem_;
};

}  // namespace

TEST_CASE("a failed audit write stops edit and run calls, read calls go on", AUDIT_TAGS) {
  SwitchableFileSystem files;
  safety::AuditOptions options;
  options.project = "/p";
  options.session_id = "s1";
  auto log = safety::AuditLog::open(files, options);
  REQUIRE(log.ok());
  tools::Registry registry;
  int runs = 0;
  const auto count = [&runs](tools::CallContext&, const Json&) {
    ++runs;
    return tools::ToolResult::ok("done");
  };
  REQUIRE(registry.add(mcp::test::descriptor("look", tools::ToolClass::read), count).ok());
  REQUIRE(registry.add(mcp::test::descriptor("change", tools::ToolClass::edit), count).ok());
  REQUIRE(registry.add(mcp::test::descriptor("check", tools::ToolClass::run), count).ok());
  tools::CallContext context;
  context.grant = tools::Grant::all();
  context.audit = log.value().get();
  context.client = "c";

  auto first = registry.call("change", Json::object(), context);
  REQUIRE(first.ok());
  CHECK_FALSE(first.value().is_error);
  CHECK(runs == 1);

  files.fail = true;
  static_cast<void>(registry.call("look", Json::object(), context));  // its record fails
  CHECK_FALSE(log.value()->writable());
  for (const char* name : {"change", "check"}) {
    auto refused = registry.call(name, Json::object(), context);
    REQUIRE(refused.ok());
    CHECK(refused.value().is_error);
    REQUIRE_FALSE(refused.value().diagnostics.empty());
    CHECK(refused.value().diagnostics.front().code == mcp::codes::kAuditNotWritable);
  }
  CHECK(runs == 2);
  auto read = registry.call("look", Json::object(), context);
  REQUIRE(read.ok());
  CHECK_FALSE(read.value().is_error);
  CHECK(runs == 3);
}

TEST_CASE("audit records of the server's calls", AUDIT_TAGS) {
  mcp::AuditRecord record;
  record.kind = "tool";
  record.session_id = "s1";
  record.client = "c";
  record.request_id = "7";
  record.tool = "paint";
  record.tool_class = "edit";
  record.arguments = Json{{"cell", "inv"}};
  record.outcome = "ok";
  record.cells_changed = {"inv"};
  record.duration = std::chrono::milliseconds{12};
  record.extra = Json{{"clientVersion", "1.0"}};
  const Json j = safety::audit_json(record, "stdio");
  CHECK(j["method"] == "tools/call");
  CHECK(j["tool"] == "paint");
  CHECK(j["class"] == "edit");
  CHECK(j["outcome"] == "ok");
  CHECK(j["cells_changed"] == Json::array({"inv"}));
  CHECK(j["client"]["name"] == "c");
  CHECK(j["client"]["version"] == "1.0");
  CHECK(j["transport"] == "stdio");
  CHECK(j["duration_ms"] == 12);
  record.kind = "exit";
  CHECK_FALSE(safety::audit_json(record, "stdio").contains("method"));
}
