// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Byte sources and sinks of the GDS stream layer (capabilities gds-read,
// gds-write; openspec/changes/archive/2026-11-24-m5-mask-gds-cif/design.md D4 "GDS", D10):
// plain files, gzip files and memory. Positions are offsets in the
// decompressed stream, so GDS_START/GDS_END and the Q-MASK-126 seek count
// decompressed bytes for `.gds` and `.gds.gz` alike. Seeking back in a gzip
// source re-inflates from the start or a checkpoint. Inflate reuses the
// cell/mag_input.cpp approach (inflateInit2(15 + 32), concatenated
// members); compressed output is one gzip member at deflate level z
// (Q-MASK-223). All file access goes through platform::FileSystem.
//
// Owner: INTEGRATION (this header, created by the M5 scaffold); GDSR fills
// in the implementation in src/core/src/gds/stream/ (design D2).

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::gds {

class ByteSource {
 public:
  ByteSource() = default;
  ByteSource(const ByteSource&) = delete;
  ByteSource& operator=(const ByteSource&) = delete;
  virtual ~ByteSource() = default;

  /// Reads up to out.size() bytes; returns the count (0 at end of stream).
  [[nodiscard]] virtual diag::Outcome<std::size_t> read(std::span<std::byte> out) = 0;
  /// The offset of the next byte in the decompressed stream.
  [[nodiscard]] virtual std::uint64_t position() const noexcept = 0;
  /// Moves to `offset` in the decompressed stream.
  [[nodiscard]] virtual diag::Status seek(std::uint64_t offset) = 0;
};

class ByteSink {
 public:
  ByteSink() = default;
  ByteSink(const ByteSink&) = delete;
  ByteSink& operator=(const ByteSink&) = delete;
  virtual ~ByteSink() = default;

  /// Appends `bytes`.
  [[nodiscard]] virtual diag::Status write(std::span<const std::byte> bytes) = 0;
  /// Bytes written so far (decompressed).
  [[nodiscard]] virtual std::uint64_t position() const noexcept = 0;
  /// Flushes and closes the output; a sink is unusable afterwards.
  [[nodiscard]] virtual diag::Status finish() = 0;
};

/// A source over `bytes` (tests, fuzzing, verbatim copy), or over the text
/// of a file read whole (from_text: open_source keeps it as it was read,
/// uncopied).
class MemorySource final : public ByteSource {
 public:
  explicit MemorySource(std::vector<std::byte> bytes)
      : bytes_(std::move(bytes)), view_(std::as_bytes(std::span{bytes_})) {}

  /// A source over `text`, without a copy. A named factory rather than a
  /// constructor, so `MemorySource{{}}` and other brace forms keep meaning
  /// the byte vector.
  [[nodiscard]] static std::unique_ptr<MemorySource> from_text(std::string text) {
    auto source = std::make_unique<MemorySource>(std::vector<std::byte>{});
    source->text_ = std::move(text);
    source->view_ = std::as_bytes(std::span{source->text_});
    return source;
  }

  [[nodiscard]] diag::Outcome<std::size_t> read(std::span<std::byte> out) override;
  [[nodiscard]] std::uint64_t position() const noexcept override { return offset_; }
  [[nodiscard]] diag::Status seek(std::uint64_t offset) override;

  /// Every byte of the stream, without a copy (the verbatim copy of
  /// read-only cells reads its structure from here).
  [[nodiscard]] std::span<const std::byte> bytes() const noexcept { return view_; }

 private:
  std::vector<std::byte> bytes_;
  std::string text_;
  std::span<const std::byte> view_;
  std::uint64_t offset_ = 0;
};

/// A sink into memory (tests, fuzzing).
class MemorySink final : public ByteSink {
 public:
  [[nodiscard]] diag::Status write(std::span<const std::byte> bytes) override;
  [[nodiscard]] std::uint64_t position() const noexcept override { return bytes_.size(); }
  [[nodiscard]] diag::Status finish() override { return diag::Done{}; }

  [[nodiscard]] const std::vector<std::byte>& bytes() const noexcept { return bytes_; }

 private:
  std::vector<std::byte> bytes_;
};

/// Opens `path` for reading; a gzip file (by its magic bytes) is inflated.
[[nodiscard]] diag::Outcome<std::unique_ptr<ByteSource>> open_source(platform::FileSystem& fs,
                                                                      const platform::Path& path);

/// open_source in bounded memory: a plain file is read in blocks through
/// FileSystem::read_range when the file system has ranged reads, so a
/// multi-gigabyte stream never sits in memory whole. A gzip file, or a file
/// system without ranged reads, is opened as open_source opens it.
[[nodiscard]] diag::Outcome<std::unique_ptr<ByteSource>> open_streaming_source(platform::FileSystem& fs,
                                                                                const platform::Path& path);

/// Opens `path` for writing; `compress_level` 0 writes plain bytes, 1-9 one
/// gzip member at that deflate level.
[[nodiscard]] diag::Outcome<std::unique_ptr<ByteSink>> open_sink(platform::FileSystem& fs, const platform::Path& path,
                                                                  int compress_level);

}  // namespace hefesto::gds
