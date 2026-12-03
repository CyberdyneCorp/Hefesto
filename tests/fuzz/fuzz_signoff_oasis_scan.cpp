// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the sign-off structural pass over OASIS (capability
// tapeout-signoff-checklist "Sign-off input safety and limits",
// "Sign-off input identity and freshness"; openspec/changes/m13-tapeout-signoff
// design D13, Q-TAPEOUT-53, Q-TAPEOUT-63). The first byte is a mode, laid
// out as fuzz_oasis_reader's bit 0 so that its corpus seeds this target:
//   bit 0  gzip: rest that starts with the gzip magic is inflated as given;
//          any other rest is compressed here first
//   bit 2  tiny caps (8 structures, 16-byte names, 4 listed offenders,
//          64 list-repetition instances)
//   bit 3  the off-grid check on a 7 nm grid instead of 5 nm
// The rest is the OASIS file. The target runs scan_oasis directly (both
// passes: name tables, then cells) into the structure table, then reads
// the top-cell boxes and reachable sets.
//
// Resource caps: the decoder's (CBLOCK inflation cap; repetitions never
// expanded into a list by the decoder); the scanner's repetition bound
// kMaxExpandedRepetition (larger grids and lists are summarised); the
// structural pass caps of ScanLimits, including the list-instance budget
// that bounds a modal list reused by one-byte elements (seeds
// hostile-modal-list-reuse-*).
//
// Owner: STRUCT (design D3).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/gds/stream/gzip.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/signoff/structure/scan.hpp"
#include "hefesto/tapeout/signoff/structure/table.hpp"

namespace {

namespace gds = hefesto::gds;
namespace st = hefesto::tapeout::signoff::structure;

constexpr std::uint8_t kGzip = 0x01;
constexpr std::uint8_t kTinyCaps = 0x04;
constexpr std::uint8_t kOddGrid = 0x08;

std::vector<std::byte> bytes_of(std::string_view text) {
  std::vector<std::byte> out(text.size());
  std::transform(text.begin(), text.end(), out.begin(), [](char c) { return static_cast<std::byte>(c); });
  return out;
}

std::vector<std::byte> compress(std::span<const std::byte> plain) {
  auto memory = std::make_unique<gds::MemorySink>();
  gds::MemorySink* inner = memory.get();
  auto sink = gds::make_gzip_sink(std::move(memory), 1);
  if (!sink.ok() || !sink.value()->write(plain).ok() || !sink.value()->finish().ok()) {
    return {};
  }
  return inner->bytes();
}

std::unique_ptr<gds::ByteSource> open(std::uint8_t mode, std::string_view rest) {
  std::vector<std::byte> bytes = bytes_of(rest);
  if ((mode & kGzip) == 0) {
    return std::make_unique<gds::MemorySource>(std::move(bytes));
  }
  if (!gds::is_gzip(bytes)) {
    bytes = compress(bytes);
  }
  return gds::make_gzip_source(std::move(bytes));
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto [mode, rest] = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  st::TableOptions options;
  if ((mode & kTinyCaps) != 0) {
    options.limits = st::ScanLimits{8, 16, 4, 64};
  }
  options.grid_nm = (mode & kOddGrid) != 0 ? 7.0 : 5.0;
  auto source = open(mode, rest);
  st::TableBuilder builder(options);
  if (!st::scan_oasis(*source, options.limits, builder).ok()) {
    return 0;
  }
  const st::StructureTable table = builder.finish();
  for (const std::uint32_t top : table.tops) {
    (void)table.structures[top].box;
    (void)table.reachable_from(top);
  }
  (void)table.footprint();
  return 0;
}
