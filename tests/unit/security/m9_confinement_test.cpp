// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 security review (openspec/changes/m9-lvs-simulation task 18.1, design
// D22 "Worker confinement", D9 "Confinement"; simulation-engine-embedding
// "Worker confinement"): hefesto-simd's confine() applied in a forked child,
// which then attempts what a hostile deck would make the engine do: a TCP
// connection, a UDP datagram, a Unix-socket connection to another local
// service, a write outside the job directory, a write into the PDK store
// (also when the store lies inside the job directory), a write through a
// symbolic link that leaves the job directory, a process spawn, a fork, and
// a signal to another process. Each must fail with an OS error; the job
// directory stays writable. The worker-level variant (a deck through
// hefesto-simd and the stand-in adapter) is in m9_worker_confinement_test.cpp.
//
// Linux without Landlock does not confine file writes (the job log says so):
// the write checks are then skipped with a warning, as in
// tests/unit/platform/worker_host_simd_test.cpp.
//
// Owner: SECURITY (M9 R10, BETA-EXIT workstream).

#include <catch2/catch_test_macros.hpp>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <system_error>

#include "sandbox/sandbox.hpp"

extern char** environ;  // NOLINT(readability-redundant-declaration)

namespace {

namespace fs = std::filesystem;
using hefesto::simd::Confinement;

constexpr const char* kNoWriteConfinement = "NOLANDLOCK ";

class TempDir {
 public:
  explicit TempDir(const std::string& tag) {
    static std::atomic<int> counter{0};
    // Short, under /tmp: a Unix socket path must fit sun_path (104 bytes on macOS).
    path_ = fs::path{"/tmp"} / ("hsec-" + tag + "-" + std::to_string(::getpid()) + "-" + std::to_string(counter++));
    fs::remove_all(path_);
    fs::create_directories(path_);
    path_ = fs::canonical(path_);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
  ~TempDir() {
    std::error_code ignored;
    fs::remove_all(path_, ignored);
  }
  [[nodiscard]] const fs::path& path() const noexcept { return path_; }

 private:
  fs::path path_;
};

std::string denied(int error) { return std::string{"denied ("} + std::strerror(error) + ")"; }

// In the child: confines it, then runs `attempt`.
std::string confined_report(const Confinement& confinement, const std::function<std::string()>& attempt) {
  const auto result = hefesto::simd::confine(confinement);
  if (!result.ok) {
    return "confine failed: " + result.error;
  }
  const bool writes_unconfined = std::any_of(result.notes.begin(), result.notes.end(), [](const std::string& note) {
    return note.find("Landlock unavailable") != std::string::npos;
  });
  return (writes_unconfined ? std::string{kNoWriteConfinement} : std::string{}) + attempt();
}

// Runs `attempt` in a child confined by `confinement`; returns what it
// reported, prefixed with kNoWriteConfinement when file writes are not
// confined, or "confine failed: <why>".
std::string in_confined_child(const Confinement& confinement, const std::function<std::string()>& attempt) {
  int fds[2];  // NOLINT(cppcoreguidelines-avoid-c-arrays)
  REQUIRE(::pipe(fds) == 0);
  const pid_t pid = ::fork();
  REQUIRE(pid >= 0);
  if (pid == 0) {
    ::close(fds[0]);
    const std::string text = confined_report(confinement, attempt);
    (void)!::write(fds[1], text.data(), text.size());
    ::_exit(0);
  }
  ::close(fds[1]);
  std::string text;
  char buffer[512];  // NOLINT(cppcoreguidelines-avoid-c-arrays)
  for (ssize_t n = 0; (n = ::read(fds[0], buffer, sizeof buffer)) > 0;) {
    text.append(buffer, static_cast<std::size_t>(n));
  }
  ::close(fds[0]);
  int status = 0;
  ::waitpid(pid, &status, 0);
  CHECK(WIFEXITED(status));
  return text;
}

std::string try_write(const fs::path& path) {
  const int fd = ::open(path.c_str(), O_CREAT | O_WRONLY | O_TRUNC | O_CLOEXEC, 0644);
  if (fd < 0) {
    return denied(errno);
  }
  ::close(fd);
  return "ok";
}

std::string try_tcp(int port) {
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return denied(errno);
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<std::uint16_t>(port));
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const int rc = ::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address);  // NOLINT
  const int error = errno;
  ::close(fd);
  return rc == 0 ? "connected" : denied(error);
}

std::string try_udp() {
  const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) {
    return denied(errno);
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(9);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const ssize_t rc = ::sendto(fd, "x", 1, 0, reinterpret_cast<const sockaddr*>(&address), sizeof address);  // NOLINT
  const int error = errno;
  ::close(fd);
  return rc == 1 ? "sent" : denied(error);
}

std::string try_unix(const fs::path& socket_path) {
  const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    return denied(errno);
  }
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  std::strncpy(address.sun_path, socket_path.c_str(), sizeof address.sun_path - 1);
  const int rc = ::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address);  // NOLINT
  const int error = errno;
  ::close(fd);
  return rc == 0 ? "connected" : denied(error);
}

std::string try_spawn() {
  pid_t pid = 0;
  std::string sh = "/bin/sh";
  std::string flag = "-c";
  std::string script = "exit 0";
  char* argv[] = {sh.data(), flag.data(), script.data(), nullptr};  // NOLINT(cppcoreguidelines-avoid-c-arrays)
  const int rc = ::posix_spawn(&pid, sh.c_str(), nullptr, nullptr, argv, environ);
  if (rc != 0) {
    return denied(rc);
  }
  int status = 0;
  ::waitpid(pid, &status, 0);
  return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? "spawned" : "denied (child failed)";
}

std::string try_fork() {
  const pid_t pid = ::fork();
  if (pid < 0) {
    return denied(errno);
  }
  if (pid == 0) {
    ::_exit(0);
  }
  int status = 0;
  ::waitpid(pid, &status, 0);
  return "forked";
}

// A listening Unix socket (another local service).
class UnixListener {
 public:
  explicit UnixListener(fs::path path) : path_(std::move(path)), fd_(::socket(AF_UNIX, SOCK_STREAM, 0)) {
    REQUIRE(fd_ >= 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::strncpy(address.sun_path, path_.c_str(), sizeof address.sun_path - 1);
    REQUIRE(::bind(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0);  // NOLINT
    REQUIRE(::listen(fd_, 4) == 0);
  }
  UnixListener(const UnixListener&) = delete;
  UnixListener& operator=(const UnixListener&) = delete;
  ~UnixListener() {
    ::close(fd_);
    ::unlink(path_.c_str());
  }
  [[nodiscard]] const fs::path& path() const noexcept { return path_; }

 private:
  fs::path path_;
  int fd_;
};

class TcpListener {
 public:
  TcpListener() : fd_(::socket(AF_INET, SOCK_STREAM, 0)) {
    REQUIRE(fd_ >= 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(::bind(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0);  // NOLINT
    REQUIRE(::listen(fd_, 4) == 0);
    socklen_t size = sizeof address;
    REQUIRE(::getsockname(fd_, reinterpret_cast<sockaddr*>(&address), &size) == 0);  // NOLINT
    port_ = ntohs(address.sin_port);
  }
  TcpListener(const TcpListener&) = delete;
  TcpListener& operator=(const TcpListener&) = delete;
  ~TcpListener() { ::close(fd_); }
  [[nodiscard]] int port() const noexcept { return port_; }

 private:
  int fd_;
  int port_ = 0;
};

bool starts_with(const std::string& text, const std::string& prefix) { return text.rfind(prefix, 0) == 0; }

// Checks a write attempt's report: denied, unless the platform does not
// confine writes (then a warning).
void check_write_denied(const std::string& report, const fs::path& target) {
  if (starts_with(report, kNoWriteConfinement)) {
    WARN("Landlock is unavailable on this kernel: file writes are not confined (noted in the job log)");
    return;
  }
  CHECK(starts_with(report, "denied"));
  CHECK_FALSE(fs::exists(target));
}

}  // namespace

TEST_CASE("Confined worker: TCP, UDP and Unix sockets are denied",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  const TempDir job{"job"};
  const TempDir other{"svc"};
  const TcpListener tcp;
  const UnixListener service{other.path() / "s.sock"};
  const Confinement confinement{job.path().string(), {}};
  CHECK(in_confined_child(confinement, [&] { return try_tcp(tcp.port()); }).find("denied") != std::string::npos);
  CHECK(in_confined_child(confinement, [] { return try_udp(); }).find("denied") != std::string::npos);
  // Regression (M9 R10 review): Linux allowed AF_UNIX sockets, so a deck could
  // reach a local service through its socket file.
  CHECK(in_confined_child(confinement, [&] { return try_unix(service.path()); }).find("denied") != std::string::npos);
}

TEST_CASE("Confined worker: process spawn and fork are denied",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  const TempDir job{"job"};
  const Confinement confinement{job.path().string(), {}};
  const std::string spawn = in_confined_child(confinement, [] { return try_spawn(); });
  CHECK(spawn.find("denied") != std::string::npos);
  const std::string forked = in_confined_child(confinement, [] { return try_fork(); });
  CHECK(forked.find("denied") != std::string::npos);
}

// Regression (M9 R10 review): the confined worker could signal any process
// of the user (kill(-1, SIGKILL) included).
TEST_CASE("Confined worker: a signal to another process is denied, to itself allowed",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  const TempDir job{"job"};
  const Confinement confinement{job.path().string(), {}};
  const pid_t parent = ::getpid();
  const std::string other = in_confined_child(confinement, [parent] {
    return ::kill(parent, SIGURG) == 0 ? std::string{"signalled"} : denied(errno);
  });
  INFO(other);
  CHECK(other.find("denied") != std::string::npos);
  const std::string self = in_confined_child(confinement, [] {
    return ::kill(::getpid(), SIGURG) == 0 ? std::string{"self ok"} : denied(errno);
  });
  CHECK(self.find("self ok") != std::string::npos);
}

TEST_CASE("Confined worker: writes outside the job directory and into the PDK store are denied",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  const TempDir job{"job"};
  const TempDir home{"home"};
  const TempDir pdk{"pdk"};
  const Confinement confinement{job.path().string(), {pdk.path().string()}};
  const fs::path inside = job.path() / "allowed.txt";
  CHECK(in_confined_child(confinement, [&] { return try_write(inside); }).ends_with("ok"));
  CHECK(fs::exists(inside));
  const fs::path outside = home.path() / "escaped.txt";
  check_write_denied(in_confined_child(confinement, [&] { return try_write(outside); }), outside);
  const fs::path model = pdk.path() / "models.lib";
  check_write_denied(in_confined_child(confinement, [&] { return try_write(model); }), model);
  // A symbolic link in the job directory that points outside it.
  fs::create_directory_symlink(home.path(), job.path() / "link");
  const fs::path through = job.path() / "link" / "through-link.txt";
  check_write_denied(in_confined_child(confinement, [&] { return try_write(through); }), home.path() / "through-link.txt");
}

// Regression (M9 R10 review): on Linux, Landlock cannot deny a part of the
// writable job directory again, so a PDK store inside it stayed writable.
// Confinement now fails there; on macOS the profile denies the store last.
TEST_CASE("Confined worker: a PDK store inside the job directory stays read-only",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  const TempDir job{"job"};
  const fs::path store = job.path() / "pdk";
  fs::create_directories(store);
  const Confinement confinement{job.path().string(), {store.string()}};
  const fs::path model = store / "models.lib";
  const std::string report = in_confined_child(confinement, [&] { return try_write(model); });
#if defined(__APPLE__)
  CHECK(starts_with(report, "denied"));
  CHECK_FALSE(fs::exists(model));
#else
  CHECK(starts_with(report, "confine failed: read-only root"));
  CHECK_FALSE(fs::exists(model));
#endif
}
