// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The per-user Unix domain socket of the desktop MCP endpoint (capability
// agent-mcp-server "Desktop endpoint", "No network access and no model
// calls"; Q-AGENT-9, -10; openspec/changes/m11-agent-mcp-server design D14):
//
//   - a private directory (mode 0700, owned by this user; an existing one
//     owned by another user, not a directory, or with any group or other
//     permission bit is refused with MCP-ENDPOINT-001);
//   - `<pid>.sock` bound in it (mode 0600) and listened on with a backlog of
//     4; a socket path longer than sun_path holds (104 bytes on macOS, 108
//     on Linux) falls back to /tmp/hefesto-<uid>/ under the same checks;
//   - connections accepted on a background thread: the peer must have this
//     user id (SO_PEERCRED on Linux, getpeereid on macOS; MCP-ENDPOINT-003),
//     then send `{"hefesto_token":"<token>"}` and a newline within 5 s and
//     4 KiB (compared in constant time; MCP-ENDPOINT-002), and at most 4
//     connections are open at once (MCP-ENDPOINT-004). A refused connection
//     is closed without a byte written;
//   - the descriptor files `<pid>.json` (mode 0600) that name a running
//     session's socket, project and token, and the liveness check that
//     drops stale ones.
//
// Only AF_UNIX sockets are ever created here; nothing listens on a network
// address. The core declares the MCP transport; this file is the POSIX host
// part (scripts/check_core_includes.py keeps socket headers out of the core).
//
// Owner: ENDPOINT (m11-agent-mcp-server design D3).

#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::platform_posix {

/// The longest socket path a sockaddr_un holds (sun_path without its NUL).
[[nodiscard]] std::size_t max_socket_path() noexcept;

/// The per-user socket directory of the spec: `~/Library/Caches/hefesto/mcp`
/// on macOS; `$XDG_RUNTIME_DIR/hefesto/mcp`, else `~/.cache/hefesto/mcp`, on
/// Linux. Empty when there is no home directory.
[[nodiscard]] platform::Path default_socket_dir();
/// The short fallback `/tmp/hefesto-<uid>`.
[[nodiscard]] platform::Path fallback_socket_dir();

/// Creates `dir` (and its missing parents) and makes sure it is private:
/// a directory (not a link) owned by this user with no group or other
/// permission bits. A directory this call created gets mode 0700.
/// MCP-ENDPOINT-001 otherwise.
[[nodiscard]] diag::Status prepare_private_dir(const platform::Path& dir);

/// The user id of the process at the other end of the connected Unix
/// socket `fd`; nullopt when the platform cannot tell.
[[nodiscard]] std::optional<std::uint32_t> peer_uid(int fd);

/// Connects to the Unix socket at `path`; the connected descriptor (close
/// on exec). MCP-ENDPOINT-005 when nothing listens there.
[[nodiscard]] diag::Outcome<int> connect_local(const platform::Path& path);

/// The token line a client sends first.
[[nodiscard]] std::string token_line(std::string_view token);

/// Whether `a` equals `b`, in time independent of where they differ.
[[nodiscard]] bool constant_time_equal(std::string_view a, std::string_view b) noexcept;

/// `bytes` random bytes from the platform's secure source (arc4random_buf
/// on macOS, getrandom or /dev/urandom on Linux), hex-encoded.
[[nodiscard]] diag::Outcome<std::string> random_hex(std::size_t bytes);

/// Whether a process with id `pid` runs (kill(pid, 0); a process of
/// another user counts as running).
[[nodiscard]] bool process_alive(std::int64_t pid) noexcept;

// ---- connections ----------------------------------------------------------

/// One accepted and authenticated connection. Owns its descriptor; while it
/// lives it counts against the listener's connection limit.
class LocalConnection {
 public:
  LocalConnection(int fd, std::string leftover, std::shared_ptr<std::atomic<std::size_t>> open_count);
  ~LocalConnection();
  LocalConnection(const LocalConnection&) = delete;
  LocalConnection& operator=(const LocalConnection&) = delete;

  /// The next bytes from the peer (first the bytes that followed the token
  /// line); nullopt at the end of input, on an error or after shutdown().
  [[nodiscard]] std::optional<std::string> read_chunk();
  /// Writes all of `bytes` (retrying short writes and EINTR; never raises
  /// SIGPIPE); false once the peer is gone.
  bool write_all(std::string_view bytes);
  /// Ends both directions; a read blocked in another thread returns.
  void shutdown() noexcept;

  [[nodiscard]] int fd() const noexcept { return fd_; }

 private:
  int fd_;
  std::string leftover_;
  std::shared_ptr<std::atomic<std::size_t>> open_count_;
};

/// What the listener needs. `name` defaults to `<pid>.sock`.
struct ListenerOptions {
  platform::Path dir;  // empty: default_socket_dir()
  std::string name;
  std::string token;   // the expected token (hex)
  std::size_t max_connections = 4;                 // Q-AGENT-10
  std::size_t max_token_line = std::size_t{4} << 10U;  // Q-AGENT-23
  std::chrono::milliseconds token_timeout{5000};
  int backlog = 4;
};

class LocalSocketListener {
 public:
  /// An authenticated connection, called on the accept thread.
  using AcceptFn = std::function<void(std::unique_ptr<LocalConnection>)>;
  /// A refused attempt (MCP-ENDPOINT-002, -003, -004), for the activity
  /// panel; called on the accept thread.
  using RefuseFn = std::function<void(const diag::Diagnostic&)>;

  LocalSocketListener();
  ~LocalSocketListener();
  LocalSocketListener(const LocalSocketListener&) = delete;
  LocalSocketListener& operator=(const LocalSocketListener&) = delete;

  /// Prepares the directory, binds and listens, and starts the accept
  /// thread. MCP-ENDPOINT-001 for an unsafe directory or a failed bind.
  [[nodiscard]] diag::Status start(ListenerOptions options, AcceptFn on_accept, RefuseFn on_refuse = {});
  /// Stops accepting, joins the accept thread and removes the socket file.
  /// Connections handed out stay open until their owner drops them.
  void stop();

  [[nodiscard]] bool running() const noexcept { return thread_.joinable(); }
  /// The bound socket path (empty before start()).
  [[nodiscard]] const platform::Path& path() const noexcept { return path_; }
  /// Connections handed out and still open.
  [[nodiscard]] std::size_t open_connections() const noexcept { return open_count_->load(); }

 private:
  void accept_loop();
  void handle(int fd);
  [[nodiscard]] std::optional<std::string> read_token_line(int fd, diag::Diagnostic& refused) const;
  void refuse(int fd, std::string_view code, std::string text);

  ListenerOptions options_;
  AcceptFn on_accept_;
  RefuseFn on_refuse_;
  platform::Path path_;
  int listen_fd_ = -1;
  int wake_[2] = {-1, -1};  // self-pipe: stop() wakes the accept poll
  std::shared_ptr<std::atomic<std::size_t>> open_count_;
  std::thread thread_;
};

// ---- descriptors ----------------------------------------------------------

/// `<pid>.json` (design D14): what an attaching client needs.
struct SocketDescriptor {
  std::int64_t pid = 0;
  std::string socket;   // the socket path
  std::string project;  // the project folder's canonical path
  std::string token;    // hex
  std::string started;  // ISO 8601 UTC

  friend bool operator==(const SocketDescriptor&, const SocketDescriptor&) = default;
};

/// The descriptor's JSON text (one line).
[[nodiscard]] std::string descriptor_json(const SocketDescriptor& d);
/// Parses a descriptor; nullopt when malformed (64 KiB at most).
[[nodiscard]] std::optional<SocketDescriptor> parse_descriptor(std::string_view text);
/// Writes `<dir>/<pid>.json` with mode 0600 (atomically: a temporary file
/// of mode 0600 renamed over it).
[[nodiscard]] diag::Status write_descriptor(const platform::Path& dir, const SocketDescriptor& d);
/// The descriptors in `dir` (malformed files and other names skipped),
/// sorted by pid.
[[nodiscard]] std::vector<SocketDescriptor> list_descriptors(const platform::Path& dir);
/// Removes the descriptors of `dir` whose process no longer runs, and their
/// sockets; returns how many it removed.
std::size_t remove_stale_descriptors(const platform::Path& dir);
/// The path of the descriptor of `pid` in `dir`.
[[nodiscard]] platform::Path descriptor_path(const platform::Path& dir, std::int64_t pid);

}  // namespace hefesto::platform_posix
