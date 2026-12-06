// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// platform_posix::LocalSocketListener, connect_local, peer_uid and the
// descriptor files (agent-mcp-server "Desktop endpoint", "No network access
// and no model calls"; Q-AGENT-9, -10, -23; m11-agent-mcp-server task 11.1).
// Runs on Linux and macOS.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "endpoint/desk_host.hpp"
#include "hefesto/platform_posix/local_socket.hpp"

namespace posix = hefesto::platform_posix;
using hefesto::mcp::test::SocketClient;
using hefesto::mcp::test::TempDir;

#define SOCKET_TAGS "[cap:agent-mcp-server][req:Desktop endpoint]"

namespace {

int mode_of(const std::filesystem::path& path) {
  struct stat info {};
  REQUIRE(::lstat(path.c_str(), &info) == 0);
  return static_cast<int>(info.st_mode & 0777);
}

// A listener whose accepted connections are kept, and its refusals.
struct Listening {
  posix::LocalSocketListener listener;
  std::mutex mutex;
  std::vector<std::unique_ptr<posix::LocalConnection>> accepted;
  std::vector<std::string> refused;

  Listening() = default;
  ~Listening() { listener.stop(); }  // its thread uses the members below `listener`
  Listening(const Listening&) = delete;
  Listening& operator=(const Listening&) = delete;

  void start(posix::ListenerOptions options) {
    REQUIRE(listener
                .start(
                    std::move(options),
                    [this](std::unique_ptr<posix::LocalConnection> c) {
                      const std::lock_guard lock{mutex};
                      accepted.push_back(std::move(c));
                    },
                    [this](const hefesto::diag::Diagnostic& d) {
                      const std::lock_guard lock{mutex};
                      refused.push_back(d.code);
                    })
                .ok());
  }
  bool wait_accepted(std::size_t n) {
    for (int i = 0; i < 2000; ++i) {
      {
        const std::lock_guard lock{mutex};
        if (accepted.size() >= n) {
          return true;
        }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    return false;
  }
  bool wait_refused(std::string_view code) {
    for (int i = 0; i < 2000; ++i) {
      {
        const std::lock_guard lock{mutex};
        if (std::find(refused.begin(), refused.end(), code) != refused.end()) {
          return true;
        }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    return false;
  }
};

posix::ListenerOptions options_in(const TempDir& dir, std::string token = "abc123") {
  posix::ListenerOptions o;
  o.dir = dir.path() / "mcp";
  o.token = std::move(token);
  o.token_timeout = std::chrono::milliseconds{300};
  return o;
}

}  // namespace

TEST_CASE("the socket directory is private: created 0700, others refused", SOCKET_TAGS) {
  TempDir dir;
  const auto fresh = dir.path() / "a" / "mcp";
  REQUIRE(posix::prepare_private_dir(fresh).ok());
  CHECK(mode_of(fresh) == 0700);
  CHECK(posix::prepare_private_dir(fresh).ok());  // again: fine
  const auto open = dir.path() / "open";
  std::filesystem::create_directory(open);
  ::chmod(open.c_str(), 0755);
  auto refused = posix::prepare_private_dir(open);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "MCP-ENDPOINT-001");
  const auto link = dir.path() / "link";
  std::filesystem::create_directory_symlink(fresh, link);
  refused = posix::prepare_private_dir(link);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "MCP-ENDPOINT-001");
  const auto file = dir.path() / "file";
  { std::ofstream{file} << "x"; }
  CHECK_FALSE(posix::prepare_private_dir(file).ok());
  CHECK_FALSE(posix::prepare_private_dir({}).ok());
}

TEST_CASE("No listening network socket: only a 0600 Unix socket in a 0700 directory", SOCKET_TAGS
          "[cap:agent-mcp-server][req:No network access and no model calls]") {
  TempDir dir;
  Listening l;
  l.start(options_in(dir));
  const auto path = l.listener.path();
  CHECK(path.filename() == std::to_string(::getpid()) + ".sock");
  struct stat info {};
  REQUIRE(::lstat(path.c_str(), &info) == 0);
  CHECK(S_ISSOCK(info.st_mode));
  CHECK(mode_of(path) == 0600);
  CHECK(mode_of(path.parent_path()) == 0700);
  l.listener.stop();
  CHECK_FALSE(std::filesystem::exists(path));
}

TEST_CASE("a socket path longer than sun_path falls back to /tmp/hefesto-<uid>", SOCKET_TAGS) {
  TempDir dir;
  posix::ListenerOptions o = options_in(dir);
  o.dir = dir.path() / std::string(posix::max_socket_path(), 'd');
  o.name = "fallback-test-" + std::to_string(::getpid()) + ".sock";
  Listening l;
  l.start(std::move(o));
  CHECK(l.listener.path().parent_path() == posix::fallback_socket_dir());
  CHECK(mode_of(posix::fallback_socket_dir()) == 0700);
  SocketClient c{l.listener.path(), std::string{"abc123"}};
  CHECK(l.wait_accepted(1));
  l.listener.stop();
  std::error_code ec;
  std::filesystem::remove(posix::fallback_socket_dir(), ec);  // only when empty
}

TEST_CASE("the right token is accepted; bytes after it reach the connection", SOCKET_TAGS) {
  TempDir dir;
  Listening l;
  l.start(options_in(dir));
  SocketClient c{l.listener.path(), std::nullopt};
  c.send_raw(posix::token_line("abc123") + "{\"jsonrpc\":\"2.0\"}\n");
  REQUIRE(l.wait_accepted(1));
  const auto first = l.accepted[0]->read_chunk();
  REQUIRE(first);
  CHECK(*first == "{\"jsonrpc\":\"2.0\"}\n");
  CHECK(l.accepted[0]->write_all("{\"ok\":1}\n"));
  const auto echoed = c.next();
  REQUIRE(echoed);
  CHECK((*echoed)["ok"] == 1);
}

TEST_CASE("Wrong token (listener): closed without a byte, MCP-ENDPOINT-002", SOCKET_TAGS) {
  TempDir dir;
  Listening l;
  l.start(options_in(dir));
  SocketClient bad{l.listener.path(), std::string{"0000"}};
  CHECK(bad.closed_by_peer());
  CHECK(bad.pending_bytes().empty());
  CHECK(l.wait_refused("MCP-ENDPOINT-002"));
  // Malformed lines, other members and a missing line count the same.
  for (const std::string line : {"{\"hefesto_token\":\"abc123\",\"x\":1}\n", "abc123\n", "{\"hefesto_token\":7}\n"}) {
    SocketClient c{l.listener.path(), std::nullopt};
    c.send_raw(line);
    CHECK(c.closed_by_peer());
  }
  SocketClient silent{l.listener.path(), std::nullopt};  // nothing within the (shortened) timeout
  CHECK(silent.closed_by_peer(std::chrono::seconds{5}));
  const std::lock_guard lock{l.mutex};
  CHECK(l.accepted.empty());
}

TEST_CASE("the token line is capped at 4 KiB", SOCKET_TAGS "[cap:agent-mcp-server][req:MCP input limits]") {
  TempDir dir;
  Listening l;
  l.start(options_in(dir));
  SocketClient c{l.listener.path(), std::nullopt};
  c.send_raw(std::string(5000, 'x'));
  CHECK(c.closed_by_peer());
  CHECK(l.wait_refused("MCP-ENDPOINT-002"));
}

TEST_CASE("at most 4 connections; a closed one frees its place", SOCKET_TAGS) {
  TempDir dir;
  Listening l;
  l.start(options_in(dir));
  std::vector<std::unique_ptr<SocketClient>> clients;
  for (int i = 0; i < 4; ++i) {
    clients.push_back(std::make_unique<SocketClient>(l.listener.path(), std::string{"abc123"}));
  }
  REQUIRE(l.wait_accepted(4));
  CHECK(l.listener.open_connections() == 4);
  SocketClient fifth{l.listener.path(), std::string{"abc123"}};
  CHECK(fifth.closed_by_peer());
  CHECK(l.wait_refused("MCP-ENDPOINT-004"));
  {
    const std::lock_guard lock{l.mutex};
    l.accepted.pop_back();  // the owner drops one connection
  }
  CHECK(l.listener.open_connections() == 3);
  SocketClient sixth{l.listener.path(), std::string{"abc123"}};
  CHECK(l.wait_accepted(4));
}

TEST_CASE("peer_uid is this user for a local peer", SOCKET_TAGS) {
  int fds[2] = {-1, -1};
  REQUIRE(::socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
  const auto uid = posix::peer_uid(fds[0]);
  REQUIRE(uid);
  CHECK(*uid == ::getuid());
  ::close(fds[0]);
  ::close(fds[1]);
}

TEST_CASE("connect_local to nothing is MCP-ENDPOINT-005", SOCKET_TAGS) {
  TempDir dir;
  const auto r = posix::connect_local(dir.path() / "none.sock");
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "MCP-ENDPOINT-005");
}

TEST_CASE("descriptors: written 0600, listed, stale ones removed", SOCKET_TAGS) {
  TempDir dir;
  REQUIRE(posix::prepare_private_dir(dir.path() / "d").ok());
  posix::SocketDescriptor mine;
  mine.pid = ::getpid();
  mine.socket = "/x/1.sock";
  mine.project = "/p";
  mine.token = "ff";
  REQUIRE(posix::write_descriptor(dir.path() / "d", mine).ok());
  CHECK(mode_of(posix::descriptor_path(dir.path() / "d", mine.pid)) == 0600);
  posix::SocketDescriptor gone = mine;
  gone.pid = 0x7FFFFFF0;  // no such process
  REQUIRE(posix::write_descriptor(dir.path() / "d", gone).ok());
  { std::ofstream{dir.path() / "d" / "junk.json"} << "{"; }
  auto listed = posix::list_descriptors(dir.path() / "d");
  REQUIRE(listed.size() == 2);
  CHECK(listed[0].pid == mine.pid);
  CHECK_FALSE(listed[0].started.empty());
  CHECK(posix::remove_stale_descriptors(dir.path() / "d") == 1);
  listed = posix::list_descriptors(dir.path() / "d");
  REQUIRE(listed.size() == 1);
  CHECK(listed[0].pid == mine.pid);
  CHECK_FALSE(posix::parse_descriptor("{\"pid\":\"1\"}"));
  mine.started = "2026-12-05T10:00:00Z";
  CHECK(posix::parse_descriptor(posix::descriptor_json(mine)) == mine);
}

TEST_CASE("the token compare and the random source", SOCKET_TAGS) {
  CHECK(posix::constant_time_equal("abc", "abc"));
  CHECK_FALSE(posix::constant_time_equal("abc", "abd"));
  CHECK_FALSE(posix::constant_time_equal("abc", "abcd"));
  CHECK_FALSE(posix::constant_time_equal("", "a"));
  const auto a = posix::random_hex(32);
  const auto b = posix::random_hex(32);
  REQUIRE(a.ok());
  REQUIRE(b.ok());
  CHECK(a.value().size() == 64);
  CHECK(a.value() != b.value());
  CHECK(posix::token_line("ab") == "{\"hefesto_token\":\"ab\"}\n");
  CHECK(posix::process_alive(::getpid()));
  CHECK_FALSE(posix::process_alive(0));
}
