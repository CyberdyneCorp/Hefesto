// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PosixWorkerHost: platform::WorkerHost for Linux and macOS, with
// posix_spawn and pipes and one reader thread per channel (capability
// hefesto-architecture "Long-lived worker processes"; openspec/changes/
// m9-lvs-simulation design D9 "Platform service", D10 "Worker IO").
//
// hefesto-cli and the desktop shell use it. The channel writes frames to the
// worker's standard input and reads frames from its standard output; the
// worker's standard error is inherited. SIGPIPE is ignored for the process,
// so a write to a worker that has exited fails instead of killing the host.
//
// Owner: PLATFORM.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>

#include "hefesto/platform/worker_host.hpp"

namespace hefesto::cli {

/// The path a worker spec's `program` is started from: a name with a `/` as
/// given; otherwise `<exe_dir>/<program>` when it exists, else
/// `<exe_dir>/../simd/<program>` when that exists (the build tree's layout,
/// m9-lvs-simulation task 14.1), else `<exe_dir>/<program>`. An empty
/// `exe_dir` leaves the name as given.
[[nodiscard]] std::string resolve_worker_program(const std::string& program, const std::string& exe_dir,
                                                 const std::function<bool(const std::string&)>& exists);

/// Added in M9 R10 (sim-bench): the capacity asked for the pipe a worker
/// writes its frames to. Linux's default of 64 KiB made a 40 MB result
/// (rc1000) cost ~600 writer/reader round trips and ~1 200 context switches;
/// 1 MiB is the default `fs.pipe-max-size` an unprivileged process may set.
inline constexpr int kWorkerPipeBytes = 1 << 20;

/// Raises the capacity of the pipe `fd` to kWorkerPipeBytes where the
/// system allows it (Linux F_SETPIPE_SZ). Returns the capacity now set, or
/// 0 where the call is unavailable or refused (the pipe keeps its default).
int widen_pipe(int fd) noexcept;

/// Added in M9 R10 (sim-bench, PR #190): reads a worker's frames (4-byte
/// little-endian length, then the body) from `fd` through one reused buffer
/// of `capacity` bytes. A read takes whatever the pipe holds, up to the free
/// space, and the frames in the buffer are handed on in place, so a run of
/// small frames (~500 vector chunks per progress round) costs a few reads
/// instead of two per frame. A frame larger than the buffer is read into its
/// own storage.
class FrameReader {
 public:
  enum class Result : std::uint8_t { frame, end, error };

  FrameReader(int fd, std::uint32_t max_frame, std::size_t capacity = kWorkerPipeBytes);

  /// The next frame in `frame` (valid until the next call); end at the end
  /// of the stream (a partial frame included); error for an empty frame or
  /// one longer than `max_frame`, described by error().
  Result next(std::span<const std::byte>& frame);
  [[nodiscard]] const std::string& error() const noexcept { return error_; }

 private:
  bool fill(std::size_t need);

  int fd_;
  std::uint32_t max_frame_;
  std::size_t capacity_;
  std::unique_ptr<std::byte[]> buffer_;  // capacity_ bytes, untouched until read into
  std::size_t begin_ = 0;                // the first unread byte
  std::size_t end_ = 0;                  // one past the last byte read
  std::unique_ptr<std::byte[]> large_;   // a frame larger than the buffer
  std::string error_;
};

class PosixWorkerHost final : public platform::WorkerHost {
 public:
  /// Ignores SIGPIPE for the process.
  PosixWorkerHost();

  [[nodiscard]] bool supported() const noexcept override { return true; }
  [[nodiscard]] diag::Outcome<std::unique_ptr<platform::WorkerChannel>> start(
      const platform::WorkerSpec& spec) override;
};

}  // namespace hefesto::cli
