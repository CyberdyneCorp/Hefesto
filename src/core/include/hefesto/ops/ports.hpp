// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Ports of the ops area (openspec/changes/m13-operations design D4): the
// platform services the core's operations code calls but cannot contain
// (signal handling, HTTPS, system probes, bundle swaps, Ed25519 and
// SHA-256). Platform implementations live in src/platform_ops/ (crash
// handler, probes, bundle installer), src/platform_net/ (uploads and
// downloads) and src/platform_crypto/ (hefesto/platform/signature.hpp,
// Q-TAPEOUT-154); scripted test doubles in tests/unit/ops/support/.
//
// Owner: SCAFFOLD.

#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops {

namespace update {
struct InstallPlan;
}

/// The process a crash report names (Q-TAPEOUT-128, -129).
enum class ProcessKind : std::uint8_t { desktop = 0, cli = 1, simd = 2 };

/// `hefesto`, `hefesto-cli` or `hefesto-simd`.
[[nodiscard]] std::string_view process_name(ProcessKind kind) noexcept;

/// Where the crash handler writes its raw record (design D6): the pending
/// folder `<app state>/CrashReports/pending/`, the record id (32 lower-case
/// hexadecimal digits; generated when empty) and this build's version,
/// stored in the record so the next launch symbolizes only frames of the
/// same build.
struct CrashConfig {
  platform::Path pending_dir;
  std::string report_id;
  std::string app_version;
};

/// The crash handler (platform: src/platform_ops/crash/).
class CrashSink {
 public:
  CrashSink() = default;
  CrashSink(const CrashSink&) = delete;
  CrashSink& operator=(const CrashSink&) = delete;
  virtual ~CrashSink() = default;

  virtual void install(ProcessKind kind, const CrashConfig& config) = 0;
  /// The GPU strings of the report (the desktop sets them after it created
  /// its Vulkan device).
  virtual void set_gpu(std::string_view device, std::string_view driver) = 0;
  /// One diagnostic code into the lock-free ring of the last 32 codes: the
  /// code's index in diag::code_table() and its severity only, never its text.
  virtual void note_code(std::uint32_t code_index, diag::Severity severity) noexcept = 0;
};

/// An HTTPS endpoint (Q-TAPEOUT-135).
struct Endpoint {
  std::string url;

  friend bool operator==(const Endpoint&, const Endpoint&) = default;
};

/// Cooperative cancellation of a transfer.
class CancelToken {
 public:
  void cancel() noexcept { cancelled_.store(true, std::memory_order_relaxed); }
  [[nodiscard]] bool cancelled() const noexcept { return cancelled_.load(std::memory_order_relaxed); }

 private:
  std::atomic<bool> cancelled_{false};
};

/// POSTs a body (crash reports, telemetry records; NET, R2).
class Uploader {
 public:
  Uploader() = default;
  Uploader(const Uploader&) = delete;
  Uploader& operator=(const Uploader&) = delete;
  virtual ~Uploader() = default;

  /// The HTTP status of the response.
  [[nodiscard]] virtual diag::Outcome<int> post(const Endpoint& endpoint, std::string_view content_type,
                                                std::span<const std::byte> body, const CancelToken& cancel) = 0;
};

/// GETs a body of at most `max_bytes` (the 64 KiB manifest cap, the signed
/// artifact size); a longer body is aborted (UPDATE, R2).
class Downloader {
 public:
  Downloader() = default;
  Downloader(const Downloader&) = delete;
  Downloader& operator=(const Downloader&) = delete;
  virtual ~Downloader() = default;

  [[nodiscard]] virtual diag::Outcome<std::vector<std::byte>> fetch(const Endpoint& endpoint, std::uint64_t max_bytes,
                                                                    const CancelToken& cancel) = 0;
};

/// The computer the app runs on (SYSREQ; the crash report's OS fields).
class SystemProbe {
 public:
  SystemProbe() = default;
  SystemProbe(const SystemProbe&) = delete;
  SystemProbe& operator=(const SystemProbe&) = delete;
  virtual ~SystemProbe() = default;

  [[nodiscard]] virtual std::string os_name() const = 0;     // "macOS", "Linux"
  [[nodiscard]] virtual std::string os_version() const = 0;  // "14.5", the kernel release on Linux
  [[nodiscard]] virtual std::string arch() const = 0;        // "arm64", "x86_64", "aarch64"
  [[nodiscard]] virtual std::optional<std::string> glibc_version() const = 0;
  [[nodiscard]] virtual std::uint64_t physical_memory() const = 0;
  /// Filled by the desktop after its Vulkan probe; nullopt in the CLI.
  [[nodiscard]] virtual std::optional<std::uint32_t> vulkan_api_version() const = 0;
};

/// Stages and swaps an application bundle (macOS, AppImage; UPDATE, R2).
class BundleInstaller {
 public:
  BundleInstaller() = default;
  BundleInstaller(const BundleInstaller&) = delete;
  BundleInstaller& operator=(const BundleInstaller&) = delete;
  virtual ~BundleInstaller() = default;

  [[nodiscard]] virtual diag::Status stage(const platform::Path& artifact, const update::InstallPlan& plan) = 0;
  [[nodiscard]] virtual diag::Status verify_code_signature(const platform::Path& bundle, std::string_view team_id) = 0;
  [[nodiscard]] virtual diag::Status schedule_swap_on_quit() = 0;
};

/// The Ed25519 and SHA-256 service of hefesto/platform/signature.hpp
/// (design D4, Q-TAPEOUT-154) as function pointers, so the core links no
/// crypto library: src/platform_ops installs the platform functions at
/// startup (install_crypto_port), test doubles replace them in tests. With
/// no service installed, verification is unavailable and every update
/// manifest is refused (OPS-UPDATE-012).
struct CryptoPort {
  using VerifyEd25519 = bool (*)(std::span<const std::uint8_t, 32> public_key, std::span<const std::uint8_t> message,
                                 std::span<const std::uint8_t, 64> signature) noexcept;
  using Sha256 = std::array<std::uint8_t, 32> (*)(std::span<const std::uint8_t> data) noexcept;

  VerifyEd25519 verify_ed25519 = nullptr;
  Sha256 sha256 = nullptr;

  [[nodiscard]] bool available() const noexcept { return verify_ed25519 != nullptr && sha256 != nullptr; }
};

/// The process's crypto service (empty until one is installed).
[[nodiscard]] CryptoPort crypto_port() noexcept;
void set_crypto_port(CryptoPort port) noexcept;

/// The process's system probe (nullptr until src/platform_ops installs one;
/// the probe must outlive every use, e.g. a function-local static).
[[nodiscard]] const SystemProbe* system_probe() noexcept;
void set_system_probe(const SystemProbe* probe) noexcept;

/// Re-reads the loaded-module table of this process's crash record, so
/// frames in modules loaded after startup (the Vulkan ICD and GPU driver)
/// are named. src/platform_ops installs platform_ops::refresh_modules; the
/// desktop calls refresh_crash_modules() once its Vulkan device exists. A
/// no-op until a function is installed.
using RefreshModules = void (*)() noexcept;
void set_module_refresh(RefreshModules refresh) noexcept;
void refresh_crash_modules() noexcept;

}  // namespace hefesto::ops
