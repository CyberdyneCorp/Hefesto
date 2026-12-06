// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The per-user Unix socket of the desktop MCP endpoint (agent-mcp-server
// "Desktop endpoint"; design D14).

#include "hefesto/platform_posix/local_socket.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#if defined(__linux__)
#include <sys/random.h>
#endif

#include <nlohmann/json.hpp>

#include "hefesto/mcp/codes.hpp"

namespace hefesto::platform_posix {

namespace {

namespace codes = mcp::codes;
using platform::Path;

constexpr std::size_t kMaxDescriptor = std::size_t{64} << 10U;
constexpr std::size_t kReadChunk = std::size_t{64} << 10U;

void set_cloexec(int fd) {
  ::fcntl(fd, F_SETFD, FD_CLOEXEC);
}

// SIGPIPE is never raised by a write to a peer that went away.
void no_sigpipe(int fd) {
#if defined(SO_NOSIGPIPE)
  const int on = 1;
  ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#else
  (void)fd;
#endif
}

ssize_t send_bytes(int fd, const char* data, std::size_t size) {
#if defined(MSG_NOSIGNAL)
  return ::send(fd, data, size, MSG_NOSIGNAL);
#else
  return ::send(fd, data, size, 0);
#endif
}

diag::Diagnostic unsafe_dir(const Path& dir, std::string_view why) {
  return diag::make(codes::kEndpointDirectory,
                    "the MCP socket directory " + dir.string() + " " + std::string{why});
}

std::optional<sockaddr_un> socket_address(const Path& path) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  const std::string text = path.string();
  if (text.size() > max_socket_path()) {
    return std::nullopt;
  }
  std::memcpy(address.sun_path, text.c_str(), text.size() + 1);
  return address;
}

std::string iso_now() {
  const std::time_t now = std::time(nullptr);
  std::tm utc{};
  gmtime_r(&now, &utc);
  std::array<char, 32> text{};
  static_cast<void>(std::strftime(text.data(), text.size(), "%Y-%m-%dT%H:%M:%SZ", &utc));
  return text.data();
}

// Creates `dir` with mode 0700 when it is missing (parents with 0700 too).
diag::Status create_private(const Path& dir) {
  std::error_code ec;
  if (std::filesystem::exists(std::filesystem::symlink_status(dir, ec))) {
    return diag::Done{};
  }
  if (!dir.parent_path().empty() && dir.parent_path() != dir) {
    std::filesystem::create_directories(dir.parent_path(), ec);
  }
  if (::mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) {
    return unsafe_dir(dir, std::string{"cannot be created: "} + std::strerror(errno));
  }
  return diag::Done{};
}

}  // namespace

std::size_t max_socket_path() noexcept {
  return sizeof(sockaddr_un::sun_path) - 1;
}

Path default_socket_dir() {
  const char* home = std::getenv("HOME");
#if defined(__APPLE__)
  return home != nullptr && *home != '\0' ? Path{home} / "Library" / "Caches" / "hefesto" / "mcp" : Path{};
#else
  if (const char* runtime = std::getenv("XDG_RUNTIME_DIR"); runtime != nullptr && *runtime == '/') {
    return Path{runtime} / "hefesto" / "mcp";
  }
  return home != nullptr && *home != '\0' ? Path{home} / ".cache" / "hefesto" / "mcp" : Path{};
#endif
}

Path fallback_socket_dir() {
  return Path{"/tmp"} / ("hefesto-" + std::to_string(::getuid()));
}

diag::Status prepare_private_dir(const Path& dir) {
  if (dir.empty()) {
    return unsafe_dir(dir, "is not known (no home directory)");
  }
  if (auto created = create_private(dir); !created) {
    return created;
  }
  struct stat info {};
  if (::lstat(dir.c_str(), &info) != 0) {
    return unsafe_dir(dir, std::string{"cannot be read: "} + std::strerror(errno));
  }
  if (!S_ISDIR(info.st_mode)) {
    return unsafe_dir(dir, "is not a directory");
  }
  if (info.st_uid != ::getuid()) {
    return unsafe_dir(dir, "belongs to another user");
  }
  if ((info.st_mode & 077) != 0) {
    return unsafe_dir(dir, "is readable or writable by other users (mode must be 0700)");
  }
  return diag::Done{};
}

std::optional<std::uint32_t> peer_uid(int fd) {
#if defined(__linux__)
  ucred credentials{};
  socklen_t size = sizeof credentials;
  if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &size) != 0) {
    return std::nullopt;
  }
  const std::uint32_t uid = credentials.uid;
  return uid;
#else
  uid_t uid = 0;
  gid_t gid = 0;
  if (::getpeereid(fd, &uid, &gid) != 0) {
    return std::nullopt;
  }
  const std::uint32_t peer = uid;
  return peer;
#endif
}

diag::Outcome<int> connect_local(const Path& path) {
  const auto address = socket_address(path);
  if (!address) {
    return diag::make(codes::kEndpointNoSession, "the socket path " + path.string() + " is too long");
  }
  const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    return diag::make(codes::kEndpointNoSession, std::string{"cannot create a socket: "} + std::strerror(errno));
  }
  set_cloexec(fd);
  no_sigpipe(fd);
  if (::connect(fd, reinterpret_cast<const sockaddr*>(&*address), sizeof *address) != 0) {
    const int error = errno;
    ::close(fd);
    return diag::make(codes::kEndpointNoSession,
                      "no desktop session listens at " + path.string() + ": " + std::strerror(error));
  }
  return fd;
}

std::string token_line(std::string_view token) {
  nlohmann::json line = nlohmann::json::object();
  line["hefesto_token"] = std::string{token};
  return line.dump() + "\n";
}

bool constant_time_equal(std::string_view a, std::string_view b) noexcept {
  unsigned char diff = a.size() == b.size() ? 0 : 1;
  const std::size_t n = std::max(a.size(), b.size());
  for (std::size_t i = 0; i < n; ++i) {
    const auto x = static_cast<unsigned char>(i < a.size() ? a[i] : 0);
    const auto y = static_cast<unsigned char>(i < b.size() ? b[i] : 0);
    diff = static_cast<unsigned char>(diff | (x ^ y));
  }
  return diff == 0;
}

diag::Outcome<std::string> random_hex(std::size_t bytes) {
  std::vector<unsigned char> raw(bytes);
#if defined(__APPLE__)
  ::arc4random_buf(raw.data(), raw.size());
#else
  std::size_t got = 0;
  while (got < raw.size()) {
    const ssize_t n = ::getrandom(raw.data() + got, raw.size() - got, 0);
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      return diag::make(codes::kEndpointDirectory, "the secure random source failed");
    }
    got += static_cast<std::size_t>(n);
  }
#endif
  static constexpr std::string_view kHex = "0123456789abcdef";
  std::string out;
  out.reserve(bytes * 2);
  for (const unsigned char byte : raw) {
    out += kHex[static_cast<std::size_t>(byte >> 4U)];
    out += kHex[static_cast<std::size_t>(byte & 0x0FU)];
  }
  return out;
}

bool process_alive(std::int64_t pid) noexcept {
  if (pid <= 0) {
    return false;
  }
  return ::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
}

// ---- LocalConnection --------------------------------------------------------

LocalConnection::LocalConnection(int fd, std::string leftover, std::shared_ptr<std::atomic<std::size_t>> open_count)
    : fd_(fd), leftover_(std::move(leftover)), open_count_(std::move(open_count)) {}

LocalConnection::~LocalConnection() {
  if (fd_ >= 0) {
    ::close(fd_);
  }
  if (open_count_) {
    open_count_->fetch_sub(1);
  }
}

std::optional<std::string> LocalConnection::read_chunk() {
  if (!leftover_.empty()) {
    return std::exchange(leftover_, {});
  }
  std::string buffer(kReadChunk, '\0');
  while (true) {
    const ssize_t n = ::read(fd_, buffer.data(), buffer.size());
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      return std::nullopt;
    }
    buffer.resize(static_cast<std::size_t>(n));
    return buffer;
  }
}

bool LocalConnection::write_all(std::string_view bytes) {
  while (!bytes.empty()) {
    const ssize_t n = send_bytes(fd_, bytes.data(), bytes.size());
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

void LocalConnection::shutdown() noexcept {
  ::shutdown(fd_, SHUT_RDWR);
}

// ---- LocalSocketListener ----------------------------------------------------

LocalSocketListener::LocalSocketListener() : open_count_(std::make_shared<std::atomic<std::size_t>>(0)) {}

LocalSocketListener::~LocalSocketListener() {
  stop();
}

diag::Status LocalSocketListener::start(ListenerOptions options, AcceptFn on_accept, RefuseFn on_refuse) {
  stop();
  options_ = std::move(options);
  on_accept_ = std::move(on_accept);
  on_refuse_ = std::move(on_refuse);
  if (options_.dir.empty()) {
    options_.dir = default_socket_dir();
  }
  if (options_.name.empty()) {
    options_.name = std::to_string(::getpid()) + ".sock";
  }
  Path dir = options_.dir;
  if ((dir / options_.name).string().size() > max_socket_path()) {
    dir = fallback_socket_dir();  // sun_path is short (104 bytes on macOS)
  }
  if (auto safe = prepare_private_dir(dir); !safe) {
    return safe;
  }
  path_ = dir / options_.name;
  const auto address = socket_address(path_);
  if (!address) {
    return unsafe_dir(dir, "gives a socket path longer than " + std::to_string(max_socket_path()) + " bytes");
  }
  listen_fd_ = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (listen_fd_ < 0) {
    return unsafe_dir(dir, std::string{"cannot hold a socket: "} + std::strerror(errno));
  }
  set_cloexec(listen_fd_);
  ::unlink(path_.c_str());  // a socket left by an earlier process with this pid
  // umask is per process, so the mode is set right after bind instead; the
  // directory (0700) keeps everyone else out meanwhile.
  if (::bind(listen_fd_, reinterpret_cast<const sockaddr*>(&*address), sizeof *address) != 0 ||
      ::chmod(path_.c_str(), 0600) != 0 || ::listen(listen_fd_, options_.backlog) != 0) {
    const int error = errno;
    stop();
    return unsafe_dir(dir, std::string{"cannot listen: "} + std::strerror(error));
  }
  if (::pipe(wake_) != 0) {
    stop();
    return unsafe_dir(dir, "cannot start the accept thread");
  }
  set_cloexec(wake_[0]);
  set_cloexec(wake_[1]);
  thread_ = std::thread([this] { accept_loop(); });
  return diag::Done{};
}

void LocalSocketListener::stop() {
  if (thread_.joinable()) {
    const char byte = 1;
    [[maybe_unused]] const ssize_t n = ::write(wake_[1], &byte, 1);
    thread_.join();
  }
  for (int* fd : {&listen_fd_, &wake_[0], &wake_[1]}) {
    if (*fd >= 0) {
      ::close(*fd);
      *fd = -1;
    }
  }
  if (!path_.empty()) {
    ::unlink(path_.c_str());
    path_.clear();
  }
}

void LocalSocketListener::accept_loop() {
  while (true) {
    std::array<pollfd, 2> fds{pollfd{listen_fd_, POLLIN, 0}, pollfd{wake_[0], POLLIN, 0}};
    if (::poll(fds.data(), 2, -1) < 0) {  // fds holds two entries
      if (errno == EINTR) {
        continue;
      }
      return;
    }
    if ((fds[1].revents & POLLIN) != 0) {
      return;
    }
    if ((fds[0].revents & POLLIN) == 0) {
      continue;
    }
    const int fd = ::accept(listen_fd_, nullptr, nullptr);
    if (fd >= 0) {
      set_cloexec(fd);
      no_sigpipe(fd);
      handle(fd);
    }
  }
}

void LocalSocketListener::refuse(int fd, std::string_view code, std::string text) {
  ::close(fd);  // nothing is written: no MCP message reaches a refused peer
  if (on_refuse_) {
    on_refuse_(diag::make(code, std::move(text)));
  }
}

void LocalSocketListener::handle(int fd) {
  const auto uid = peer_uid(fd);
  if (!uid || *uid != ::getuid()) {
    refuse(fd, codes::kEndpointPeer, "refused a connection from another user's process");
    return;
  }
  diag::Diagnostic refused;
  auto leftover = read_token_line(fd, refused);
  if (!leftover) {
    refuse(fd, refused.code, refused.text);
    return;
  }
  if (open_count_->load() >= options_.max_connections) {
    refuse(fd, codes::kEndpointConnections,
           "refused a connection: " + std::to_string(options_.max_connections) + " clients are attached");
    return;
  }
  open_count_->fetch_add(1);
  on_accept_(std::make_unique<LocalConnection>(fd, std::move(*leftover), open_count_));
}

// Reads the token line under the size cap and the timeout; the bytes after
// it, or nullopt with `refused` set.
std::optional<std::string> LocalSocketListener::read_token_line(int fd, diag::Diagnostic& refused) const {
  const auto deadline = std::chrono::steady_clock::now() + options_.token_timeout;
  std::string bytes;
  std::size_t newline = std::string::npos;
  while (newline == std::string::npos) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
    pollfd pfd{fd, POLLIN, 0};
    const int ready = left.count() > 0 ? ::poll(&pfd, 1, static_cast<int>(left.count())) : 0;
    std::array<char, 512> chunk{};
    const ssize_t n = ready > 0 ? ::read(fd, chunk.data(), chunk.size()) : -1;
    if (n <= 0 || bytes.size() + static_cast<std::size_t>(n) > options_.max_token_line + 1) {
      refused = diag::make(codes::kEndpointToken, n == 0 ? "the client closed before sending its token"
                                                         : "no token line within 5 s and 4 KiB");
      if (ready < 0 && errno == EINTR) {
        continue;
      }
      return std::nullopt;
    }
    bytes.append(chunk.data(), static_cast<std::size_t>(n));
    newline = bytes.find('\n');
  }
  const nlohmann::json line = nlohmann::json::parse(bytes.substr(0, newline), nullptr, false);
  const bool shaped = line.is_object() && line.size() == 1 && line.contains("hefesto_token") &&
                      line["hefesto_token"].is_string();
  if (newline > options_.max_token_line || !shaped ||
      !constant_time_equal(line["hefesto_token"].get<std::string>(), options_.token)) {
    refused = diag::make(codes::kEndpointToken, "refused a connection with a wrong token");
    return std::nullopt;
  }
  return bytes.substr(newline + 1);
}

// ---- descriptors --------------------------------------------------------------

std::string descriptor_json(const SocketDescriptor& d) {
  nlohmann::ordered_json j = nlohmann::ordered_json::object();
  j["pid"] = d.pid;
  j["socket"] = d.socket;
  j["project"] = d.project;
  j["token"] = d.token;
  j["started"] = d.started.empty() ? iso_now() : d.started;
  return j.dump();
}

std::optional<SocketDescriptor> parse_descriptor(std::string_view text) {
  if (text.size() > kMaxDescriptor) {
    return std::nullopt;
  }
  const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
  if (!j.is_object() || !j.contains("pid") || !j["pid"].is_number_integer()) {
    return std::nullopt;
  }
  SocketDescriptor d;
  d.pid = j["pid"].get<std::int64_t>();
  for (const auto& [key, member] : {std::pair{"socket", &d.socket}, std::pair{"project", &d.project},
                                    std::pair{"token", &d.token}, std::pair{"started", &d.started}}) {
    if (!j.contains(key) || !j[key].is_string()) {
      return std::nullopt;
    }
    *member = j[key].get<std::string>();
  }
  return d;
}

Path descriptor_path(const Path& dir, std::int64_t pid) {
  return dir / (std::to_string(pid) + ".json");
}

diag::Status write_descriptor(const Path& dir, const SocketDescriptor& d) {
  const Path target = descriptor_path(dir, d.pid);
  const Path temporary = dir / ("." + std::to_string(d.pid) + ".json.tmp");
  const int fd = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd < 0) {
    return unsafe_dir(dir, std::string{"cannot hold the descriptor: "} + std::strerror(errno));
  }
  const std::string text = descriptor_json(d) + "\n";
  const bool written = ::fchmod(fd, 0600) == 0 && ::write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
  ::close(fd);
  if (!written || ::rename(temporary.c_str(), target.c_str()) != 0) {
    ::unlink(temporary.c_str());
    return unsafe_dir(dir, "cannot hold the descriptor");
  }
  return diag::Done{};
}

std::vector<SocketDescriptor> list_descriptors(const Path& dir) {
  std::vector<SocketDescriptor> out;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
    const Path& file = entry.path();
    if (file.extension() != ".json" || file.filename().string().starts_with(".") || !entry.is_regular_file(ec)) {
      continue;
    }
    std::ifstream in{file, std::ios::binary};
    std::stringstream text;
    text << in.rdbuf();
    if (auto d = parse_descriptor(text.str()); d && file.stem() == std::to_string(d->pid)) {
      out.push_back(std::move(*d));
    }
  }
  std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.pid < b.pid; });
  return out;
}

std::size_t remove_stale_descriptors(const Path& dir) {
  std::size_t removed = 0;
  for (const SocketDescriptor& d : list_descriptors(dir)) {
    if (process_alive(d.pid)) {
      continue;
    }
    ::unlink(descriptor_path(dir, d.pid).c_str());
    // Only the stale session's own socket: a socket file named <pid>.sock.
    struct stat info {};
    const Path socket{d.socket};
    if (socket.filename() == std::to_string(d.pid) + ".sock" && ::lstat(socket.c_str(), &info) == 0 &&
        S_ISSOCK(info.st_mode) && info.st_uid == ::getuid()) {
      ::unlink(socket.c_str());
    }
    ++removed;
  }
  return removed;
}

}  // namespace hefesto::platform_posix
