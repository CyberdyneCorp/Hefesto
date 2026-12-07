// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Resource subscriptions (capability agent-mcp-server "Resources",
// scenarios "Subscribed cell changes" and "Cell list changes"; design D11;
// Q-AGENT-25, Q-AGENT-59; task 8.4): a server over a real session and the
// hefesto:// catalogue, with a fake clock and no ticker, so the test
// decides when the coalescing window is checked (poll_notifications).
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "../parity/mcp_fixture.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/resources/catalogue.hpp"
#include "hefesto/mcp/resources/results.hpp"
#include "hefesto/mcp/server/subscriptions.hpp"
#include "hefesto/mcp/tools/builtin.hpp"
#include "server_fixture.hpp"

namespace {

using hefesto::mcp::Json;
using namespace std::chrono_literals;
namespace mcp = hefesto::mcp;
namespace codes = hefesto::mcp::codes;

/// A server on a fake clock over `session` and its catalogue, with every
/// built-in tool and no notification ticker.
struct SubscribedServer {
  mcp::FakeClock clock;
  mcp::test::McpSession session;
  mcp::resources::Catalogue catalogue{session.editor(), {"/work", mcp::tools::Grant::all()}};
  mcp::test::ServerHarness h{mcp::CallQueue::Mode::immediate, &clock};
  int next_id = 10;

  explicit SubscribedServer(bool magic_compat = true) : session(magic_compat) {
    mcp::tools::register_builtin_tools(h.registry);
    h.resources = &catalogue;
    h.config.notify_poll = 0ms;
    h.host.dispatcher = &session.dispatcher();
    h.host.editor = &session.editor();
    h.host.files = &session.files();
    h.start();
    h.initialize();
    // `notifications/initialized` has no reply: a request answered after it
    // means the server is operating, so the first tick cannot be dropped.
    REQUIRE(request("ping", Json::object()).contains("result"));
  }

  /// Sends a request and returns its response.
  Json request(const std::string& method, const Json& params) {
    const int id = next_id++;
    Json message{{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}};
    const std::size_t before = h.transport.written().size();
    h.send(message.dump());
    REQUIRE(h.transport.wait_for_lines(before + 1, 10s));
    for (int tries = 0; tries < 1000; ++tries) {
      const Json r = mcp::test::response(h.all(), id);
      if (!r.is_null()) {
        return r;
      }
      REQUIRE(h.transport.wait_for_lines(h.transport.written().size() + 1, 10s));
    }
    FAIL("no response");
    return nullptr;
  }

  Json call(const std::string& tool, const Json& arguments) {
    Json r = request("tools/call", Json{{"name", tool}, {"arguments", arguments}});
    REQUIRE(r.contains("result"));
    INFO(r.dump());
    REQUIRE_FALSE(r["result"].value("isError", false));
    return r;
  }

  /// The resource notifications written since `from` (line index).
  std::vector<Json> notifications(std::size_t from) {
    std::vector<Json> out;
    const std::vector<Json> lines = h.all();
    for (std::size_t i = from; i < lines.size(); ++i) {
      const std::string method = lines[i].value("method", "");
      if (method.starts_with("notifications/resources/")) {
        out.push_back(lines[i]);
      }
    }
    return out;
  }

  std::size_t mark() { return h.transport.written().size(); }

  /// Advances the clock and checks the window.
  void tick(std::chrono::milliseconds by) {
    clock.advance(by);
    h.server->poll_notifications();
  }
};

std::size_t count_method(const std::vector<Json>& lines, std::string_view method) {
  std::size_t n = 0;
  for (const Json& l : lines) {
    n += l.value("method", "") == method ? 1U : 0U;
  }
  return n;
}

std::size_t count_updated(const std::vector<Json>& lines, std::string_view uri) {
  std::size_t n = 0;
  for (const Json& l : lines) {
    n += l.value("method", "") == "notifications/resources/updated" && l["params"]["uri"] == uri ? 1U : 0U;
  }
  return n;
}

Json paint(std::string_view cell, double x) {
  return Json{{"cell", cell}, {"layer", "metal1"}, {"rects", Json::array({Json::array({x, 0, x + 1, 1})})}};
}

}  // namespace

TEST_CASE("Subscribed cell changes", "[cap:agent-mcp-server][req:Resources]") {
  for (const bool compat : {true, false}) {
    SubscribedServer s{compat};
    s.session.edit_new("inv");
    REQUIRE(s.request("resources/subscribe", Json{{"uri", "hefesto://cell/inv"}}).contains("result"));
    const std::size_t from = s.mark();
    s.call("paint", paint("inv", 0));
    s.tick(50ms);
    s.call("paint", paint("inv", 2));  // the second edit 50 ms after the first
    s.tick(400ms);                     // 450 ms: the window is still open
    CHECK(s.notifications(from).empty());
    s.tick(100ms);  // 550 ms
    const std::vector<Json> sent = s.notifications(from);
    CHECK(count_updated(sent, "hefesto://cell/inv") == 1);
    s.tick(1000ms);  // nothing changed since: nothing more
    CHECK(s.notifications(from).size() == sent.size());
  }
}

TEST_CASE("Cell list changes", "[cap:agent-mcp-server][req:Resources]") {
  SubscribedServer s;
  const std::size_t from = s.mark();
  s.call("new_cell", Json{{"cell", "n1"}});
  s.tick(600ms);
  CHECK(count_method(s.notifications(from), "notifications/resources/list_changed") == 1);
  const Json read = s.request("resources/read", Json{{"uri", "hefesto://cells"}});
  CHECK(read["result"]["contents"][0]["text"].get<std::string>().find("\"n1\"") != std::string::npos);
}

TEST_CASE("A cell deleted by a user command changes the list", "[cap:agent-mcp-server][req:Resources]") {
  SubscribedServer s;
  s.session.ok("cellname create gone");
  s.tick(600ms);  // the creation's window
  const std::size_t from = s.mark();
  s.session.ok("cellname delete gone");  // a command of the user, not of the client
  s.tick(600ms);
  CHECK(count_method(s.notifications(from), "notifications/resources/list_changed") == 1);
}

TEST_CASE("save_cell to another name sends list_changed (Q-AGENT-59)", "[cap:agent-mcp-server][req:Resources]") {
  SubscribedServer s;
  s.session.edit_new("t");
  s.call("paint", paint("t", 0));
  s.tick(600ms);
  const std::size_t from = s.mark();
  s.call("save_cell", Json{{"cell", "t"}, {"path", "renamed.mag"}, {"overwrite", true}});
  s.tick(600ms);
  CHECK(s.session.editor().cells.find("renamed") != nullptr);
  CHECK(count_method(s.notifications(from), "notifications/resources/list_changed") == 1);
}

TEST_CASE("Resources that cannot be subscribed", "[cap:agent-mcp-server][req:Resources]") {
  SubscribedServer s;
  s.session.edit_new("inv");
  for (const char* uri : {"hefesto://diagnostics/MCP-RES-001", "hefesto://cells?limit=5"}) {
    const Json r = s.request("resources/subscribe", Json{{"uri", uri}});
    INFO(uri << " " << r.dump());
    REQUIRE(r.contains("error"));
    CHECK(r["error"]["code"] == -32602);
    CHECK(r["error"]["data"]["code"] == codes::kNotSubscribable);
    CHECK(r["error"]["data"]["uri"] == uri);
  }
  const Json unknown = s.request("resources/subscribe", Json{{"uri", "hefesto://cell/nosuchcell"}});
  REQUIRE(unknown.contains("error"));
  CHECK(unknown["error"]["code"] == -32002);
  CHECK(unknown["error"]["data"]["code"] == codes::kUnknownResource);
  const Json missing = s.request("resources/subscribe", Json::object());
  CHECK(missing["error"]["code"] == -32602);
}

TEST_CASE("Unsubscribe ends the notifications of a URI", "[cap:agent-mcp-server][req:Resources]") {
  SubscribedServer s;
  s.session.edit_new("inv");
  REQUIRE(s.request("resources/subscribe", Json{{"uri", "hefesto://cell/inv"}}).contains("result"));
  REQUIRE(s.request("resources/unsubscribe", Json{{"uri", "hefesto://cell/inv"}}).contains("result"));
  // An unknown URI is no error.
  REQUIRE(s.request("resources/unsubscribe", Json{{"uri", "hefesto://cell/other"}}).contains("result"));
  const std::size_t from = s.mark();
  s.call("paint", paint("inv", 0));
  s.tick(600ms);
  CHECK(count_updated(s.notifications(from), "hefesto://cell/inv") == 0);
}

TEST_CASE("Subscriptions keep the URI as the client wrote it", "[cap:agent-mcp-server][req:Resources]") {
  SubscribedServer s;
  s.session.edit_new("inv");
  REQUIRE(s.request("resources/subscribe", Json{{"uri", "hefesto://cell/%69nv"}}).contains("result"));
  const std::size_t from = s.mark();
  s.call("paint", paint("inv", 0));
  s.tick(600ms);
  CHECK(count_updated(s.notifications(from), "hefesto://cell/%69nv") == 1);
}

TEST_CASE("Session and LVS resources notify on a content change", "[cap:agent-mcp-server][req:Resources]") {
  SubscribedServer s;
  s.session.edit_new("a");
  s.session.ok("cellname create b");
  REQUIRE(s.request("resources/subscribe", Json{{"uri", "hefesto://session"}}).contains("result"));
  REQUIRE(s.request("resources/subscribe", Json{{"uri", "hefesto://lvs/a"}}).contains("result"));
  s.tick(600ms);
  const std::size_t from = s.mark();
  s.call("open_cell", Json{{"cell", "b"}});  // the edit cell changes
  auto* store = mcp::resources::ResultStore::of(s.session.editor());
  REQUIRE(store == &s.catalogue.results());
  store->record_lvs("a", Json{{"match", true}});
  s.tick(600ms);
  const std::vector<Json> sent = s.notifications(from);
  CHECK(count_updated(sent, "hefesto://session") == 1);
  CHECK(count_updated(sent, "hefesto://lvs/a") == 1);
}

TEST_CASE("The coalescing window and the subscription limit", "[cap:agent-mcp-server][req:Resources]") {
  mcp::FakeClock clock;
  mcp::Subscriptions subs{clock, 500ms, 2};
  REQUIRE(subs.add("hefesto://cell/a", "hefesto://cell/a").ok());
  REQUIRE(subs.add("hefesto://cell/b", "hefesto://cell/b").ok());
  REQUIRE(subs.add("hefesto://cell/a", "hefesto://cell/a").ok());  // again: no change
  const auto full = subs.add("hefesto://cell/c", "hefesto://cell/c");
  REQUIRE_FALSE(full.ok());
  CHECK(full.error().code == codes::kNotSubscribable);
  CHECK_FALSE(subs.due());
  subs.resources_changed({"hefesto://cell/a", "hefesto://cell/zz"}, false);
  clock.advance(499ms);
  subs.resources_changed({"hefesto://cell/a"}, true);
  CHECK_FALSE(subs.due());
  clock.advance(1ms);
  REQUIRE(subs.due());
  const mcp::Subscriptions::Batch batch = subs.take({"hefesto://cell/b"});
  CHECK(batch.updated == std::vector<std::string>{"hefesto://cell/a", "hefesto://cell/b"});
  CHECK(batch.list_changed);
  CHECK_FALSE(subs.due());
  CHECK(subs.take().updated.empty());
}
