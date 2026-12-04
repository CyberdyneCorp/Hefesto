// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the MCP server's dispatch (capability
// agent-mcp-server "Protocol version and capabilities", "Errors and
// diagnostic codes", "Cancellation, time limits and progress";
// m11-agent-mcp-server design D6, D7, D17): input lines run through a
// Server on a recording in-memory transport, with a stub registry (a read
// tool, an edit tool, a run tool that reports progress until it is stopped
// on a fake clock) and calls run in arrival order on the reading thread.
// Every output line is one JSON object ending in its only '\n'; the server
// sends no requests, and a response with a null id is an error.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/rpc/transport.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/mcp/server/call_queue.hpp"
#include "hefesto/mcp/server/resource_provider.hpp"
#include "hefesto/mcp/server/server.hpp"
#include "hefesto/mcp/tools/registry.hpp"

namespace {

using hefesto::mcp::Json;
namespace mcp = hefesto::mcp;
namespace tools = hefesto::mcp::tools;

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

Json object_schema(Json properties) {
  Json s = Json::object();
  s["type"] = "object";
  s["properties"] = std::move(properties);
  s["additionalProperties"] = false;
  return s;
}

tools::ToolDescriptor descriptor(std::string name, tools::ToolClass cls, Json properties) {
  tools::ToolDescriptor d;
  d.name = std::move(name);
  d.title = d.name;
  d.description = "fuzz";
  d.cls = cls;
  d.input_schema = object_schema(std::move(properties));
  d.output_schema = object_schema(Json::object());
  return d;
}

void add_tools(tools::Registry& registry, mcp::FakeClock& clock) {
  Json text = Json::object();
  text["text"] = Json{{"type", "string"}, {"maxLength", 64}};
  (void)registry.add(descriptor("echo", tools::ToolClass::read, text), [](tools::CallContext&, const Json& args) {
    return tools::ToolResult::ok(args.value("text", std::string{}));
  });
  Json steps = Json::object();
  steps["steps"] = Json{{"type", "integer"}, {"minimum", 0}, {"maximum", 50}};
  (void)registry.add(descriptor("edit", tools::ToolClass::edit, steps), [](tools::CallContext& c, const Json& args) {
    const int n = args.value("steps", 0);
    for (int i = 0; i < n && !c.stopped(); ++i) {
      (void)c.run("paint", {"metal1"});  // no session: fails without running anything
    }
    return tools::ToolResult::ok(std::to_string(n));
  });
  (void)registry.add(descriptor("work", tools::ToolClass::run, steps),
                     [&clock](tools::CallContext& c, const Json& args) {
                       const int n = args.value("steps", 0);
                       for (int i = 0; i < n && !c.stopped(); ++i) {
                         if (c.progress != nullptr) {
                           c.progress->report(i, n, "step");
                         }
                         clock.advance(std::chrono::milliseconds(100));
                       }
                       return tools::ToolResult::ok("done");
                     });
}

void check_output(const std::vector<std::string>& lines) {
  for (const std::string& line : lines) {
    require(!line.empty() && line.back() == '\n' && line.find('\n') == line.size() - 1);
    const auto parsed = mcp::parse_json(std::string_view{line}.substr(0, line.size() - 1));
    require(parsed.ok() && parsed.value().is_object());
    const Json& message = parsed.value();
    require(message.contains("jsonrpc"));
    if (message.contains("method")) {
      require(!message.contains("id"));  // the server sends no requests
      continue;
    }
    require(message.contains("result") != message.contains("error"));
    require(message.contains("id") && (!message["id"].is_null() || message.contains("error")));
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto [mode, text] = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  mcp::FakeClock clock;
  tools::Registry registry;
  add_tools(registry, clock);
  mcp::ServerConfig config;
  config.grant = (mode & 1U) != 0 ? tools::Grant::all() : tools::Grant::read_only();
  config.limits.json.max_message = 64 * 1024;
  config.limits.max_calls_per_window = 8;
  config.limits.default_page = 1 + mode % 3U;
  mcp::EmptyResourceProvider resources;
  mcp::MemoryAuditSink audit;
  mcp::CallQueue queue{mcp::CallQueue::Mode::immediate, clock, config.limits};
  mcp::Server server{config, registry, resources, queue, audit};
  mcp::SessionHost host;
  host.clock = &clock;
  server.set_host(host);
  mcp::rpc::MemoryTransport transport;
  const std::size_t chunk = 1 + (mode % 13U) * 17U;
  for (std::size_t at = 0; at < text.size(); at += chunk) {
    transport.push_input(std::string{text.substr(at, chunk)});
  }
  transport.close_input();
  server.run(transport);
  check_output(transport.written());
  return 0;
}
