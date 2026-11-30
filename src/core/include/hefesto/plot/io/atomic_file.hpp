// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Atomic plot output files and the default extension rule (capability
// plot-output "Plot output safety and limits"; Q-MISC-53 fix, Q-MISC-55
// compat; openspec/changes/m10-plot-route/design.md D5, D7, "Area
// contracts" PLOTCMD). Every plot writer writes through an AtomicFile: a
// temporary file `.<name>.hefesto-tmp-<tag>-<n>` in the target directory
// (<tag>: a random per-process tag standing for the process id, which the
// core cannot read; <n>: a counter), created exclusively, renamed onto the
// target by commit() and removed by the destructor when the plot is
// interrupted or fails, so an existing file of the target name is never
// left half written.
//
// Owner: PLOTCMD.

#pragma once

#include <filesystem>
#include <memory>
#include <ostream>
#include <string_view>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::plot {

namespace detail {
struct AtomicStream;  // the open temporary file and its stream (plot/io/atomic_file.cpp)

/// Whether `error`, an errno from the sync before the rename, only says the
/// file system lacks the operation (EINVAL, ENOTSUP, EOPNOTSUPP, ENOTTY,
/// ESPIPE). Every other error (EIO, ENOSPC, EDQUOT, ...) fails the commit.
[[nodiscard]] bool sync_unsupported(int error) noexcept;
}  // namespace detail

class AtomicFile {
 public:
  AtomicFile() noexcept;
  /// Creates `temporary` exclusively (it must not exist) for writing;
  /// commit() renames it onto `target`. When it cannot be created the
  /// stream is in a failed state and commit() fails.
  AtomicFile(std::filesystem::path target, std::filesystem::path temporary);
  AtomicFile(AtomicFile&& other) noexcept;
  AtomicFile& operator=(AtomicFile&& other) noexcept;
  AtomicFile(const AtomicFile&) = delete;
  AtomicFile& operator=(const AtomicFile&) = delete;
  /// Removes the temporary file unless commit() succeeded.
  ~AtomicFile();

  /// The stream the writer writes to (a failed stream when nothing is open).
  [[nodiscard]] std::ostream& stream() noexcept;
  [[nodiscard]] const std::filesystem::path& target() const noexcept { return target_; }
  /// The temporary file being written (empty after commit() or discard()).
  [[nodiscard]] const std::filesystem::path& temporary() const noexcept { return temporary_; }
  /// Flushes the stream, syncs the file to storage, closes it and renames
  /// it onto the target. A write error (a failed stream, a full file
  /// system), a failed sync or a failed rename reports PLOT-IO-001 and
  /// removes the temporary file; the target is then unchanged.
  [[nodiscard]] diag::Status commit();
  /// Removes the temporary file now (an interrupted or refused plot); the
  /// target is unchanged. Also what the destructor does without commit().
  void discard() noexcept;

 private:
  std::filesystem::path target_;
  std::filesystem::path temporary_;
  std::unique_ptr<detail::AtomicStream> file_;
  bool committed_ = false;
};

/// Creates the temporary file next to `target`; PLOT-IO-001 when it cannot
/// be created (no such directory, no permission).
[[nodiscard]] diag::Outcome<AtomicFile> open_atomic(const std::filesystem::path& target);

/// `path` with `ext` (e.g. ".ps") appended when it has no extension:
/// magic-compat ON looks for a dot anywhere in the path as Magic does, OFF
/// only in the last component (Q-MISC-55, branch point of design D5).
[[nodiscard]] std::filesystem::path with_default_extension(const std::filesystem::path& path, std::string_view ext,
                                                           bool magic_compat);

}  // namespace hefesto::plot
