// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The GDS record reader of the structural pass. It reads the source in
// large blocks and hands out each record as a view into its buffer, so a
// record costs no allocation and no call into the source: the pass reads a
// Caravel-size stream (hundreds of millions of records, design D14) at
// memory speed. The records, positions and errors are those of
// gds::RecordReader: a stream that ends inside a header ends the records,
// one that ends inside a payload is GDS-STREAM-001.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5, D14).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/gds/stream/io.hpp"

namespace hefesto::tapeout::signoff::structure {

/// One record, valid until the next call to RecordCursor::next().
struct RecordView {
  std::uint8_t type = 0;              // RecordType value (unknown types are kept)
  std::span<const std::byte> data;    // payload without the 4-byte header
  std::uint64_t offset = 0;           // of the header, in the decompressed stream
};

class RecordCursor {
 public:
  /// Reads from `source`, which must outlive the cursor, in blocks of
  /// `block_bytes` (at least one maximal record, 64 KiB).
  explicit RecordCursor(gds::ByteSource& source, std::size_t block_bytes = kDefaultBlock);

  /// The next record into `out`: true, or false at the end of the stream
  /// or on an error (then error() holds the source's error, or
  /// GDS-STREAM-001 for a truncated payload). No Outcome per record: the
  /// pass calls this hundreds of millions of times.
  [[nodiscard]] bool next(RecordView& out);
  /// Why next() last returned false, when not at the end of the stream.
  [[nodiscard]] const std::optional<diag::Diagnostic>& error() const noexcept { return error_; }
  /// The offset of the next record in the decompressed stream.
  [[nodiscard]] std::uint64_t position() const noexcept { return base_ + begin_; }

  static constexpr std::size_t kDefaultBlock = std::size_t{1} << 20;
  static constexpr std::size_t kMaxRecord = 65535;

 private:
  /// Makes at least `want` bytes available from begin_ unless the stream
  /// ends first or the source fails (error_ set); whether they are.
  [[nodiscard]] bool fill(std::size_t want);

  gds::ByteSource& source_;
  std::vector<std::byte> buffer_;
  std::size_t begin_ = 0;  // first unread byte
  std::size_t end_ = 0;    // one past the last buffered byte
  std::uint64_t base_ = 0; // stream offset of buffer_[0]
  bool at_end_ = false;    // the source returned 0
  std::optional<diag::Diagnostic> error_;
};

}  // namespace hefesto::tapeout::signoff::structure
