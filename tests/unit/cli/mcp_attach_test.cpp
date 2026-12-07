// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli mcp --attach` end to end against the headless desktop test
// host (agent-mcp-server "Desktop endpoint"; Q-AGENT-9; m11-agent-mcp-server
// task 11.3).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include "endpoint/desk_host.hpp"
#include "mcp_attach.hpp"
#include "mcp_command.hpp"

namespace cli = hefesto::cli;
namespace posix = hefesto::platform_posix;
using hefesto::mcp::test::DeskHost;
using hefesto::mcp::test::TempDir;

#define ATTACH_TAGS "[cap:agent-mcp-server][req:Desktop endpoint]"

namespace {

std::string read_all(std::FILE* f) {
  std::fflush(f);
  std::rewind(f);
  std::string out;
  char buffer[4096];
  std::size_t n = 0;
  while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) {
    out.append(buffer, n);
  }
  return out;
}

// The bridge on two pipes, run on its own thread.
class Bridge {
 public:
  Bridge(const std::filesystem::path& socket_dir, std::optional<std::filesystem::path> project) {
    REQUIRE(::pipe(in_) == 0);
    REQUIRE(::pipe(out_) == 0);
    err_ = std::tmpfile();
    REQUIRE(err_ != nullptr);
    cli::AttachIo io;
    io.in_fd = in_[0];
    io.out_fd = out_[1];
    io.err = err_;
    io.socket_dir = socket_dir;
    io.handle_signals = false;
    thread_ = std::thread([this, io, project] {
      status_ = cli::run_attach(project, io);
      ::close(out_[1]);
    });
  }
  ~Bridge() {
    close_input();
    if (thread_.joinable()) {
      thread_.join();
    }
    ::close(in_[0]);
    ::close(out_[0]);
    std::fclose(err_);
  }
  Bridge(const Bridge&) = delete;
  Bridge& operator=(const Bridge&) = delete;

  void send(const nlohmann::json& message) const {
    const std::string line = message.dump() + "\n";
    REQUIRE(::write(in_[1], line.data(), line.size()) == static_cast<ssize_t>(line.size()));
  }
  void close_input() {
    if (in_[1] >= 0) {
      ::close(in_[1]);
      in_[1] = -1;
    }
  }
  // The next line the session sent through the bridge.
  std::optional<nlohmann::json> next() {
    while (true) {
      if (const auto nl = buffer_.find('\n'); nl != std::string::npos) {
        const std::string line = buffer_.substr(0, nl);
        buffer_.erase(0, nl + 1);
        return nlohmann::json::parse(line);
      }
      pollfd pfd{out_[0], POLLIN, 0};
      char chunk[4096];
      if (::poll(&pfd, 1, 10'000) <= 0) {
        return std::nullopt;
      }
      const ssize_t n = ::read(out_[0], chunk, sizeof chunk);
      if (n <= 0) {
        return std::nullopt;
      }
      buffer_.append(chunk, static_cast<std::size_t>(n));
    }
  }
  int wait() {
    close_input();
    thread_.join();
    return status_;
  }
  std::string err() { return read_all(err_); }

 private:
  int in_[2] = {-1, -1};
  int out_[2] = {-1, -1};
  std::FILE* err_ = nullptr;
  std::thread thread_;
  int status_ = -1;
  std::string buffer_;
};

const nlohmann::json kInitialize = {
    {"jsonrpc", "2.0"},
    {"id", 1},
    {"method", "initialize"},
    {"params",
     {{"protocolVersion", "2025-06-18"}, {"capabilities", nlohmann::json::object()}, {"clientInfo", {{"name", "bridge-client"}, {"version", "1"}}}}}};

}  // namespace

TEST_CASE("hefesto-cli mcp --attach bridges a stdio client to the desktop session", ATTACH_TAGS) {
  DeskHost host;
  host.enable();
  Bridge bridge{host.options().socket_dir, std::filesystem::path{"/work"}};
  bridge.send(kInitialize);
  auto r = bridge.next();
  REQUIRE(r);
  CHECK((*r)["id"] == 1);
  CHECK((*r)["result"]["protocolVersion"] == "2025-06-18");
  bridge.send({{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}});
  bridge.send({{"jsonrpc", "2.0"},
               {"id", 2},
               {"method", "tools/call"},
               {"params", {{"name", "session_info"}, {"arguments", nlohmann::json::object()}}}});
  r = bridge.next();
  REQUIRE(r);
  CHECK((*r)["id"] == 2);
  CHECK_FALSE((*r)["result"].value("isError", false));
  REQUIRE(host.wait_clients(1));
  CHECK(host.endpoint().state().clients[0].client == "bridge-client");
  // The client closes its input: the session sees the end, the bridge exits 0.
  CHECK(bridge.wait() == 0);
  CHECK(host.wait_clients(0));
}

TEST_CASE("mcp --attach picks the only session without --project", ATTACH_TAGS) {
  DeskHost host;
  host.enable();
  Bridge bridge{host.options().socket_dir, std::nullopt};
  bridge.send(kInitialize);
  const auto r = bridge.next();
  REQUIRE(r);
  CHECK((*r)["id"] == 1);
  CHECK(bridge.wait() == 0);
}

TEST_CASE("Attach without a running session", ATTACH_TAGS) {
  TempDir dir;
  Bridge bridge{dir.path() / "none", std::nullopt};
  CHECK(bridge.wait() == 2);
  const std::string err = bridge.err();
  CHECK(err.find("MCP-ENDPOINT-005") != std::string::npos);
  CHECK(std::count(err.begin(), err.end(), '\n') == 1);  // one line
}

TEST_CASE("mcp --attach with several sessions names them; --project picks one", ATTACH_TAGS) {
  TempDir dir;
  REQUIRE(posix::prepare_private_dir(dir.path() / "d").ok());
  for (const pid_t pid : {::getpid(), ::getppid()}) {  // two running processes
    posix::SocketDescriptor d;
    d.pid = pid;
    d.socket = (dir.path() / "d" / (std::to_string(pid) + ".sock")).string();  // nothing listens
    d.project = "/project-" + std::to_string(pid);
    d.token = "00";
    REQUIRE(posix::write_descriptor(dir.path() / "d", d).ok());
  }
  {
    Bridge bridge{dir.path() / "d", std::nullopt};
    CHECK(bridge.wait() == 2);
    const std::string err = bridge.err();
    CHECK(err.find("several desktop sessions") != std::string::npos);
    CHECK(err.find("pid " + std::to_string(::getpid())) != std::string::npos);
    CHECK(err.find("pid " + std::to_string(::getppid())) != std::string::npos);
  }
  {
    // The named one is chosen; its socket is gone, so it is not reachable.
    Bridge bridge{dir.path() / "d", std::filesystem::path{"/project-" + std::to_string(::getpid())}};
    CHECK(bridge.wait() == 2);
    const std::string err = bridge.err();
    CHECK(err.find("MCP-ENDPOINT-005") != std::string::npos);
    CHECK(err.find("several") == std::string::npos);
  }
}

TEST_CASE("mcp --attach reports a session that closes the connection without answering", ATTACH_TAGS) {
  DeskHost host;
  host.enable();
  // A descriptor with the wrong token for this session's socket.
  auto descriptors = posix::list_descriptors(host.options().socket_dir);
  REQUIRE(descriptors.size() == 1);
  descriptors[0].token = "0000";
  REQUIRE(posix::write_descriptor(host.options().socket_dir, descriptors[0]).ok());
  // Repeated: the session may close before or after the bridge forwards the
  // client's line, and a forward refused by a closed session once counted as
  // the client's end of input (exit 0, no message; seen on the ASan leg).
  for (int round = 0; round < 20; ++round) {
    INFO("round " << round);
    Bridge bridge{host.options().socket_dir, std::nullopt};
    bridge.send(kInitialize);
    CHECK_FALSE(bridge.next());
    CHECK(bridge.wait() == 1);
    CHECK(bridge.err().find("closed the connection") != std::string::npos);
  }
}
