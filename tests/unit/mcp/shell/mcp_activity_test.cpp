// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP Activity panel's model over audit files (board AgentMCP.dc.html
// pins 7-9; capability agent-mcp-server "Desktop approval and activity",
// "Audit log and provenance", "MCP input limits"; Q-AGENT-27).
// Owner: SHELL (openspec/changes/m11-agent-mcp-server task 17.4).

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/platform/services.hpp"
#include "hefesto/shell/mcp_activity_model.hpp"

namespace {

using namespace hefesto::shell::mcp;

std::string record(std::string_view time, std::string_view tool, std::string_view cls, std::string_view outcome,
                   std::string_view codes = "", std::string_view extra = "") {
  return std::string{R"({"time":")"} + std::string{time} + R"(","session":"s1","kind":"tool","method":"tools/call",)" +
         R"("transport":"desktop","client":{"name":"claude-code","version":"1.0"},"id":"7","tool":")" +
         std::string{tool} + R"(","class":")" + std::string{cls} + R"(","arguments":{"cell":"inv","rects":[[0,0,0.1,0.46]]},)" +
         R"("outcome":")" + std::string{outcome} + R"(","codes":[)" + std::string{codes} +
         R"(],"cells_changed":["inv"],"duration_ms":12)" + std::string{extra} + "}";
}

struct Files {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::platform::FileSystem& fs = services.files();
  Files() { REQUIRE(fs.create_directories("/p/.hefesto/mcp/audit").ok()); }
  void write(std::string_view name, const std::string& text) {
    REQUIRE(fs.write_atomic(std::string{"/p/.hefesto/mcp/audit/"} + std::string{name}, text).ok());
  }
};

}  // namespace

TEST_CASE("activity rows come from the audit files, newest first, rotations in order",
          "[cap:agent-mcp-server][req:Audit log and provenance]") {
  Files f;
  f.write("2026-12-04.jsonl", record("2026-12-04T10:00:00.000Z", "paint", "edit", "ok") + "\n");
  f.write("2026-12-05.jsonl", record("2026-12-05T09:00:00.000Z", "erase", "edit", "ok") + "\n");
  f.write("2026-12-05.1.jsonl", record("2026-12-05T11:00:00.000Z", "drc_check", "run", "error", R"("MCP-TOOL-003")") + "\n" +
                                    R"({"time":"2026-12-05T11:00:01.000Z","kind":"exit"})" + "\n");
  f.write("notes.txt", "ignored");
  McpActivityModel m;
  m.set_records(load_activity(f.fs, "/p"));
  CHECK(m.records().size() == 4);
  const auto rows = m.rows();
  REQUIRE(rows.size() == 3);  // the exit record is not a call
  CHECK(rows[0].tool == "drc_check");
  CHECK(rows[0].time == "11:00:00");
  CHECK(rows[0].outcome == "■ error MCP-TOOL-003");
  CHECK(rows[0].kind == hefesto::shell::StatusKind::error);
  CHECK(rows[0].approval == "—");  // no approval recorded and nothing refused
  CHECK(rows[1].tool == "erase");
  CHECK(rows[2].tool == "paint");
  CHECK(rows[2].client == "claude-code 1.0");
  CHECK(rows[2].outcome == "● ok");
  CHECK(rows[2].duration == "12 ms");
  CHECK(m.footer() == "3 calls");
}

TEST_CASE("activity filter: text, class and problems only", "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  Files f;
  f.write("2026-12-05.jsonl", record("2026-12-05T09:00:00.000Z", "paint", "edit", "error", R"("MCP-TOOL-005")") + "\n" +
                                  record("2026-12-05T09:00:01.000Z", "list_cells", "read", "ok") + "\n" +
                                  record("2026-12-05T09:00:02.000Z", "drc_check", "run", "ok", "", R"(,"approval":"allowed once")") +
                                  "\n");
  McpActivityModel m;
  m.set_records(load_activity(f.fs, "/p"));
  REQUIRE(m.rows().size() == 3);
  CHECK(m.rows()[2].approval == "denied");      // derived from MCP-TOOL-005
  CHECK(m.rows()[1].approval == "not asked");   // read
  CHECK(m.rows()[0].approval == "allowed once");  // recorded by the desktop approver
  m.set_filter(ActivityFilter{"tool-005", std::nullopt, false});
  REQUIRE(m.rows().size() == 1);
  CHECK(m.rows()[0].tool == "paint");
  m.set_filter(ActivityFilter{"", std::string{"read"}, false});
  REQUIRE(m.rows().size() == 1);
  CHECK(m.rows()[0].tool == "list_cells");
  m.set_filter(ActivityFilter{"", std::nullopt, true});
  REQUIRE(m.rows().size() == 1);
  CHECK(m.rows()[0].approval == "denied");
  m.set_filter(ActivityFilter{"CLAUDE", std::nullopt, false});
  CHECK(m.rows().size() == 3);
}

TEST_CASE("one call's detail and the export of a range", "[cap:agent-mcp-server][req:Desktop approval and activity]") {
  Files f;
  const std::string a = record("2026-12-05T09:00:00.000Z", "paint", "edit", "ok");
  const std::string b = record("2026-12-05T10:00:00.000Z", "erase", "edit", "ok", "", R"(,"truncated":true)");
  const std::string c = record("2026-12-05T11:00:00.000Z", "label", "edit", "ok");
  f.write("2026-12-05.jsonl", a + "\n" + b + "\n" + c + "\n");
  McpActivityModel m;
  m.set_records(load_activity(f.fs, "/p"));
  const auto d = m.detail(0);
  REQUIRE(d);
  CHECK(d->title == "paint · claude-code 1.0 · 09:00:00");
  CHECK(d->arguments == "cell: \"inv\"\nrects: [[0,0,0.1,0.46]]");  // decimals kept as written
  CHECK(d->cells_changed == std::vector<std::string>{"inv"});
  bool undo = false;
  for (const auto& [label, value] : d->fields) undo = undo || (label == "Undo step" && value == "MCP paint (claude-code)");
  CHECK(undo);
  const auto cut = m.detail(1);
  REQUIRE(cut);
  CHECK(cut->fields.back() == std::pair<std::string, std::string>{"Record", "cut to the audit limits"});
  CHECK_FALSE(m.detail(9).has_value());

  CHECK(m.export_range("2026-12-05T09:30:00Z", "2026-12-05T10:30:00Z") == b + "\n");
  CHECK(m.export_range("", "2026-12-05T09:00:00.000Z") == a + "\n");
  CHECK(m.export_range("", "") == a + "\n" + b + "\n" + c + "\n");
}

TEST_CASE("crafted audit files: malformed, deep and over-long lines are skipped and counted",
          "[cap:agent-mcp-server][req:MCP input limits]") {
  Files f;
  const std::string deep = std::string(5000, '[') + std::string(5000, ']');
  const std::string huge = R"({"time":"x","kind":"tool","tool":")" + std::string(70 * 1024, 'a') + "\"}";
  f.write("2026-12-05.jsonl", "not json\n" + deep + "\n" + huge + "\n[1,2]\n" +
                                  record("2026-12-05T09:00:00.000Z", "paint", "edit", "ok") + "\n{\"kind\":");
  McpActivityModel m;
  m.set_records(load_activity(f.fs, "/p"));
  CHECK(m.rows().size() == 1);
  CHECK(m.footer() == "1 call · 5 lines skipped");
}

TEST_CASE("activity keeps the newest records within the limits", "[cap:agent-mcp-server][req:MCP input limits]") {
  Files f;
  std::string text;
  for (int i = 0; i < 30; ++i) {
    text += record("2026-12-05T09:00:" + std::string(i < 10 ? "0" : "") + std::to_string(i) + ".000Z", "paint", "edit", "ok") +
            "\n";
  }
  f.write("2026-12-05.jsonl", text);
  f.write("2026-12-01.jsonl", record("2026-12-01T09:00:00.000Z", "erase", "edit", "ok") + "\n");
  McpActivityLimits limits;
  limits.max_records = 10;
  limits.max_files = 1;
  McpActivityModel m;
  m.set_records(load_activity(f.fs, "/p", limits));
  REQUIRE(m.records().size() == 10);
  CHECK(m.records().front().time == "2026-12-05T09:00:20.000Z");
  CHECK(m.footer() == "10 calls · older records not shown");
  for (const auto& r : m.records()) CHECK(r.tool == "paint");  // the older file is past max_files
}

TEST_CASE("activity of a project without an audit folder is empty", "[cap:agent-mcp-server][req:Audit log and provenance]") {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  McpActivityModel m;
  m.set_records(load_activity(services.files(), "/none"));
  CHECK(m.rows().empty());
  CHECK(m.footer() == "0 calls");
  CHECK(duration_text(1400) == "1.4 s");
  CHECK(duration_text(123'000) == "2 min 3 s");
}
