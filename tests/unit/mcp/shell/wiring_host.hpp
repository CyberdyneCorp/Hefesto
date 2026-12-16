// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The main window's MCP wiring (McpWindowWiring) over the headless desktop
// test session (../endpoint/desk_host.hpp): the user's session in a memory
// file system (project /work, preferences /prefs/preferences.json), the
// real endpoint on a temporary socket, a fake clock, and this thread as the
// UI thread: calls run only when the test drains them, and the approval
// card is answered inside the pumped frames. Owner: SHELL (round 3).

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "endpoint/desk_host.hpp"
#include "hefesto/mcp/safety/optin.hpp"
#include "hefesto/shell/mcp_sheet_model.hpp"
#include "hefesto/shell/mcp_window_wiring.hpp"

namespace hefesto::shell::mcp::test {

using hefesto::mcp::test::DeskSession;
using hefesto::mcp::test::JsonValue;
using hefesto::mcp::test::SocketClient;
using hefesto::mcp::test::TempDir;

inline constexpr std::string_view kPreferences = "/prefs/preferences.json";

class WiringHost {
 public:
  explicit WiringHost(std::chrono::milliseconds drain_slice = kDrainSlice) {
    hefesto::mcp::test::initialize_tcl_process(session_.editor());
    REQUIRE(session_.files().create_directories("/prefs").ok());
    McpWiringHost host;
    fill_ports(host.session);
    host.project = "/work";
    host.preferences = std::string{kPreferences};
    host.files = &session_.files();
    host.base_options = [this] {
      McpEndpointOptions o = desktop_endpoint_options(session_.files(), "/work", std::string{kPreferences});
      o.socket_dir = dir_.path() / "sock";
      o.audit_files = &session_.files();
      return o;
    };
    host.pump = [this] {
      ++frames_;
      if (on_pump_) on_pump_();
    };
    host.wake = [this] { ++wakes_; };
    host.units_per_micron = [] { return 100.0; };
    host.open_sheet = [this] { ++sheets_; };
    host.toggle_activity = [this] { ++panels_; };
    host.clock = &clock_;
    host.drain_slice = drain_slice;
    wiring_ = std::make_unique<McpWindowWiring>(std::move(host));
    session_.ok("cellname create top");
    session_.ok("load top");
  }
  ~WiringHost() {
    sheet_.reset();
    wiring_.reset();
  }
  WiringHost(const WiringHost&) = delete;
  WiringHost& operator=(const WiringHost&) = delete;

  /// Enables the server through the MCP Server sheet (as the user does).
  void enable(std::set<hefesto::mcp::tools::ToolClass> classes = {hefesto::mcp::tools::ToolClass::edit},
              bool approve_without_asking = false, bool scratch = false) {
    sheet().open(wiring_->sheet_inputs());
    sheet().set(SheetToggle::enabled, true);
    for (const auto cls : classes) {
      if (cls == hefesto::mcp::tools::ToolClass::edit) sheet().set(SheetToggle::edit, true);
      if (cls == hefesto::mcp::tools::ToolClass::run) sheet().set(SheetToggle::run, true);
    }
    sheet().set(SheetToggle::approve_without_asking, approve_without_asking);
    sheet().set(SheetToggle::scratch, scratch);
    const auto applied = sheet().apply();
    if (!applied.ok()) UNSCOPED_INFO(applied.error().code << ": " << applied.error().text);
    REQUIRE(applied.ok());
    REQUIRE(wiring_->snapshot().enabled);
  }

  std::unique_ptr<SocketClient> client(std::string_view name = "claude-code") {
    const auto descriptors = platform_posix::list_descriptors(dir_.path() / "sock");
    REQUIRE(descriptors.size() == 1);
    auto c = std::make_unique<SocketClient>(wiring_->endpoint().state().socket, descriptors.front().token);
    c->send({{"jsonrpc", "2.0"},
             {"id", 0},
             {"method", "initialize"},
             {"params",
              {{"protocolVersion", "2025-06-18"},
               {"capabilities", JsonValue::object()},
               {"clientInfo", {{"name", name}, {"version", "1"}}}}}});
    REQUIRE(c->response(0));
    c->send({{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}});
    return c;
  }

  /// Sends tools/call and drains between frames until its response arrives.
  std::optional<JsonValue> call(SocketClient& c, int id, std::string_view tool, const JsonValue& arguments) {
    c.send({{"jsonrpc", "2.0"}, {"id", id}, {"method", "tools/call"}, {"params", {{"name", tool}, {"arguments", arguments}}}});
    return await(c, id);
  }
  std::optional<JsonValue> await(SocketClient& c, int id) {
    for (int frame = 0; frame < 2000; ++frame) {
      (void)wiring_->drain(false);
      if (auto r = c.response(id, std::chrono::milliseconds{5})) return r;
    }
    return std::nullopt;
  }
  /// Waits until the endpoint lists `count` clients.
  bool wait_clients(std::size_t count) {
    for (int i = 0; i < 2000; ++i) {
      if (wiring_->snapshot().clients.size() == count) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    return false;
  }

  McpSheetModel& sheet() {
    if (!sheet_) sheet_ = std::make_unique<McpSheetModel>(wiring_->port(), wiring_->store());
    return *sheet_;
  }
  McpWindowWiring& wiring() { return *wiring_; }
  DeskSession& session() { return session_; }
  hefesto::mcp::FakeClock& clock() { return clock_; }
  void on_pump(std::function<void()> f) { on_pump_ = std::move(f); }
  [[nodiscard]] int frames() const { return frames_; }
  [[nodiscard]] int wakes() const { return wakes_; }
  [[nodiscard]] int sheets() const { return sheets_; }
  [[nodiscard]] int panels() const { return panels_; }

 private:
  void fill_ports(McpSessionPorts& p) {
    p.dispatcher = &session_.dispatcher();
    p.editor = &session_.editor();
    p.commands = &session_.commands();
    p.services.emplace(session_.services());
    p.project = session_.project();
    p.tool_files = &session_.files();
    p.prepare_scratch = [this](editor::EditorState& e) { session_.prepare(e); };
  }

  TempDir dir_;
  DeskSession session_;
  hefesto::mcp::FakeClock clock_;
  std::function<void()> on_pump_;
  int frames_ = 0;
  std::atomic<int> wakes_{0};
  int sheets_ = 0;
  int panels_ = 0;
  std::unique_ptr<McpWindowWiring> wiring_;
  std::unique_ptr<McpSheetModel> sheet_;
};

}  // namespace hefesto::shell::mcp::test
