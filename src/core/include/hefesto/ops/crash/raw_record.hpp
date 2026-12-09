// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The crash raw record (capability hefesto-product-operations "Crash report
// storage and preview", "Operations input limits"; openspec/changes/
// m13-operations design D2, D6, Q-TAPEOUT-129, -153): a fixed 16 KiB POD
// that the signal handler fills with integers and fixed tables only and
// writes with one write() call. It can hold nothing but what the handler
// may read (design D2): the signal, the faulting thread's return addresses,
// the module table (base, size, basename), the ring of the last 32
// diagnostic codes (code index and severity), the wall time, the uptime,
// the peak memory, the process kind and this build's version. The JSON
// report is built from it at the next launch (crash/report.hpp).
//
// Owner: CRASH.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::ops::crash {

inline constexpr std::size_t kRawRecordSize = 16384;
inline constexpr std::uint32_t kRawMagic = 0x52434648U;  // "HFCR" in little-endian byte order
inline constexpr std::uint16_t kRawVersion = 1;
inline constexpr std::size_t kMaxFrames = 128;
inline constexpr std::size_t kMaxModules = 64;
inline constexpr std::size_t kMaxCodes = 32;
inline constexpr std::size_t kModuleNameSize = 48;
inline constexpr std::size_t kVersionSize = 32;

/// The crash kind, portable across platforms (RawHeader::kind): the six
/// signals of design D6 and an uncaught C++ exception (the terminate hook,
/// which then raises SIGABRT).
enum class CrashKind : std::int32_t { segv = 1, bus = 2, ill = 3, fpe = 4, abrt = 5, trap = 6, exception = 7 };
inline constexpr std::int32_t kMaxCrashKind = 7;

/// RawModule::flags: the module is one of Hefesto's own binaries.
inline constexpr std::uint16_t kModuleHefesto = 1U;

struct RawModule {
  std::uint64_t base;
  std::uint64_t size;
  std::uint16_t flags;
  std::uint16_t reserved0;
  std::uint32_t reserved1;
  std::array<char, kModuleNameSize> name;  // basename, NUL-terminated, never a path
};

struct RawCode {
  std::uint32_t code_index;  // index in diag::code_table() of the writing build
  std::uint8_t severity;     // diag::Severity
  std::uint8_t reserved[3];
};

struct RawHeader {
  std::uint32_t magic;
  std::uint16_t version;
  std::uint8_t process;  // ProcessKind
  std::uint8_t reserved0;
  std::int32_t kind;  // CrashKind
  std::int32_t reserved1;
  std::int64_t time_unix;        // wall time of the crash, seconds since 1970 (UTC)
  std::uint64_t uptime_ms;
  std::uint64_t peak_rss_bytes;
  std::uint32_t frame_count;
  std::uint32_t module_count;
  std::uint32_t code_count;
  std::uint32_t code_table_size;  // size of diag::code_table() when written
  std::array<char, kVersionSize> app_version;
};

struct RawBody {
  RawHeader header;
  std::array<std::uint64_t, kMaxFrames> frames;
  std::array<RawModule, kMaxModules> modules;
  std::array<RawCode, kMaxCodes> codes;
};

struct RawRecord {
  RawBody body;
  std::array<std::uint8_t, kRawRecordSize - sizeof(RawBody)> padding;
};

static_assert(sizeof(RawRecord) == kRawRecordSize, "the raw record has a fixed size");
static_assert(std::is_trivially_copyable_v<RawRecord>, "the raw record is written with one write()");
static_assert(std::is_standard_layout_v<RawRecord>);

/// A zero-filled record with the magic and version set.
[[nodiscard]] RawRecord empty_record() noexcept;

/// The record in `bytes` when it is exactly kRawRecordSize bytes
/// (OPS-CRASH-001), starts with kRawMagic (OPS-CRASH-002), has version
/// kRawVersion, a known process kind and counts within the tables
/// (OPS-CRASH-003). Applies in both magic-compat modes.
[[nodiscard]] diag::Outcome<RawRecord> validate_raw(std::span<const std::byte> bytes);

/// A deterministic synthetic record (a SIGSEGV in hefesto with two frames,
/// one module of Hefesto and one of the system, and two codes): the
/// example crash report of the preview (consent/preview.hpp).
[[nodiscard]] RawRecord synthetic_record() noexcept;

}  // namespace hefesto::ops::crash
