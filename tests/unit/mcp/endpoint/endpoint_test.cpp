// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// McpEndpoint with the headless desktop test host: a fake UI loop, a fake
// approver and a fake clock (agent-mcp-server "Desktop endpoint", "Desktop
// approval and activity", "Scratch-session isolation", "Confidential
// projects"; Q-AGENT-9, -10, -19, -20; m11-agent-mcp-server task 11.2,
// MCP-DESK-02..04).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <memory>
#include <thread>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "endpoint/desk_host.hpp"
#include "hefesto/mcp/server/approver.hpp"
#include "hefesto/pdk/manager.hpp"

namespace mcp = hefesto::mcp;
namespace shell = hefesto::shell;
namespace posix = hefesto::platform_posix;
using hefesto::mcp::test::DeskHost;
using hefesto::mcp::test::JsonValue;
using hefesto::mcp::test::SocketClient;
using hefesto::mcp::tools::ToolClass;

#define ENDPOINT_TAGS "[cap:agent-mcp-server][req:Desktop endpoint]"
#define APPROVAL_TAGS "[cap:agent-mcp-server][req:Desktop approval and activity]"

namespace {

int mode_of(const std::filesystem::path& path) {
  struct stat info {};
  REQUIRE(::lstat(path.c_str(), &info) == 0);
  return static_cast<int>(info.st_mode & 0777);
}

const JsonValue kPaint = {{"layer", "metal1"}, {"rects", {{0, 0, 1, 1}}}};

// The user's session with an empty edit cell `top`.
void edit_top(DeskHost& host) {
  host.session().ok("cellname create top");
  host.session().ok("load top");
}

}  // namespace

TEST_CASE("enable writes the descriptor and the socket; disable removes both", ENDPOINT_TAGS) {
  DeskHost host;
  host.enable();
  const auto state = host.endpoint().state();
  REQUIRE(state.enabled);
  CHECK(std::filesystem::exists(state.socket));
  CHECK(mode_of(state.socket) == 0600);
  CHECK(mode_of(state.socket.parent_path()) == 0700);
  CHECK(mode_of(state.descriptor) == 0600);
  CHECK(state.descriptor.filename() == std::to_string(::getpid()) + ".json");
  const auto descriptors = posix::list_descriptors(host.options().socket_dir);
  REQUIRE(descriptors.size() == 1);
  CHECK(descriptors[0].pid == ::getpid());
  CHECK(descriptors[0].socket == state.socket.string());
  CHECK(descriptors[0].project == "/work");
  CHECK(descriptors[0].token.size() == 64);  // 32 bytes from the secure random source, hex
  CHECK(descriptors[0].token.find_first_not_of("0123456789abcdef") == std::string::npos);
  CHECK_FALSE(descriptors[0].started.empty());
  host.endpoint().disable();
  CHECK_FALSE(host.endpoint().state().enabled);
  CHECK_FALSE(std::filesystem::exists(state.socket));
  CHECK_FALSE(std::filesystem::exists(state.descriptor));
}

TEST_CASE("each enable has a new token", ENDPOINT_TAGS) {
  DeskHost host;
  host.enable();
  const std::string first = host.token();
  host.stop_loop();
  host.endpoint().disable();
  host.enable();
  CHECK(host.token() != first);
}

TEST_CASE("stale descriptors are removed at the next start", ENDPOINT_TAGS) {
  DeskHost host;
  const pid_t child = ::fork();
  if (child == 0) {
    ::_exit(0);
  }
  int status = 0;
  REQUIRE(::waitpid(child, &status, 0) == child);  // a pid whose process is gone
  REQUIRE(posix::prepare_private_dir(host.options().socket_dir).ok());
  posix::SocketDescriptor stale;
  stale.pid = child;
  stale.socket = (host.options().socket_dir / (std::to_string(child) + ".sock")).string();
  stale.project = "/elsewhere";
  stale.token = "00";
  REQUIRE(posix::write_descriptor(host.options().socket_dir, stale).ok());
  host.enable();
  const auto descriptors = posix::list_descriptors(host.options().socket_dir);
  REQUIRE(descriptors.size() == 1);
  CHECK(descriptors[0].pid == ::getpid());
}

TEST_CASE("the endpoint does not start without the user's opt-in", ENDPOINT_TAGS
          "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]") {
  DeskHost host;
  auto refused = host.endpoint().enable(host.options());
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "MCP-SAFETY-001");
  CHECK_FALSE(host.endpoint().enabled());
  CHECK(posix::list_descriptors(host.options().socket_dir).empty());
}

TEST_CASE("a confidential project needs the acknowledgment on the desktop too",
          "[cap:agent-mcp-server][req:Confidential projects]") {
  DeskHost host;
  host.options().pdk_names = {"sky130A", "sky130"};
  host.options().settings.set(hefesto::app::SettingLayer::user, hefesto::pdk::kConfidentialMarks, R"({"sky130A":true})");
  mcp::test::opt_in(host.options().settings, "/work", {ToolClass::read});
  auto refused = host.endpoint().enable(host.options());
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "MCP-SAFETY-002");
  mcp::safety::OptIn acknowledged;
  acknowledged.enabled = true;
  acknowledged.confidential_ack = true;
  host.options().settings.set(hefesto::app::SettingLayer::user, hefesto::app::kMcpOptins,
                              mcp::safety::with_optin("", "/work", acknowledged));
  CHECK(shell::McpEndpoint::check_start(host.options()).ok());
}

TEST_CASE("MCP-DESK-02: a connection with the right token is served on the command thread", ENDPOINT_TAGS) {
  DeskHost host;
  host.enable();
  auto client = host.client("claude-code");
  REQUIRE(host.wait_clients(1));
  REQUIRE(host.wait_event(shell::McpEndpointEvent::Kind::client_named));
  CHECK(host.endpoint().state().clients[0].client == "claude-code");
  // A read call waits while a user command runs, then runs between commands.
  host.pause(true);
  client->send({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"},
                {"params", {{"name", "session_info"}, {"arguments", JsonValue::object()}}}});
  CHECK_FALSE(client->response(1, std::chrono::milliseconds{200}));
  CHECK(host.endpoint().pending() == 1);
  host.pause(false);
  const auto r = client->response(1);
  REQUIRE(r);
  CHECK_FALSE(r->at("result").value("isError", false));
  // The answer is written from inside the call, so it can arrive before the
  // queue counts the call as finished.
  for (int i = 0; i < 2000 && host.endpoint().pending() != 0; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds{1});
  }
  CHECK(host.endpoint().pending() == 0);
  CHECK(host.approver().asked().empty());  // read calls never show a card
}

TEST_CASE("Wrong token", ENDPOINT_TAGS) {
  DeskHost host;
  host.enable();
  SocketClient bad{host.socket(), std::string{"0000"}};
  bad.send({{"jsonrpc", "2.0"}, {"id", 0}, {"method", "ping"}});
  CHECK(bad.closed_by_peer());
  CHECK(bad.pending_bytes().empty());  // closed without any MCP message
  REQUIRE(host.wait_event(shell::McpEndpointEvent::Kind::refused));
  bool refused = false;
  for (const auto& e : host.events()) {
    refused = refused || (e.kind == shell::McpEndpointEvent::Kind::refused && e.diagnostic &&
                          e.diagnostic->code == "MCP-ENDPOINT-002");
  }
  CHECK(refused);
  CHECK(host.endpoint().state().clients.empty());
}

TEST_CASE("Fifth connection refused", ENDPOINT_TAGS) {
  DeskHost host;
  host.enable();
  std::vector<std::unique_ptr<SocketClient>> four;
  for (int i = 0; i < 4; ++i) {
    four.push_back(host.client("c" + std::to_string(i)));
  }
  REQUIRE(host.wait_clients(4));
  SocketClient fifth{host.socket(), host.token()};
  CHECK(fifth.closed_by_peer());
  bool refused = false;
  for (int i = 0; i < 2000 && !refused; ++i) {  // the event follows the close
    for (const auto& e : host.events()) {
      refused = refused || (e.diagnostic && e.diagnostic->code == "MCP-ENDPOINT-004");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds{5});
  }
  CHECK(refused);
  int id = 10;
  for (auto& c : four) {
    c->send({{"jsonrpc", "2.0"}, {"id", id}, {"method", "ping"}});
    CHECK(c->response(id));
    ++id;
  }
  // A closed client frees its place.
  four.pop_back();
  REQUIRE(host.wait_clients(3));
  auto again = host.client("again");
  CHECK(host.wait_clients(4));
}

namespace {

// Sends `count` session_info calls one after another on a fresh connection
// (the fake clock stands still: one rate window) and returns how many were
// refused with MCP-LIMIT-006.
int refused_calls(DeskHost& host, int count) {
  host.enable();
  auto client = host.client("rate");
  REQUIRE(host.wait_clients(1));
  int refused = 0;
  for (int id = 1; id <= count; ++id) {
    client->send({{"jsonrpc", "2.0"}, {"id", id}, {"method", "tools/call"},
                  {"params", {{"name", "session_info"}, {"arguments", JsonValue::object()}}}});
    const auto r = client->response(id);
    REQUIRE(r);
    if (r->at("result").value("isError", false)) {
      CHECK(r->at("result").dump().find("MCP-LIMIT-006") != std::string::npos);
      ++refused;
    }
  }
  return refused;
}

}  // namespace

TEST_CASE("The endpoint's call-rate limit: 100 by default, raised only by the option", ENDPOINT_TAGS) {
  SECTION("default: the 101st call in one window is refused") {
    DeskHost host;
    CHECK(host.options().max_calls_per_window == 0);
    CHECK(refused_calls(host, 101) == 1);
  }
  SECTION("max_calls_per_window = 120 (the desktop bench, Q-AGENT-78)") {
    DeskHost host;
    host.options().max_calls_per_window = 120;
    CHECK(refused_calls(host, 121) == 1);
  }
}

TEST_CASE("MCP-DESK-03: User denies a paint", APPROVAL_TAGS) {
  DeskHost host;
  edit_top(host);
  host.enable();
  const std::string before = host.session().layout();
  auto client = host.client();
  client->send({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", {{"name", "paint"}, {"arguments", kPaint}}}});
  REQUIRE(host.approver().wait_asked(1));
  const auto asked = host.approver().asked().front();
  CHECK(asked.tool == "paint");
  CHECK(asked.client == "claude-code");
  CHECK(host.endpoint().state().waiting_for_approval == 1);
  host.approver().answer(mcp::Decision::deny);
  const auto r = client->response(1);
  REQUIRE(r);
  CHECK(r->at("result").value("isError", false));
  CHECK(mcp::test::has_code(*r, "MCP-TOOL-005"));
  CHECK(host.session().layout() == before);
}

TEST_CASE("MCP-DESK-04: Unattended card", APPROVAL_TAGS) {
  DeskHost host;
  edit_top(host);
  host.enable();
  auto client = host.client();
  client->send({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", {{"name", "paint"}, {"arguments", kPaint}}}});
  REQUIRE(host.approver().wait_asked(1));
  host.clock().advance(std::chrono::seconds{119});
  CHECK_FALSE(client->response(1, std::chrono::milliseconds{100}));
  host.clock().advance(std::chrono::seconds{2});
  const auto r = client->response(1);
  REQUIRE(r);
  CHECK(mcp::test::has_code(*r, "MCP-TOOL-006"));
  CHECK(host.endpoint().state().waiting_for_approval == 0);
}

TEST_CASE("an allowed paint is one named undo step in the user's session", APPROVAL_TAGS
          "[cap:agent-mcp-server][req:Edits are named undo steps]") {
  DeskHost host;
  edit_top(host);
  host.enable();
  auto client = host.client("claude-code");
  const std::size_t steps = host.session().editor().undo.step_count();
  client->send({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", {{"name", "paint"}, {"arguments", kPaint}}}});
  REQUIRE(host.approver().wait_asked(1));
  host.approver().answer(mcp::Decision::allow);
  const auto r = client->response(1);
  REQUIRE(r);
  CHECK_FALSE(r->at("result").value("isError", false));
  auto& undo = host.session().editor().undo;
  REQUIRE(undo.step_count() == steps + 1);
  CHECK(undo.step_label(undo.step_count() - 1) == "MCP paint (claude-code)");
  CHECK(host.session().layout().find("metal1") != std::string::npos);
}

TEST_CASE("Approve without asking", APPROVAL_TAGS) {
  DeskHost host;
  edit_top(host);
  host.enable({ToolClass::read, ToolClass::edit}, /*approve_without_asking=*/true);
  auto client = host.client();
  const auto r = client->call(1, "paint", kPaint);
  REQUIRE(r);
  CHECK_FALSE(r->at("result").value("isError", false));
  CHECK(host.approver().asked().empty());
}

TEST_CASE("Allow this tool for this connection", APPROVAL_TAGS) {
  DeskHost host;
  edit_top(host);
  host.enable();
  auto client = host.client();
  REQUIRE(host.wait_clients(1));
  host.endpoint().allow_tool(host.endpoint().state().clients[0].connection, "paint");
  const auto r = client->call(1, "paint", kPaint);
  REQUIRE(r);
  CHECK_FALSE(r->at("result").value("isError", false));
  CHECK(host.approver().asked().empty());
  // Another connection still gets the card.
  auto other = host.client("other");
  other->send({{"jsonrpc", "2.0"}, {"id", 2}, {"method", "tools/call"}, {"params", {{"name", "paint"}, {"arguments", kPaint}}}});
  REQUIRE(host.approver().wait_asked(1));
  host.approver().answer(mcp::Decision::deny);
  CHECK(other->response(2));
}

TEST_CASE("Disconnect and disable close connections; a waiting card is withdrawn", ENDPOINT_TAGS) {
  DeskHost host;
  edit_top(host);
  host.enable();
  auto a = host.client("a");
  auto b = host.client("b");
  REQUIRE(host.wait_clients(2));
  host.endpoint().disconnect(host.endpoint().state().clients[0].connection);
  CHECK(a->closed_by_peer());
  REQUIRE(host.wait_clients(1));
  b->send({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", {{"name", "paint"}, {"arguments", kPaint}}}});
  REQUIRE(host.approver().wait_asked(1));
  host.endpoint().disable();  // the card is withdrawn, the call stopped
  CHECK(b->closed_by_peer());
  CHECK_FALSE(host.endpoint().enabled());
  CHECK(host.session().layout().find("metal1") == std::string::npos);
}

TEST_CASE("Scratch mode: the user's cells change only when applied", "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  DeskHost host;
  edit_top(host);
  host.enable({ToolClass::read, ToolClass::edit}, /*approve_without_asking=*/true, /*scratch=*/true);
  const std::string before = host.session().layout();
  const std::size_t steps = host.session().editor().undo.step_count();
  auto client = host.client();
  REQUIRE(client->call(1, "open_cell", {{"cell", "top"}}));
  const auto r = client->call(2, "paint", kPaint);
  REQUIRE(r);
  CHECK_FALSE(r->at("result").value("isError", false));
  CHECK(host.session().layout() == before);
  CHECK(host.session().editor().undo.step_count() == steps);
  host.stop_loop();  // the test is the command thread now
  const auto id = host.endpoint().state().clients.at(0).connection;
  CHECK(host.endpoint().scratch_changed(id) == std::vector<std::string>{"top"});
  auto applied = host.endpoint().apply_scratch(id);
  REQUIRE(applied.ok());
  CHECK(applied.value() == std::vector<std::string>{"top"});
  CHECK(host.session().layout().find("metal1") != std::string::npos);
  auto& undo = host.session().editor().undo;
  CHECK(undo.step_label(undo.step_count() - 1) == "Apply agent changes (claude-code)");
  host.session().ok("undo");
  CHECK(host.session().layout() == before);
}
