// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: PLATFORM.

#include "worker_host_posix.hpp"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
// Linux packages build against glibc 2.28 (Q-TAPEOUT-140), whose headers lack
// posix_spawn_file_actions_addchdir_np (glibc 2.29). It is declared weak there
// and checked before use, so a host without it reports ENOSYS instead of
// crashing.
#if defined(__GLIBC__)
#if !__GLIBC_PREREQ(2, 29)
extern "C" int posix_spawn_file_actions_addchdir_np(posix_spawn_file_actions_t*, const char*) __attribute__((weak));
#endif
#endif
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "hefesto/diag/codes.hpp"
#include "hefesto/platform_posix/executable.hpp"

namespace hefesto::cli {

std::string resolve_worker_program(const std::string& program, const std::string& exe_dir,
                                   const std::function<bool(const std::string&)>& exists) {
  if (program.find('/') != std::string::npos || exe_dir.empty()) {
    return program;
  }
  const std::filesystem::path dir{exe_dir};
  const std::string beside = (dir / program).string();
  if (exists(beside)) {
    return beside;
  }
  // The build tree puts hefesto-simd in src/simd and hefesto-cli in src/cli
  // (m9-lvs-simulation task 14.1, round-4 open item (2)).
  const std::string sibling = (dir.parent_path() / "simd" / program).string();
  return exists(sibling) ? sibling : beside;
}

namespace {

// posix_spawn_file_actions_addchdir_np, or ENOSYS where the C library lacks it.
int add_spawn_chdir(posix_spawn_file_actions_t* actions, const char* dir) {
#if defined(__GLIBC__)
#if !__GLIBC_PREREQ(2, 29)
  if (&::posix_spawn_file_actions_addchdir_np == nullptr) {
    return ENOSYS;
  }
#endif
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
  return ::posix_spawn_file_actions_addchdir_np(actions, dir);
#pragma GCC diagnostic pop
}

using platform::WorkerChannel;
using platform::WorkerExit;
using platform::WorkerSpec;

constexpr std::size_t kLengthBytes = 4;

void close_fd(int& fd) noexcept {
  if (fd >= 0) {
    ::close(fd);
    fd = -1;
  }
}

// A pipe whose ends are close-on-exec; posix_spawn's dup2 onto 0 and 1
// clears the flag in the child.
bool make_pipe(std::array<int, 2>& fds) {
#if defined(__linux__)
  return ::pipe2(fds.data(), O_CLOEXEC) == 0;
#else
  if (::pipe(fds.data()) != 0) {
    return false;
  }
  for (const int fd : fds) {
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
  }
  return true;
#endif
}

}  // namespace

int widen_pipe(int fd) noexcept {
#if defined(F_SETPIPE_SZ)
  const int size = ::fcntl(fd, F_SETPIPE_SZ, kWorkerPipeBytes);
  return size > 0 ? size : 0;
#else
  (void)fd;
  return 0;
#endif
}

namespace {

// Reads exactly `size` bytes; false on end of file or error.
bool read_exact(int fd, std::byte* data, std::size_t size) {
  while (size > 0) {
    const ssize_t n = ::read(fd, data, size);
    if (n > 0) {
      data += n;
      size -= static_cast<std::size_t>(n);
    } else if (n == 0 || errno != EINTR) {
      return false;
    }
  }
  return true;
}

bool write_all(int fd, const std::byte* data, std::size_t size) {
  while (size > 0) {
    const ssize_t n = ::write(fd, data, size);
    if (n > 0) {
      data += n;
      size -= static_cast<std::size_t>(n);
    } else if (n < 0 && errno != EINTR) {
      return false;
    }
  }
  return true;
}

WorkerExit exit_of(int status) {
  WorkerExit exit;
  if (WIFEXITED(status)) {
    exit.status = WEXITSTATUS(status);
  } else if (WIFSIGNALED(status)) {
    exit.signal = WTERMSIG(status);
  }
  return exit;
}

}  // namespace

FrameReader::FrameReader(int fd, std::uint32_t max_frame, std::size_t capacity)
    : fd_(fd),
      max_frame_(max_frame),
      capacity_(std::max(capacity, kLengthBytes)),
      buffer_(std::make_unique_for_overwrite<std::byte[]>(capacity_)) {}

// At least `need` (<= capacity_) unread bytes in the buffer, moving the
// unread ones to its front first when `need` would not fit after them;
// false at the end of the stream.
bool FrameReader::fill(std::size_t need) {
  if (end_ - begin_ >= need) {
    return true;
  }
  if (capacity_ - begin_ < need) {
    std::memmove(buffer_.get(), buffer_.get() + begin_, end_ - begin_);
    end_ -= begin_;
    begin_ = 0;
  }
  while (end_ - begin_ < need) {
    const ssize_t n = ::read(fd_, buffer_.get() + end_, capacity_ - end_);
    if (n > 0) {
      end_ += static_cast<std::size_t>(n);
    } else if (n == 0 || errno != EINTR) {
      return false;
    }
  }
  return true;
}

FrameReader::Result FrameReader::next(std::span<const std::byte>& frame) {
  if (!fill(kLengthBytes)) {
    return Result::end;
  }
  std::uint32_t size = 0;
  for (std::size_t i = 0; i < kLengthBytes; ++i) {
    size |= static_cast<std::uint32_t>(buffer_[begin_ + i]) << (8U * i);
  }
  begin_ += kLengthBytes;
  if (size == 0 || size > max_frame_) {
    error_ = size == 0 ? std::string{"empty frame"}
                       : "oversize frame of " + std::to_string(size) + " bytes (limit " + std::to_string(max_frame_) +
                             ")";
    return Result::error;
  }
  if (size > capacity_) {
    // Larger than the buffer: what is buffered of it, then the rest read straight into its own storage.
    large_ = std::make_unique_for_overwrite<std::byte[]>(size);
    const std::size_t buffered = end_ - begin_;
    std::memcpy(large_.get(), buffer_.get() + begin_, buffered);
    begin_ = end_ = 0;
    if (!read_exact(fd_, large_.get() + buffered, size - buffered)) {
      return Result::end;
    }
    frame = std::span<const std::byte>{large_.get(), size};
    return Result::frame;
  }
  if (!fill(size)) {
    return Result::end;
  }
  frame = std::span<const std::byte>{buffer_.get() + begin_, size};
  begin_ += size;
  return Result::frame;
}

namespace {

class PosixWorkerChannel final : public WorkerChannel {
 public:
  PosixWorkerChannel(pid_t pid, int to_worker, int from_worker, std::uint32_t max_frame)
      : pid_(pid), to_worker_(to_worker), from_worker_(from_worker), max_frame_(max_frame) {
    reader_ = std::thread([this] { read_loop(); });
  }

  PosixWorkerChannel(const PosixWorkerChannel&) = delete;
  PosixWorkerChannel& operator=(const PosixWorkerChannel&) = delete;

  ~PosixWorkerChannel() override {
    terminate();
    {
      std::lock_guard lock{mutex_};
      stopping_ = true;
    }
    ready_.notify_all();
    if (reader_.get_id() == std::this_thread::get_id()) {
      reader_.detach();  // destroyed from a callback against the contract: do not deadlock
    } else if (reader_.joinable()) {
      reader_.join();
    }
    close_fd(to_worker_);
    close_fd(from_worker_);
  }

  diag::Status send(std::span<const std::byte> frame) override {
    if (frame.empty() || frame.size() > max_frame_) {
      return diag::make(diag::codes::kPlatformWorkerFrame,
                        "worker frame of " + std::to_string(frame.size()) + " bytes not sent (limit " +
                            std::to_string(max_frame_) + ")");
    }
    std::lock_guard lock{send_mutex_};
    if (closed_.load()) {
      return closed_error();
    }
    std::array<std::byte, kLengthBytes> prefix{};
    const auto size = static_cast<std::uint32_t>(frame.size());
    for (std::size_t i = 0; i < kLengthBytes; ++i) {
      prefix[i] = static_cast<std::byte>((size >> (8U * i)) & 0xFFU);
    }
    if (!write_all(to_worker_, prefix.data(), prefix.size()) || !write_all(to_worker_, frame.data(), frame.size())) {
      closed_.store(true);
      return closed_error();
    }
    return diag::Done{};
  }

  void on_frame(FrameHandler handler) override {
    {
      std::lock_guard lock{mutex_};
      frame_handler_ = std::move(handler);
    }
    ready_.notify_all();
  }

  void on_exit(ExitHandler handler) override {
    {
      std::lock_guard lock{mutex_};
      exit_handler_ = std::move(handler);
    }
    ready_.notify_all();
  }

  void terminate() override {
    closed_.store(true);
    std::lock_guard lock{mutex_};
    if (!reaped_) {
      ::kill(pid_, SIGKILL);
    }
  }

  [[nodiscard]] std::int64_t process_id() const noexcept override { return pid_; }

 private:
  static diag::Diagnostic closed_error() {
    return diag::make(diag::codes::kPlatformWorkerClosed, "the worker channel is closed; the frame was not sent");
  }

  // Waits until `handler` is set or the channel is being destroyed; returns
  // a copy (empty when stopping).
  template <typename Handler>
  Handler wait_for(const Handler& handler) {
    std::unique_lock lock{mutex_};
    ready_.wait(lock, [&] { return static_cast<bool>(handler) || stopping_; });
    return stopping_ ? Handler{} : handler;
  }

  void read_loop() {
    FrameReader reader{from_worker_, max_frame_};
    std::span<const std::byte> frame;
    FrameReader::Result result = FrameReader::Result::end;
    while ((result = reader.next(frame)) == FrameReader::Result::frame) {
      if (const FrameHandler handler = wait_for(frame_handler_)) {
        handler(frame);
      }
    }
    closed_.store(true);
    if (result == FrameReader::Result::error) {
      frame_error_ = reader.error();
      terminate();
    }
    WorkerExit exit = reap();
    exit.frame_error = !frame_error_.empty();
    exit.detail = frame_error_;
    if (const ExitHandler handler = wait_for(exit_handler_)) {
      handler(exit);
    }
  }

  // Waits for the worker to end without reaping it, so terminate() never
  // signals a recycled process id, then reaps it under the lock.
  WorkerExit reap() {
    siginfo_t info{};
    while (::waitid(P_PID, static_cast<id_t>(pid_), &info, WEXITED | WNOWAIT) < 0 && errno == EINTR) {
    }
    std::lock_guard lock{mutex_};
    int status = 0;
    while (::waitpid(pid_, &status, 0) < 0 && errno == EINTR) {
    }
    reaped_ = true;
    return exit_of(status);
  }

  pid_t pid_;
  int to_worker_;
  int from_worker_;
  std::uint32_t max_frame_;
  std::atomic<bool> closed_{false};
  std::mutex send_mutex_;
  std::mutex mutex_;  // guards the handlers, stopping_ and reaped_
  std::condition_variable ready_;
  FrameHandler frame_handler_;
  ExitHandler exit_handler_;
  bool stopping_ = false;
  bool reaped_ = false;
  std::string frame_error_;  // reader thread only
  std::thread reader_;
};

std::string resolve_program(const std::string& program) {
  const platform::Path dir = platform_posix::executable_dir();
  return resolve_worker_program(program, dir.string(),
                                [](const std::string& path) { return ::access(path.c_str(), X_OK) == 0; });
}

std::vector<std::string> worker_arguments(const WorkerSpec& spec, const std::string& program) {
  std::vector<std::string> argv{program};
  argv.insert(argv.end(), spec.args.begin(), spec.args.end());
  if (!spec.job_dir.empty()) {
    argv.push_back("--job-dir=" + spec.job_dir);
  }
  for (const std::string& root : spec.readonly_roots) {
    argv.push_back("--readonly-root=" + root);
  }
  return argv;
}

std::vector<char*> pointers(std::vector<std::string>& strings) {
  std::vector<char*> result;
  result.reserve(strings.size() + 1);
  for (std::string& s : strings) {
    result.push_back(s.data());
  }
  result.push_back(nullptr);
  return result;
}

class SpawnSetup {
 public:
  SpawnSetup() {
    ::posix_spawn_file_actions_init(&actions_);
    ::posix_spawnattr_init(&attr_);
  }
  SpawnSetup(const SpawnSetup&) = delete;
  SpawnSetup& operator=(const SpawnSetup&) = delete;
  ~SpawnSetup() {
    ::posix_spawn_file_actions_destroy(&actions_);
    ::posix_spawnattr_destroy(&attr_);
  }

  // Returns 0, or the errno of a job folder the spawn cannot change to.
  [[nodiscard]] int configure(int child_stdin, int child_stdout, const std::string& job_dir) {
    ::posix_spawn_file_actions_adddup2(&actions_, child_stdin, STDIN_FILENO);
    ::posix_spawn_file_actions_adddup2(&actions_, child_stdout, STDOUT_FILENO);
    short flags = POSIX_SPAWN_SETSIGDEF;
#if defined(__APPLE__)
    // Every other descriptor is closed in the worker, whoever opened it.
    flags = static_cast<short>(flags | POSIX_SPAWN_CLOEXEC_DEFAULT);
    ::posix_spawn_file_actions_addinherit_np(&actions_, STDERR_FILENO);
#elif defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
    ::posix_spawn_file_actions_addclosefrom_np(&actions_, STDERR_FILENO + 1);
#endif
    ::posix_spawnattr_setflags(&attr_, flags);
    sigset_t defaults;
    sigemptyset(&defaults);
    sigaddset(&defaults, SIGPIPE);
    ::posix_spawnattr_setsigdefault(&attr_, &defaults);
    return job_dir.empty() ? 0 : add_spawn_chdir(&actions_, job_dir.c_str());
  }

  [[nodiscard]] const posix_spawn_file_actions_t* actions() const noexcept { return &actions_; }
  [[nodiscard]] const posix_spawnattr_t* attr() const noexcept { return &attr_; }

 private:
  posix_spawn_file_actions_t actions_{};
  posix_spawnattr_t attr_{};
};

std::mutex& spawn_mutex() {
  static std::mutex mutex;
  return mutex;
}

diag::Diagnostic start_error(const std::string& program, std::string_view what, int error) {
  return diag::make(diag::codes::kPlatformProcess,
                    "cannot " + std::string{what} + " worker '" + program + "': " + std::strerror(error));
}

}  // namespace

PosixWorkerHost::PosixWorkerHost() {
  std::signal(SIGPIPE, SIG_IGN);
}

diag::Outcome<std::unique_ptr<WorkerChannel>> PosixWorkerHost::start(const WorkerSpec& spec) {
  const std::string program = resolve_program(spec.program);
  std::vector<std::string> args = worker_arguments(spec, program);
  std::vector<std::string> env;
  for (const auto& [name, value] : spec.env) {
    env.push_back(name + "=" + value);
  }
  std::vector<char*> argv = pointers(args);
  std::vector<char*> envp = pointers(env);

  std::lock_guard lock{spawn_mutex()};
  std::array<int, 2> in{-1, -1};
  std::array<int, 2> out{-1, -1};
  if (!make_pipe(in) || !make_pipe(out)) {
    const int error = errno;
    for (int& fd : in) {
      close_fd(fd);
    }
    for (int& fd : out) {
      close_fd(fd);
    }
    return start_error(program, "create pipes for", error);
  }
  (void)widen_pipe(out[0]);  // the worker's frames, results included
  SpawnSetup setup;
  if (const int chdir_error = setup.configure(in[0], out[1], spec.job_dir); chdir_error != 0) {
    for (int& fd : in) {
      close_fd(fd);
    }
    for (int& fd : out) {
      close_fd(fd);
    }
    return start_error(program, "set the job folder of", chdir_error);
  }
  pid_t pid = 0;
  const int rc = ::posix_spawn(&pid, program.c_str(), setup.actions(), setup.attr(), argv.data(), envp.data());
  close_fd(in[0]);
  close_fd(out[1]);
  if (rc != 0) {
    close_fd(in[1]);
    close_fd(out[0]);
    return start_error(program, "start", rc);
  }
  return std::unique_ptr<WorkerChannel>{std::make_unique<PosixWorkerChannel>(pid, in[1], out[0], spec.max_frame_bytes)};
}

}  // namespace hefesto::cli
