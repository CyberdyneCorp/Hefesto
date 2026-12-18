// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Crash breadcrumbs (capability plugin-api, Requirements "Fault handling" and
// "Fault counter and breadcrumbs"; Q-PLUGIN-2, Q-PLUGIN-21; openspec/changes/
// m13-plugins design D15).
//
// Before each native plugin callback the host writes the plugin id, version,
// callback kind and a sequence number into a 4 KiB byte span and marks the
// record open; after the callback it marks it closed; a clean exit marks the
// span `clean`. A session starts in memory; the host maps the file when the
// first native plugin loads (plugin::Services::breadcrumbs;
// src/cli/plugin_breadcrumb_posix.cpp maps `<app state>/plugins/breadcrumb`
// for hefesto-cli and the desktop; iPadOS and the tests stay in
// MemoryBreadcrumbStore) and the writer moves there (Breadcrumb::rebind), so
// a record survives a crash and a session without native plugins holds no
// file. The core never maps files.
//
// Layout (little-endian; Q-PLUGIN-53): a 256-byte header ("HFBC", layout 1,
// the clean byte) and 15 record slots of 256 bytes. Callbacks run on several
// threads (the command thread and the task workers), so each open callback
// claims a free slot and releases it when it closes; a callback that finds no
// free slot writes no record. At launch the open record with the highest
// sequence is the one the previous session ended in.
//
// Writes are plain stores into the mapping (no system call), at most 50 ns per
// callback (design D23; bench/plugin/breadcrumb_write.cpp).
//
// Owner: FAULT.

#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::plugin {

/// The span is exactly this size.
inline constexpr std::size_t kBreadcrumbBytes = 4096;

/// Where the breadcrumb lives (design D15): a 4 KiB span mapped once for the
/// whole process. Its initial content is what the previous session left.
class BreadcrumbStore {
 public:
  BreadcrumbStore() = default;
  BreadcrumbStore(const BreadcrumbStore&) = delete;
  BreadcrumbStore& operator=(const BreadcrumbStore&) = delete;
  virtual ~BreadcrumbStore() = default;

  /// The kBreadcrumbBytes bytes; stable for the store's lifetime.
  [[nodiscard]] virtual std::span<std::byte> bytes() noexcept = 0;
};

/// A store in process memory (iPadOS, tests, and the fallback when the file
/// cannot be mapped): it does not survive a crash.
class MemoryBreadcrumbStore final : public BreadcrumbStore {
 public:
  [[nodiscard]] std::span<std::byte> bytes() noexcept override { return bytes_; }

 private:
  std::array<std::byte, kBreadcrumbBytes> bytes_{};
};

}  // namespace hefesto::plugin

namespace hefesto::plugin::fault {

/// The kinds of plugin callback, as recorded.
enum class CallbackKind : std::uint8_t { init, shutdown, command, importer, exporter, task, panel, overlay, check, script };

[[nodiscard]] std::string_view callback_kind_name(CallbackKind kind) noexcept;

/// An open record: the previous session ended during this call.
struct BreadcrumbRecord {
  std::string id;       // "org.example.viafix"
  std::string version;  // "1.2.0"
  std::string kind;     // callback_kind_name ("command")
  std::uint64_t sequence = 0;

  friend bool operator==(const BreadcrumbRecord&, const BreadcrumbRecord&) = default;
};

/// Record sizes (longer ids or versions are cut; manifests are shorter).
inline constexpr std::size_t kBreadcrumbHeaderBytes = 256;
inline constexpr std::size_t kBreadcrumbSlotBytes = 256;
inline constexpr std::size_t kBreadcrumbSlots = (kBreadcrumbBytes - kBreadcrumbHeaderBytes) / kBreadcrumbSlotBytes;
inline constexpr std::size_t kBreadcrumbIdBytes = 128;
inline constexpr std::size_t kBreadcrumbVersionBytes = 64;

/// The writer over a store's span (one per session; design D15).
class Breadcrumb {
 public:
  /// Writes into `span` (kBreadcrumbBytes); the caller keeps the store alive.
  explicit Breadcrumb(std::span<std::byte> span) noexcept;
  Breadcrumb(const Breadcrumb&) = delete;
  Breadcrumb& operator=(const Breadcrumb&) = delete;

  /// Starts this session: header written, `clean` cleared, every slot closed.
  /// Read the previous session (read_open) before calling it.
  void start_session() noexcept;
  /// Moves the writer to `span` (kBreadcrumbBytes, outliving the writer) and
  /// starts the session there; later records go to `span`. A callback open
  /// at the time closes its slot in `span` (already closed there). The old
  /// span must stay alive: a callback may still be writing its record.
  void rebind(std::span<std::byte> span) noexcept;
  /// A clean exit: marks the span `clean`.
  void mark_clean() noexcept;

  /// The slot an open record uses; kNone when none was free.
  using Ticket = std::uint32_t;
  static constexpr Ticket kNone = 0xFFFFFFFFu;

  /// Opens a record before a callback (any thread).
  [[nodiscard]] Ticket open(std::string_view id, std::string_view version, CallbackKind kind) noexcept;
  /// Closes the record after the callback.
  void close(Ticket ticket) noexcept;

  /// The open record with the highest sequence when the span is not
  /// `clean`; nullopt for a clean, empty or unrecognized span.
  [[nodiscard]] static std::optional<BreadcrumbRecord> read_open(std::span<const std::byte> span);

 private:
  [[nodiscard]] std::span<std::byte> span() const noexcept;

  std::atomic<std::byte*> base_;  // kBreadcrumbBytes; null: too small a span, nothing is written
  std::atomic<std::uint32_t> claimed_{0};  // one bit per slot (in memory only)
  std::atomic<std::uint64_t> sequence_{0};
};

/// Reads the previous session's open record from `store` (call once at
/// startup, before Breadcrumb::start_session) and keeps it for
/// last_breadcrumb().
[[nodiscard]] std::optional<BreadcrumbRecord> check_previous_session(BreadcrumbStore& store);

/// The warning a host shows for an open record (PLUGIN-FAULT-002): names the
/// plugin, its version and the callback, and how to start without it.
[[nodiscard]] hefesto::diag::Diagnostic previous_session_warning(const BreadcrumbRecord& record);

}  // namespace hefesto::plugin::fault

namespace hefesto::plugin {

/// The record check_previous_session() found in this process: the seam the
/// crash reporter of m13-operations reads (design D15; the plugin area writes
/// no crash report). nullopt when the previous session ended cleanly.
[[nodiscard]] std::optional<fault::BreadcrumbRecord> last_breadcrumb();

}  // namespace hefesto::plugin
