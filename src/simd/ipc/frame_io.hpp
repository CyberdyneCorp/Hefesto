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

  /// Added for the sim-bench sweep (job-log lines): queues one frame without
  /// writing it. Held frames go out, in order, ahead of the next frame any
  /// write above sends, on flush(), or as soon as they reach kHeldBytes, so
  /// the bytes on the channel are the same frames in the same order; the
  /// ~500 lines ngspice prints at each transient's start (its initial
  /// solution) are a few writes instead of one per line. The caller bounds
  /// how long a frame stays held by calling flush() (hefesto-simd's
  /// heartbeat thread, every kHeldOutputDelay).
  static constexpr std::size_t kHeldBytes = std::size_t{64} << 10U;
  bool hold(std::span<const std::byte> body);
  bool hold(const sim::frames::Message& message);
  /// Writes the held frames; true when there were none.
  bool flush();
  /// flush() unless another thread is writing: then it returns at once and
  /// the held frames wait for the next write or flush. The heartbeat thread
  /// uses it, so its beats never queue behind a long write twice.
  bool try_flush();
  /// The bytes held (length prefixes included).
  [[nodiscard]] std::size_t held() const;

 private:
  // Under mutex_: the held frames, then `pieces`, in one writev.
  bool write_locked(std::span<const std::span<const std::byte>> pieces);

  int fd_;
  mutable std::mutex mutex_;
  std::vector<std::byte> held_;  // under mutex_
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
