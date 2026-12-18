// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The block-buffered GDS record reader of the structural pass (see
// record_cursor.hpp).
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5, D14).

#include "record_cursor.hpp"

#include <algorithm>
#include <cstring>
#include <string>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

constexpr std::size_t kHeader = 4;

// The text of gds::RecordReader's truncated payload.
diag::Diagnostic truncated(std::uint64_t offset, std::size_t want, std::size_t got) {
  return diag::make("GDS-STREAM-001", "Unexpected end of file inside the record at byte position " +
                                          std::to_string(offset) + ": expected " + std::to_string(want) +
                                          " data bytes, found " + std::to_string(got) + ".");
}

}  // namespace

RecordCursor::RecordCursor(gds::ByteSource& source, std::size_t block_bytes)
    : source_(source), buffer_(std::max(block_bytes, kMaxRecord + 1)), base_(source.position()) {}

bool RecordCursor::fill(std::size_t want) {
  // Keep the unread tail at the front, then read until `want` bytes are
  // here, the buffer is full or the source ends.
  std::copy(buffer_.begin() + static_cast<std::ptrdiff_t>(begin_), buffer_.begin() + static_cast<std::ptrdiff_t>(end_),
            buffer_.begin());
  base_ += begin_;
  end_ -= begin_;
  begin_ = 0;
  while (end_ < want && !at_end_) {
    auto got = source_.read(std::span{buffer_}.subspan(end_));
    if (!got.ok()) {
      error_ = got.error();
      return false;
    }
    at_end_ = got.value() == 0;
    end_ += got.value();
  }
  return end_ >= want;
}

bool RecordCursor::next(RecordView& out) {
  if (end_ - begin_ < kHeader && !fill(kHeader)) {
    begin_ = end_;  // consumed, as gds::RecordReader reads a cut-off header
    return false;   // an error, or the end of file inside a header: no more records
  }
  const std::byte* h = buffer_.data() + begin_;
  const std::size_t length = (std::to_integer<std::size_t>(h[0]) << 8U) | std::to_integer<std::size_t>(h[1]);
  const std::size_t payload = length > kHeader ? length - kHeader : 0;
  out.offset = position();
  out.type = std::to_integer<std::uint8_t>(h[2]);
  if (end_ - begin_ < kHeader + payload && !fill(kHeader + payload)) {
    if (!error_) {
      error_ = truncated(out.offset, payload, end_ - begin_ - kHeader);
    }
    return false;
  }
  out.data = std::span<const std::byte>{buffer_.data() + begin_ + kHeader, payload};
  begin_ += kHeader + payload;
  return true;
}

}  // namespace hefesto::tapeout::signoff::structure
