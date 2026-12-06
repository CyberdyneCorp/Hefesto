// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for crash raw records (capability
// hefesto-product-operations "Crash report storage and preview",
// "Operations input limits"; openspec/changes/m13-operations design D20).
// The bytes go through validate_raw and the hefesto-crash/1 builder, then
// through the store's next-launch pass on an in-memory file system: a
// report is at most 256 KiB, is one line of JSON, and names no module path.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/ops/crash/raw_record.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "hefesto/ops/crash/store.hpp"
#include "hefesto/platform/file_system.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace crash = hefesto::ops::crash;
  const auto bytes = std::as_bytes(std::span{data, size});
  const crash::NullSymbolizer none;
  if (const auto record = crash::validate_raw(bytes); record.ok()) {
    const auto report = crash::build_report(record.value(), crash::BuildInfo{}, none, "0123456789abcdef0123456789abcdef");
    if (report.ok() && (report.value().size() > crash::kReportLimit || report.value().find('\n') != std::string::npos ||
                        std::count(report.value().begin(), report.value().end(), '/') != 1)) {  // only "hefesto-crash/1"
      std::abort();
    }
  }
  hefesto::platform::MemoryFileSystem fs;
  const hefesto::platform::Path dir{"/state/CrashReports"};
  (void)fs.write_atomic(dir / "pending" / "0123456789abcdef0123456789abcdef.raw",
                        std::string{hefesto::fuzz::as_text(data, size)});
  crash::Store store{fs, dir};
  (void)store.process_pending(crash::BuildInfo{}, none, "");
  if (const auto listed = store.list(); !listed.ok() || listed.value().size() > crash::kPendingCap) {
    std::abort();
  }
  return 0;
}
