// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Frame input and output of hefesto-simd over its standard input and output
// (openspec/changes/m9-lvs-simulation design D9; the codec is
// hefesto/sim/engine/frames.hpp).
//
// Owner: SIMD.

#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <vector>

#include "hefesto/sim/engine/frames.hpp"

namespace hefesto::simd {

/// Writes whole frames to one descriptor; thread-safe, so the heartbeat
/// thread, the engine thread and the engine callbacks can share it.
class FrameWriter {
 public:
  explicit FrameWriter(int fd) : fd_(fd) {}

  /// False when the core has gone (the write failed).
  bool write(const sim::frames::Message& message);
  /// Added in M9 R10: one encoded frame body; the length prefix and the body
  /// go out in one writev, without copying the body.
  bool write_body(std::span<const std::byte> body);
  /// Added in M9 R10: one frame whose body is `parts` in order (at most
  /// kMaxParts), written with the length prefix in one writev; hefesto-simd
  /// sends a vector's values straight from the engine's arrays this way.
  /// False, writing nothing, for more than kMaxParts parts.
  static constexpr std::size_t kMaxParts = 3;
  bool write_parts(std::span<const std::span<const std::byte>> parts);
  /// Added in M9 R10 (PR #190): bytes that already hold whole frames, length
  /// prefixes included (a FrameBatch), written in one go under the lock.
  bool write_framed(std::span<const std::byte> frames);

 private:
  int fd_;
  std::mutex mutex_;
};

/// Added in M9 R10 (sim-bench, PR #190): whole frames gathered in one
/// reused buffer and written together, so a round of ~500 vector chunks is
/// a few writes of up to `capacity` bytes instead of one writev per chunk,
/// and the core's reader wakes once per buffer instead of once per frame.
/// The bytes on the channel are the same frames in the same order. A frame
/// larger than the buffer is written on its own (after what was gathered).
/// Not thread-safe: one thread adds and flushes; flush() before writing a
/// frame that must come after the gathered ones.
class FrameBatch {
 public:
  static constexpr std::size_t kDefaultCapacity = std::size_t{1} << 20U;

  explicit FrameBatch(FrameWriter& out, std::size_t capacity = kDefaultCapacity);

  /// Gathers one frame whose body is `parts` in order (at most
  /// FrameWriter::kMaxParts). False when a write failed (the core has gone)
  /// or there are too many parts.
  bool add(std::span<const std::span<const std::byte>> parts);
  /// Writes what was gathered; the buffer is kept for the next frames.
  bool flush();
  [[nodiscard]] std::size_t pending() const noexcept { return buffer_.size(); }

 private:
  FrameWriter& out_;
  std::size_t capacity_;
  std::vector<std::byte> buffer_;
};

enum class ReadResult : std::uint8_t { frame, end, error };

/// Reads one frame body from `fd` into `body`. `error` (with `detail` set)
/// for a zero or oversize length; `end` at end of input or a short read.
ReadResult read_frame(int fd, std::vector<std::byte>& body, std::string& detail,
                      std::uint32_t limit = sim::frames::kMaxFrameBytes);

}  // namespace hefesto::simd
