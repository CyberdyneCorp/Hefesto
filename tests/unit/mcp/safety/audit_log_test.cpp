// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP audit log and the HEFESTO_agent provenance property
// (agent-mcp-server "Audit log and provenance"; Q-AGENT-27).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>

#include <nlohmann/json.hpp>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/safety/audit_log.hpp"
#include "hefesto/mcp/safety/provenance.hpp"
#include "hefesto/platform/file_system.hpp"
#include "mcp_test_dir.hpp"

namespace safety = hefesto::mcp::safety;
namespace codes = hefesto::mcp::codes;
using Json = nlohmann::ordered_json;
using Clock = std::chrono::system_clock;

namespace {

// 2026-12-04T10:15:30.250Z
Clock::time_point fixed_time() {
  return Clock::from_time_t(1'796'379'330) + std::chrono::milliseconds{250};
}

safety::AuditOptions options_for(const hefesto::platform::Path& project) {
  safety::AuditOptions o;
  o.project = project;
  o.session_id = "s1";
  o.now = fixed_time;
  return o;
}

std::vector<Json> lines(const hefesto::platform::Path& file) {
  std::vector<Json> out;
  std::string text = hefesto::mcp::test::read_file(file);
  std::size_t start = 0;
  while (start < text.size()) {
    const auto end = text.find('\n', start);
    out.push_back(Json::parse(text.substr(start, end - start)));
    start = end + 1;
  }
  return out;
}

// A file system whose appends fail after `ok_appends` of them.
class FailingFileSystem final : public hefesto::platform::FileSystem {
 public:
  explicit FailingFileSystem(int ok_appends) : left_(ok_appends) {}
  hefesto::diag::Outcome<std::string> read(const hefesto::platform::Path& p) override { return mem_.read(p); }
  hefesto::diag::Status write_atomic(const hefesto::platform::Path& p, std::string_view d) override {
    return mem_.write_atomic(p, d);
  }
  hefesto::diag::Status append(const hefesto::platform::Path& p, std::string_view d) override {
    if (left_-- <= 0) {
      return hefesto::diag::make("PLATFORM-IO-001", "disk full");
    }
    return mem_.append(p, d);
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
  int left_;
};

}  // namespace

TEST_CASE("Record of a paint", "[cap:agent-mcp-server][req:Audit log and provenance]") {
  hefesto::mcp::test::TestDir dir;
  hefesto::platform::LocalFileSystem fs;
  auto log = safety::AuditLog::open(fs, options_for(dir.path()));
  REQUIRE(log.ok());
  Json record = Json::object();
  record["connection"] = 1;
  record["client"] = {{"name", "c"}, {"version", "1.0"}};
  record["method"] = "tools/call";
  record["tool"] = "paint";
  record["arguments"] = {{"cell", "inv"}, {"layer", "metal1"}};
  record["class"] = "edit";
  record["outcome"] = "ok";
  record["cells_changed"] = Json::array({"inv"});
  REQUIRE(log.value()->append_json(record));
  const auto file = dir.path() / ".hefesto" / "mcp" / "audit" / "2026-12-04.jsonl";
  const auto records = lines(file);
  REQUIRE(records.size() == 2);
  CHECK(records[0]["event"] == "session-start");
  const Json& paint = records[1];
  CHECK(paint["time"] == "2026-12-04T10:15:30.250Z");
  CHECK(paint["session"] == "s1");
  CHECK(paint["method"] == "tools/call");
  CHECK(paint["tool"] == "paint");
  CHECK(paint["outcome"] == "ok");
  CHECK(paint["cells_changed"] == Json::array({"inv"}));
  CHECK(paint["client"]["name"] == "c");
  CHECK(paint["client"]["version"] == "1.0");
  CHECK_FALSE(paint.contains("truncated"));
}

TEST_CASE("audit records are cut to their limits", "[cap:agent-mcp-server][req:Audit log and provenance]") {
  const safety::AuditLimits limits;
  Json record = Json::object();
  record["tool"] = "label";
  record["arguments"] = {{"text", std::string(10'000, 'x')}};
  Json cut = Json::parse(safety::AuditLog::render(record, limits));
  CHECK(cut["arguments"]["text"].get<std::string>().size() == 4096);
  CHECK(cut["truncated"] == true);
  // Multi-byte characters are never split.
  record["arguments"] = {{"text", std::string(4095, 'a') + "\xC3\xA9"}};
  cut = Json::parse(safety::AuditLog::render(record, limits));
  CHECK(cut["arguments"]["text"].get<std::string>().size() == 4095);
  // A record whose arguments alone exceed 64 KiB drops them.
  Json many = Json::array();
  for (int i = 0; i < 100; ++i) {
    many.push_back(std::string(4096, 'y'));
  }
  record["arguments"] = {{"labels", many}};
  const std::string line = safety::AuditLog::render(record, limits);
  CHECK(line.size() <= limits.max_record);
  cut = Json::parse(line);
  CHECK(cut["arguments"].is_null());
  CHECK(cut["truncated"] == true);
  CHECK(cut["tool"] == "label");
}

TEST_CASE("audit files rotate at 64 MiB", "[cap:agent-mcp-server][req:Audit log and provenance]") {
  hefesto::platform::MemoryFileSystem fs;
  auto options = options_for("/p");
  options.limits.max_file = 300;  // the rotation rule with a small limit
  auto log = safety::AuditLog::open(fs, options);
  REQUIRE(log.ok());
  for (int i = 0; i < 6; ++i) {
    REQUIRE(log.value()->append_json(Json{{"method", "ping"}, {"n", i}}));
  }
  const hefesto::platform::Path folder = "/p/.hefesto/mcp/audit";
  CHECK(fs.exists(folder / "2026-12-04.jsonl"));
  CHECK(fs.exists(folder / "2026-12-04.1.jsonl"));
  CHECK(fs.size(folder / "2026-12-04.jsonl").value() <= 300);
  CHECK(fs.size(folder / "2026-12-04.1.jsonl").value() <= 300);
  CHECK(safety::AuditLimits{}.max_file == 64ULL * 1024 * 1024);
}

TEST_CASE("audit files past the retention are deleted at start",
          "[cap:agent-mcp-server][req:Audit log and provenance]") {
  hefesto::platform::MemoryFileSystem fs;
  const hefesto::platform::Path folder = "/p/.hefesto/mcp/audit";
  REQUIRE(fs.write_atomic(folder / "2026-09-04.jsonl", "{}\n").ok());    // 91 days old
  REQUIRE(fs.write_atomic(folder / "2026-09-05.1.jsonl", "{}\n").ok());  // 90 days old: kept
  REQUIRE(fs.write_atomic(folder / "notes.txt", "keep\n").ok());
  auto log = safety::AuditLog::open(fs, options_for("/p"));
  REQUIRE(log.ok());
  CHECK_FALSE(fs.exists(folder / "2026-09-04.jsonl"));
  CHECK(fs.exists(folder / "2026-09-05.1.jsonl"));
  CHECK(fs.exists(folder / "notes.txt"));
  CHECK(safety::parse_retention_days("30") == 30);
  CHECK(safety::parse_retention_days("0") == 90);
  CHECK(safety::parse_retention_days("x") == 90);
}

TEST_CASE("audit log not writable", "[cap:agent-mcp-server][req:Audit log and provenance]") {
  FailingFileSystem refusing{0};
  const auto refused = safety::AuditLog::open(refusing, options_for("/p"));
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == codes::kAuditNotWritable);

  FailingFileSystem later{1};  // the start record succeeds, the next write fails
  auto log = safety::AuditLog::open(later, options_for("/p"));
  REQUIRE(log.ok());
  CHECK(log.value()->writable());
  CHECK_FALSE(log.value()->append_json(Json{{"method", "tools/call"}}));
  CHECK_FALSE(log.value()->writable());
}

TEST_CASE("provenance property on changed cells", "[cap:agent-mcp-server][req:Audit log and provenance]") {
  CHECK(safety::agent_property_value("claude code", "s1", fixed_time()) ==
        "v1:client=claude%20code;session=s1;time=2026-12-04T10:15:30.250Z;provider=;model=");
  hefesto::db::CellLibrary cells;
  REQUIRE(cells.create("inv", 1).ok());
  const auto marked = safety::mark_agent_cells(cells, {"inv", "gone"}, "c", "s1", fixed_time());
  CHECK(marked == std::vector<std::string>{"inv"});
  const auto* value = cells.find("inv")->properties().find(safety::kAgentProperty);
  REQUIRE(value != nullptr);
  CHECK(std::get<std::string>(*value) == safety::agent_property_value("c", "s1", fixed_time()));
}
