// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A server on an in-memory transport with a stub registry, for the protocol
// tests (m11-agent-mcp-server tasks.md 3.4, 3.5).

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/rpc/transport.hpp"
#include "hefesto/mcp/server/audit_sink.hpp"
#include "hefesto/mcp/server/call_queue.hpp"
#include "hefesto/mcp/server/resource_provider.hpp"
#include "hefesto/mcp/server/server.hpp"
#include "hefesto/mcp/tools/registry.hpp"

namespace hefesto::mcp::test {

/// {"type":"object","properties":{...},"additionalProperties":false}.
inline Json object_schema(Json properties = Json::object(), Json required = Json::array()) {
  Json s = Json::object();
  s["type"] = "object";
  s["properties"] = std::move(properties);
  if (!required.empty()) {
    s["required"] = std::move(required);
  }
  s["additionalProperties"] = false;
  return s;
}

inline tools::ToolDescriptor descriptor(std::string name, tools::ToolClass cls, Json input = object_schema()) {
  tools::ToolDescriptor d;
  d.name = std::move(name);
  d.title = d.name;
  d.description = "test tool";
  d.cls = cls;
  d.input_schema = std::move(input);
  d.output_schema = object_schema();
  return d;
}

inline Json parse(std::string_view text) {
  auto parsed = parse_json(text);
  REQUIRE(parsed.ok());
  return parsed.value();
}

/// A server whose run() loop is on its own thread; send() pushes lines and
/// finish() closes the input and joins.
struct ServerHarness {
  CallQueue::Mode mode;
  ServerConfig config;
  tools::Registry registry;
  EmptyResourceProvider empty_resources;
  ResourceProvider* resources = &empty_resources;
  MemoryAuditSink audit;
  rpc::MemoryTransport transport;
  std::unique_ptr<CallQueue> queue;
  std::unique_ptr<Server> server;
  SessionHost host;
  std::thread reader;

  explicit ServerHarness(CallQueue::Mode queue_mode = CallQueue::Mode::immediate, Clock* clock = nullptr)
      : mode(queue_mode) {
    config.grant = tools::Grant::all();
    config.session_id = "s1";
    host.clock = clock;
  }
  ~ServerHarness() { finish(); }
  ServerHarness(const ServerHarness&) = delete;
  ServerHarness& operator=(const ServerHarness&) = delete;

  void start() {
    queue = std::make_unique<CallQueue>(mode, host.clock != nullptr ? *host.clock : steady_clock(),
                                        config.limits);
    server = std::make_unique<Server>(config, registry, *resources, *queue, audit);
    server->set_host(host);
    reader = std::thread([this] { server->run(transport); });
  }

  void send(std::string_view line) { transport.push_input(std::string{line} + "\n"); }
  void send_raw(std::string bytes) { transport.push_input(std::move(bytes)); }

  void initialize() {
    send(R"({"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"claude-code","version":"1"}}})");
    send(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
    REQUIRE(transport.wait_for_lines(1, std::chrono::seconds(5)));
  }

  void finish() {
    if (reader.joinable()) {
      transport.close_input();
      reader.join();
    }
  }

  /// Waits until `count` lines were written and returns them parsed.
  std::vector<Json> lines(std::size_t count) {
    REQUIRE(transport.wait_for_lines(count, std::chrono::seconds(10)));
    std::vector<Json> out;
    for (const std::string& line : transport.written()) {
      REQUIRE(line.ends_with('\n'));
      // nlohmann's own parser: numbers the server wrote compare as numbers.
      out.push_back(Json::parse(line));
    }
    return out;
  }

  /// Every line written so far, parsed.
  std::vector<Json> all() { return lines(transport.written().size()); }
};

/// The response with id `id` among `lines` (null when absent).
inline Json response(const std::vector<Json>& lines, const Json& id) {
  for (const Json& line : lines) {
    if (line.contains("id") && line["id"] == id && (line.contains("result") || line.contains("error"))) {
      return line;
    }
  }
  return nullptr;
}

}  // namespace hefesto::mcp::test
