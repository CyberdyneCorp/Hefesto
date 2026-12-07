// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli mcp --attach` (agent-mcp-server "Desktop endpoint"; design
// D14, task 11.3).

#include "mcp_attach.hpp"

#include <array>
#include <cerrno>
#include <csignal>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "app.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/diag/format.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/platform_posix/local_socket.hpp"

namespace hefesto::cli {

namespace {

namespace posix = platform_posix;
using Path = std::filesystem::path;

void error_line(std::FILE* err, const diag::Diagnostic& d) {
  const std::string text = diag::format_text(d);
  std::fwrite(text.data(), 1, text.size(), err);
  std::fputc('\n', err);
  std::fflush(err);
}

bool write_all(int fd, std::string_view bytes) {
  while (!bytes.empty()) {
#if defined(MSG_NOSIGNAL)
    ssize_t n = ::send(fd, bytes.data(), bytes.size(), MSG_NOSIGNAL);
    if (n < 0 && errno == ENOTSOCK) {
      n = ::write(fd, bytes.data(), bytes.size());
    }
#else
    const ssize_t n = ::write(fd, bytes.data(), bytes.size());
#endif
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      return false;
    }
    bytes.remove_prefix(static_cast<std::size_t>(n));
  }
  return true;
}

// Ignores SIGPIPE while the bridge runs: a client that goes away must not
// kill the bridge in the middle of a write.
class IgnorePipe {
 public:
  explicit IgnorePipe(bool install) : install_(install) {
    if (install_) {
      struct sigaction ignore {};
      ignore.sa_handler = SIG_IGN;
      sigemptyset(&ignore.sa_mask);
      sigaction(SIGPIPE, &ignore, &old_);
    }
  }
  ~IgnorePipe() {
    if (install_) {
      sigaction(SIGPIPE, &old_, nullptr);
    }
  }
  IgnorePipe(const IgnorePipe&) = delete;
  IgnorePipe& operator=(const IgnorePipe&) = delete;

 private:
  bool install_;
  struct sigaction old_ {};
};

std::string names_of(const std::vector<posix::SocketDescriptor>& sessions) {
  std::string out;
  for (const auto& d : sessions) {
    out += (out.empty() ? "" : ", ") + std::string{"pid "} + std::to_string(d.pid) + " (" + d.project + ")";
  }
  return out;
}

struct Choice {
  std::optional<posix::SocketDescriptor> session;
  std::optional<diag::Diagnostic> refusal;
};

// The running session to attach to (design D14).
Choice choose(const Path& dir, const std::optional<Path>& project) {
  std::vector<posix::SocketDescriptor> running;
  std::string wanted;
  if (project) {
    std::error_code ec;
    const Path canonical = std::filesystem::canonical(*project, ec);
    wanted = (ec ? *project : canonical).string();
  }
  for (auto& d : posix::list_descriptors(dir)) {
    if (posix::process_alive(d.pid) && (wanted.empty() || d.project == wanted)) {
      running.push_back(std::move(d));
    }
  }
  if (running.size() == 1) {
    return Choice{running.front(), std::nullopt};
  }
  if (running.empty()) {
    const std::string which = wanted.empty() ? std::string{} : " for " + wanted;
    return Choice{std::nullopt, diag::make(mcp::codes::kEndpointNoSession,
                                           "no running desktop session" + which +
                                               " has the MCP endpoint enabled (Agent > MCP Server...)")};
  }
  return Choice{std::nullopt, diag::make(mcp::codes::kEndpointNoSession,
                                         "several desktop sessions have the MCP endpoint enabled: " +
                                             names_of(running) + "; name one with --project <dir>")};
}

// Copies bytes both ways until the session closes, or the client closes
// and the session has answered what it sent.
class Bridge {
 public:
  Bridge(int in_fd, int out_fd, int socket) : in_fd_(in_fd), out_fd_(out_fd), socket_(socket) {}

  // Returns the exit status.
  int run() {
    while (true) {
      std::array<pollfd, 2> fds{pollfd{socket_, POLLIN, 0}, pollfd{input_open_ ? in_fd_ : -1, POLLIN, 0}};
      if (!wait(fds)) {
        return kExitFailure;
      }
      const Input input = ready(fds[1]) ? forward_input() : Input::more;
      if (input == Input::session_gone) {
        return session_spoke_ ? kExitOk : kExitFailure;
      }
      if (input == Input::ended) {
        input_open_ = false;
        ::shutdown(socket_, SHUT_WR);  // the session sees the end of input
      }
      if (ready(fds[0]) && !forward_output()) {
        return session_spoke_ || !input_open_ ? kExitOk : kExitFailure;
      }
    }
  }

 private:
  // What forwarding the client's input found: more to come, the client's
  // end of input, or a session that closed before taking the bytes (a
  // refused token closes without a byte; it is not the client's end).
  enum class Input { more, ended, session_gone };

  // Blocks until one side is readable; false on a poll error.
  static bool wait(std::array<pollfd, 2>& fds) {
    while (::poll(fds.data(), 2, -1) < 0) {  // fds holds two entries
      if (errno != EINTR) {
        return false;
      }
    }
    return true;
  }
  static bool ready(const pollfd& fd) { return fd.fd >= 0 && (fd.revents & (POLLIN | POLLHUP | POLLERR)) != 0; }

  Input forward_input() {
    const ssize_t n = read_some(in_fd_);
    if (n <= 0) {
      return Input::ended;
    }
    return write_all(socket_, std::string_view{buffer_.data(), static_cast<std::size_t>(n)}) ? Input::more
                                                                                              : Input::session_gone;
  }
  // false once the session closed (or the client cannot take more).
  bool forward_output() {
    const ssize_t n = read_some(socket_);
    if (n <= 0) {
      return false;
    }
    session_spoke_ = true;
    return write_all(out_fd_, std::string_view{buffer_.data(), static_cast<std::size_t>(n)});
  }
  ssize_t read_some(int fd) {
    while (true) {
      const ssize_t n = ::read(fd, buffer_.data(), buffer_.size());
      if (n < 0 && errno == EINTR) {
        continue;
      }
      return n;
    }
  }

  int in_fd_;
  int out_fd_;
  int socket_;
  bool input_open_ = true;
  bool session_spoke_ = false;
  std::array<char, 64 * 1024> buffer_{};
};

}  // namespace

int run_attach(const std::optional<Path>& project, const AttachIo& io) {
  const Path dir = io.socket_dir.value_or(posix::default_socket_dir());
  const Choice choice = choose(dir, project);
  if (!choice.session) {
    error_line(io.err, *choice.refusal);
    return kExitUsage;
  }
  auto connected = posix::connect_local(choice.session->socket);
  if (!connected) {
    error_line(io.err, connected.error());
    return kExitUsage;
  }
  const int socket = connected.value();
  const IgnorePipe pipe_guard{io.handle_signals};
  int status = kExitFailure;
  if (write_all(socket, posix::token_line(choice.session->token))) {
    Bridge bridge{io.in_fd, io.out_fd, socket};
    status = bridge.run();
  }
  if (status != kExitOk) {
    error_line(io.err, diag::make(mcp::codes::kEndpointToken,
                                  "the desktop session closed the connection without answering (a refused "
                                  "token or user, or too many clients: see its MCP Activity panel)"));
  }
  ::close(socket);
  return status;
}

}  // namespace hefesto::cli
