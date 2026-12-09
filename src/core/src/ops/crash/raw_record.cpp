// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: CRASH.

#include "hefesto/ops/crash/raw_record.hpp"

#include <cstring>
#include <string>
#include <string_view>

#include "hefesto/diag/codes.hpp"
#include "hefesto/ops/crash/codes.hpp"

namespace hefesto::ops::crash {

namespace {

template <std::size_t N>
void set_text(std::array<char, N>& out, std::string_view text) noexcept {
  out.fill('\0');
  std::memcpy(out.data(), text.data(), text.size() < N ? text.size() : N - 1);
}

bool counts_in_range(const RawHeader& h) noexcept {
  return h.frame_count <= kMaxFrames && h.module_count <= kMaxModules && h.code_count <= kMaxCodes;
}

}  // namespace

RawRecord empty_record() noexcept {
  RawRecord record{};
  record.body.header.magic = kRawMagic;
  record.body.header.version = kRawVersion;
  return record;
}

diag::Outcome<RawRecord> validate_raw(std::span<const std::byte> bytes) {
  if (bytes.size() != kRawRecordSize) {
    return diag::make(codes::kRawSize, "crash raw record of " + std::to_string(bytes.size()) +
                                           " bytes discarded; the limit is exactly 16384 bytes");
  }
  RawRecord record{};
  std::memcpy(&record, bytes.data(), kRawRecordSize);
  RawHeader& h = record.body.header;
  if (h.magic != kRawMagic) {
    return diag::make(codes::kRawMagic, "crash raw record discarded: bad magic");
  }
  if (h.version != kRawVersion || h.process > 2 || h.kind < 1 || h.kind > kMaxCrashKind || !counts_in_range(h)) {
    return diag::make(codes::kRawVersion,
                      "crash raw record discarded: unsupported version, process, kind or count (limits: 128 "
                      "frames, 64 modules, 32 codes)");
  }
  // Every fixed string ends inside its array, whatever the file held.
  h.app_version.back() = '\0';
  for (auto& module : record.body.modules) {
    module.name.back() = '\0';
  }
  return record;
}

RawRecord synthetic_record() noexcept {
  RawRecord record = empty_record();
  RawHeader& h = record.body.header;
  h.process = 0;  // hefesto
  h.kind = static_cast<std::int32_t>(CrashKind::segv);
  h.time_unix = 1764979200;  // 2025-12-06T00:00:00Z
  h.uptime_ms = 61000;
  h.peak_rss_bytes = 512ULL * 1024 * 1024;
  set_text(h.app_version, "0.0.0-example");
  h.module_count = 2;
  record.body.modules[0].base = 0x100000000ULL;
  record.body.modules[0].size = 0x4000000ULL;
  record.body.modules[0].flags = kModuleHefesto;
  set_text(record.body.modules[0].name, "hefesto");
  record.body.modules[1].base = 0x180000000ULL;
  record.body.modules[1].size = 0x100000ULL;
  set_text(record.body.modules[1].name, "libsystem_c.dylib");
  h.frame_count = 2;
  record.body.frames[0] = 0x180001234ULL;
  record.body.frames[1] = 0x100045678ULL;
  const auto table = diag::code_table();
  h.code_table_size = static_cast<std::uint32_t>(table.size());
  h.code_count = 0;
  for (const std::string_view code : {std::string_view{"CMD-USAGE-001"}, std::string_view{"CLI-LOG-001"}}) {
    for (std::size_t i = 0; i < table.size(); ++i) {
      if (table[i].code == code) {
        record.body.codes[h.code_count].code_index = static_cast<std::uint32_t>(i);
        record.body.codes[h.code_count].severity = static_cast<std::uint8_t>(table[i].severity);
        ++h.code_count;
      }
    }
  }
  return record;
}

}  // namespace hefesto::ops::crash
