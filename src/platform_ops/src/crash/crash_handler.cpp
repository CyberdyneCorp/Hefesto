// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The async-signal-safe crash handler (design D2, D6; Q-TAPEOUT-129). Inside
// the handler only these run: atomics, memcpy into the preallocated record,
// clock_gettime, getrusage, backtrace (primed at install so it does not
// load libgcc lazily), pwrite, sigaction and raise. Everything the record
// can hold is integers and fixed tables captured before the crash.
//
// Owner: CRASH.

#include "hefesto/platform_ops/crash_handler.hpp"

#include <array>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <random>
#include <string>

#include <execinfo.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <unistd.h>

#include "hefesto/diag/codes.hpp"
#include "hefesto/ops/crash/raw_record.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "modules.hpp"

namespace hefesto::platform_ops {

namespace {

using ops::crash::CrashKind;
using ops::crash::RawRecord;

constexpr std::array<int, 6> kSignals = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};
constexpr std::size_t kAltStackSize = 64 * 1024;

RawRecord g_record{};
std::array<struct sigaction, kSignals.size()> g_previous{};
alignas(16) std::array<char, kAltStackSize> g_alt_stack{};
std::atomic<bool> g_installed{false};
std::atomic<bool> g_in_handler{false};
std::atomic<bool> g_record_written{false};
std::atomic<bool> g_uncaught_exception{false};
std::atomic<std::uint32_t> g_ring_next{0};
std::array<std::atomic<std::uint64_t>, ops::crash::kMaxCodes> g_ring{};
int g_fd = -1;
std::int64_t g_start_ms = 0;
std::terminate_handler g_previous_terminate = nullptr;
std::string g_path;
std::string g_id;

std::int64_t now_ms(clockid_t clock) noexcept {
  timespec ts{};
  clock_gettime(clock, &ts);
  return std::int64_t{ts.tv_sec} * 1000 + ts.tv_nsec / 1000000;
}

CrashKind kind_of(int sig) noexcept {
  switch (sig) {
    case SIGSEGV:
      return CrashKind::segv;
    case SIGBUS:
      return CrashKind::bus;
    case SIGILL:
      return CrashKind::ill;
    case SIGFPE:
      return CrashKind::fpe;
    case SIGTRAP:
      return CrashKind::trap;
    default:
      return CrashKind::abrt;
  }
}

std::uint64_t peak_rss_bytes() noexcept {
  rusage usage{};
  if (getrusage(RUSAGE_SELF, &usage) != 0) {
    return 0;
  }
#if defined(__APPLE__)
  return static_cast<std::uint64_t>(usage.ru_maxrss);  // bytes on macOS
#else
  return static_cast<std::uint64_t>(usage.ru_maxrss) * 1024U;  // KiB on Linux
#endif
}

void copy_codes(ops::crash::RawBody& body) noexcept {
  const std::uint32_t next = g_ring_next.load(std::memory_order_relaxed);
  const std::uint32_t count = next < ops::crash::kMaxCodes ? next : static_cast<std::uint32_t>(ops::crash::kMaxCodes);
  for (std::uint32_t i = 0; i < count; ++i) {
    // Oldest first.
    const std::uint32_t slot = (next - count + i) % ops::crash::kMaxCodes;
    const std::uint64_t packed = g_ring[slot].load(std::memory_order_relaxed);
    body.codes[i].code_index = static_cast<std::uint32_t>(packed >> 8U);
    body.codes[i].severity = static_cast<std::uint8_t>(packed & 0xFFU);
  }
  body.header.code_count = count;
}

void write_record(int sig) noexcept {
  ops::crash::RawBody& body = g_record.body;
  const bool exception = sig == SIGABRT && g_uncaught_exception.load(std::memory_order_relaxed);
  body.header.kind = static_cast<std::int32_t>(exception ? CrashKind::exception : kind_of(sig));
  body.header.time_unix = now_ms(CLOCK_REALTIME) / 1000;
  const std::int64_t uptime = now_ms(CLOCK_MONOTONIC) - g_start_ms;
  body.header.uptime_ms = uptime > 0 ? static_cast<std::uint64_t>(uptime) : 0;
  body.header.peak_rss_bytes = peak_rss_bytes();
  std::array<void*, ops::crash::kMaxFrames> frames{};
  const int n = backtrace(frames.data(), static_cast<int>(frames.size()));
  body.header.frame_count = n > 0 ? static_cast<std::uint32_t>(n) : 0;
  for (std::uint32_t i = 0; i < body.header.frame_count; ++i) {
    body.frames[i] = reinterpret_cast<std::uint64_t>(frames[i]);
  }
  copy_codes(body);
  if (g_fd >= 0) {
    // A failed write leaves an empty record; nothing else is safe here. The
    // result is tested because glibc's warn_unused_result ignores a (void) cast.
    if (pwrite(g_fd, &g_record, sizeof g_record, 0) < 0) {
      return;
    }
  }
}

void restore_previous() noexcept {
  for (std::size_t i = 0; i < kSignals.size(); ++i) {
    sigaction(kSignals[i], &g_previous[i], nullptr);
  }
}

/// A second thread crashing while the first writes the record waits (at
/// most about 2 s) before handing its signal on, so the default action does
/// not end the process in the middle of the first thread's pwrite.
void wait_for_record() noexcept {
  const timespec step{0, 10 * 1000 * 1000};
  for (int i = 0; i < 200 && !g_record_written.load(std::memory_order_acquire); ++i) {
    nanosleep(&step, nullptr);
  }
}

void on_signal(int sig, siginfo_t* /*info*/, void* /*context*/) {
  const int saved_errno = errno;
  if (!g_in_handler.exchange(true)) {
    write_record(sig);
    g_record_written.store(true, std::memory_order_release);
  } else {
    wait_for_record();
  }
  // Hand the signal on: the previous handler (the OS crash reporter, a
  // chained handler) or the default action, so the process dies with it.
  restore_previous();
  raise(sig);
  errno = saved_errno;
}

[[noreturn]] void on_terminate() {
  g_uncaught_exception.store(true, std::memory_order_relaxed);
  if (g_previous_terminate != nullptr) {
    g_previous_terminate();  // prints the exception and aborts
  }
  std::abort();
}

std::string random_id() {
  static constexpr std::string_view kHex = "0123456789abcdef";
  std::random_device rd;
  std::string id;
  for (int i = 0; i < 32; ++i) {
    id.push_back(kHex[rd() & 0xFU]);
  }
  return id;
}

void prepare_record(ProcessKind kind, const CrashConfig& config) {
  g_record = ops::crash::empty_record();
  auto& header = g_record.body.header;
  header.process = static_cast<std::uint8_t>(kind);
  std::strncpy(header.app_version.data(), config.app_version.c_str(), header.app_version.size() - 1);
  header.code_table_size = static_cast<std::uint32_t>(diag::code_table().size());
  header.module_count = static_cast<std::uint32_t>(detail::capture_modules(g_record.body.modules));
  std::array<void*, 4> prime{};
  (void)backtrace(prime.data(), static_cast<int>(prime.size()));  // loads the unwinder now, not in the handler
  g_start_ms = now_ms(CLOCK_MONOTONIC);
}

void install_signals() noexcept {
  stack_t stack{};
  stack.ss_sp = g_alt_stack.data();
  stack.ss_size = g_alt_stack.size();
  stack.ss_flags = 0;
  (void)sigaltstack(&stack, nullptr);
  struct sigaction action {};
  action.sa_sigaction = &on_signal;
  action.sa_flags = static_cast<int>(SA_SIGINFO | SA_ONSTACK | SA_RESETHAND);  // unsigned on glibc
  sigemptyset(&action.sa_mask);
  for (std::size_t i = 0; i < kSignals.size(); ++i) {
    sigaction(kSignals[i], &action, &g_previous[i]);
  }
  g_previous_terminate = std::set_terminate(&on_terminate);
}

/// A diagnostic sink that feeds codes, never texts, into the ring.
class CodeSink final : public diag::DiagnosticSink {
 public:
  void emit(const diag::Diagnostic& diagnostic) override {
    if (const auto index = ops::crash::code_index(diagnostic.code)) {
      note_code(*index, diagnostic.severity);
    }
  }
};

// The record stays open for the life of the process. It is moved above the
// descriptors Magic's `*files` reports (0-19; golden UI-G-081) and those
// scripts usually see, so the handler changes no visible descriptor number.
constexpr int kFirstRecordFd = 256;

int high_descriptor(int fd) noexcept {
  if (fd < 0 || fd >= kFirstRecordFd) {
    return fd;
  }
  const int high = fcntl(fd, F_DUPFD_CLOEXEC, kFirstRecordFd);
  if (high < 0) {
    return fd;  // a low descriptor still works; only *files would show it
  }
  close(fd);
  return high;
}

}  // namespace

void install_crash_handler(ProcessKind kind, const CrashConfig& config) noexcept {
  if (g_installed.exchange(true)) {
    return;
  }
  try {
    std::error_code ec;
    std::filesystem::create_directories(config.pending_dir, ec);
    g_id = config.report_id.empty() ? random_id() : config.report_id;
    g_path = (config.pending_dir / (g_id + ".raw")).string();
    g_fd = high_descriptor(open(g_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600));
    if (g_fd < 0) {
      g_installed.store(false);
      g_id.clear();
      return;
    }
    // Held until the process ends (the kernel drops it then): another
    // launch's Store skips a locked record however old it is.
    (void)flock(g_fd, LOCK_EX | LOCK_NB);
    prepare_record(kind, config);
    install_signals();
  } catch (...) {
    g_installed.store(false);
  }
}

void uninstall_crash_handler() noexcept {
  if (!g_installed.exchange(false)) {
    return;
  }
  restore_previous();
  std::set_terminate(g_previous_terminate);
  if (g_fd >= 0) {
    close(g_fd);
    g_fd = -1;
    unlink(g_path.c_str());
  }
}

bool record_in_use(const platform::Path& path) noexcept {
  const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0) {
    return false;
  }
  const bool held = flock(fd, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK;
  close(fd);  // also drops the lock this call may have taken
  return held;
}

std::string current_report_id() {
  return g_installed.load() ? g_id : std::string{};
}

void note_code(std::uint32_t code_index, diag::Severity severity) noexcept {
  const std::uint32_t slot = g_ring_next.fetch_add(1, std::memory_order_relaxed) % ops::crash::kMaxCodes;
  g_ring[slot].store((static_cast<std::uint64_t>(code_index) << 8U) | static_cast<std::uint64_t>(severity),
                     std::memory_order_relaxed);
}

void refresh_modules() noexcept {
  if (!g_installed.load() || g_in_handler.load()) {
    return;
  }
  // A crash during the refresh records no modules rather than a half-written table.
  auto& header = g_record.body.header;
  header.module_count = 0;
  std::atomic_signal_fence(std::memory_order_seq_cst);
  const auto count = static_cast<std::uint32_t>(detail::capture_modules(g_record.body.modules));
  std::atomic_signal_fence(std::memory_order_seq_cst);
  header.module_count = count;
}

diag::DiagnosticSink& crash_code_sink() noexcept {
  static CodeSink sink;
  return sink;
}

}  // namespace hefesto::platform_ops
