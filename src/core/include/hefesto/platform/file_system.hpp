// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// File access and document storage (capability hefesto-architecture,
// requirement "Platform services abstraction").

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::platform {

using Path = std::filesystem::path;

/// A file as C's fopen(path, "r") and a read loop see it: the text, or the
/// errno of the failed open in `error` (std::generic_category, so
/// error.message() is the text perror prints). Callers that copy Magic's
/// fopen/perror pairs (efSymAddFile) use it instead of reading the reason
/// back out of a diagnostic.
struct StreamRead {
  std::string text;
  std::error_code error;
};

/// Receives the next piece of a streamed write; false when it could not be
/// written (the producer then stops and returns false).
using ChunkSink = std::function<bool(std::string_view)>;
/// Produces a file's content piece by piece into the sink; false aborts the
/// write.
using ChunkProducer = std::function<bool(const ChunkSink&)>;

class FileSystem {
 public:
  FileSystem() = default;
  FileSystem(const FileSystem&) = delete;
  FileSystem& operator=(const FileSystem&) = delete;
  virtual ~FileSystem() = default;

  /// Whole-file read, in binary mode. A missing file fails with
  /// PLATFORM-IO-004 (`no such file '<path>'`); any other failure with
  /// PLATFORM-IO-001, whose text ends in `: <strerror text>` when the OS
  /// gave a reason (`: Permission denied`, `: Is a directory`).
  [[nodiscard]] virtual diag::Outcome<std::string> read(const Path& path) = 0;
  /// The first `max_bytes` bytes of the file (all of it when it is
  /// shorter), with the errors of read(). Bounds the memory a read of a file
  /// that grows meanwhile can take, whatever size() said before. The
  /// default reads the whole file and cuts it; LocalFileSystem never reads
  /// more than `max_bytes`.
  [[nodiscard]] virtual diag::Outcome<std::string> read_at_most(const Path& path, std::size_t max_bytes);
  /// Up to `out.size()` bytes of the file from byte `offset` into `out`:
  /// the count copied (fewer only at the end of the file, 0 at or past it),
  /// with the errors of read(). Lets a reader stream a file of gigabytes
  /// in bounded memory. The default reads the whole file and copies the
  /// range, so a streaming reader first asks ranged_reads().
  [[nodiscard]] virtual diag::Outcome<std::size_t> read_range(const Path& path, std::uint64_t offset,
                                                              std::span<std::byte> out);
  /// Whether read_range() reads only the range (LocalFileSystem,
  /// MemoryFileSystem and the wrappers over them); false for the default.
  [[nodiscard]] virtual bool ranged_reads() const noexcept { return false; }
  /// Replaces the file atomically: readers see the old or the new content,
  /// never a partial file. Parent directories must exist.
  [[nodiscard]] virtual diag::Status write_atomic(const Path& path, std::string_view data) = 0;
  /// write_atomic() of the content `produce` streams into its sink, for
  /// large files (a simulation's result.raw) that need not be built as one
  /// string first. A producer that returns false fails the write and leaves
  /// the old file. The default gathers the pieces and calls write_atomic()
  /// (wrappers that check or redirect paths keep their behaviour);
  /// LocalFileSystem writes each piece to the temporary sibling as it comes.
  [[nodiscard]] virtual diag::Status write_atomic_stream(const Path& path, const ChunkProducer& produce);
  /// Appends to the file, creating it if needed (used by logs).
  [[nodiscard]] virtual diag::Status append(const Path& path, std::string_view data) = 0;
  /// Added for Q-SIM-40 (a result file written while its run lasts): writes
  /// `data` over the existing file's bytes from `offset`, which is at most
  /// the file's size; the file grows when the data passes its end, and its
  /// other bytes are unchanged. Not atomic: for a file no reader opens yet
  /// (a temporary sibling renamed into place afterwards). A missing file
  /// fails with PLATFORM-IO-004, an offset past the end with
  /// PLATFORM-IO-002. The default reads the whole file and writes it back
  /// with write_atomic(), so a caller that writes often first asks
  /// positioned_writes().
  [[nodiscard]] virtual diag::Status write_at(const Path& path, std::uint64_t offset, std::string_view data);
  /// Whether write_at() writes only the range (LocalFileSystem,
  /// MemoryFileSystem and the sandbox over them); false for the default.
  [[nodiscard]] virtual bool positioned_writes() const noexcept { return false; }
  [[nodiscard]] virtual bool exists(const Path& path) = 0;
  /// Size in bytes; PLATFORM-IO-004 when the file does not exist.
  [[nodiscard]] virtual diag::Outcome<std::uint64_t> size(const Path& path) = 0;
  /// Direct children of a directory, sorted by path so callers are deterministic.
  [[nodiscard]] virtual diag::Outcome<std::vector<Path>> list(const Path& directory) = 0;
  [[nodiscard]] virtual diag::Status create_directories(const Path& directory) = 0;
  /// Creates `directory` (its parents as needed) and answers whether this
  /// call made it: false when it already existed, so two writers never both
  /// claim one new folder. The default checks exists() and then calls
  /// create_directories(), exclusive only without concurrent writers;
  /// LocalFileSystem creates the last component with one mkdir.
  [[nodiscard]] virtual diag::Outcome<bool> create_directory_new(const Path& directory);
  /// Creates a new folder `<parent>/<prefix><random>` (making `parent` as
  /// needed) that no other caller or user made before, and returns its path.
  /// LocalFileSystem makes it as mkdtemp(3) does: one exclusive mkdir with
  /// mode 0700, so only the current user can open it. The default draws random names and
  /// claims one with create_directory_new().
  [[nodiscard]] virtual diag::Outcome<Path> create_private_directory(const Path& parent, std::string_view prefix);
  /// Renames, replacing `to` if it exists.
  [[nodiscard]] virtual diag::Status rename(const Path& from, const Path& to) = 0;
  /// Removes a file; removing a missing file succeeds.
  [[nodiscard]] virtual diag::Status remove(const Path& path) = 0;
  /// The time the file was last modified, to notice that it changed since
  /// it was read; nullopt when unknown (no such file, or a file system that
  /// keeps no times: the default).
  [[nodiscard]] virtual std::optional<std::filesystem::file_time_type> modified_time(const Path& path);
  /// The file as fopen(path, "r") reads it. Anything that exists but is not
  /// a regular file (a directory, a device, a FIFO) reads as empty with no
  /// error: fopen opens a directory and fgets reads nothing from it, and a
  /// FIFO or an endless device is not waited on. The default maps read():
  /// PLATFORM-IO-004 to ENOENT, any other failure to EIO.
  [[nodiscard]] virtual StreamRead read_stream(const Path& path);
};

/// The portable default: std::filesystem and <fstream>. A read error
/// carries the OS reason: errno of the failed open, `Is a directory` for a
/// directory (an ifstream would open it and read nothing). read_stream()
/// reports the failed fopen's errno itself (ENOTDIR, EACCES, ...).
class LocalFileSystem final : public FileSystem {
 public:
  diag::Outcome<std::string> read(const Path& path) override;
  diag::Outcome<std::string> read_at_most(const Path& path, std::size_t max_bytes) override;
  diag::Outcome<std::size_t> read_range(const Path& path, std::uint64_t offset, std::span<std::byte> out) override;
  [[nodiscard]] bool ranged_reads() const noexcept override { return true; }
  StreamRead read_stream(const Path& path) override;
  diag::Status write_atomic(const Path& path, std::string_view data) override;
  diag::Status write_atomic_stream(const Path& path, const ChunkProducer& produce) override;
  diag::Status write_at(const Path& path, std::uint64_t offset, std::string_view data) override;
  [[nodiscard]] bool positioned_writes() const noexcept override { return true; }
  diag::Status append(const Path& path, std::string_view data) override;
  bool exists(const Path& path) override;
  diag::Outcome<std::uint64_t> size(const Path& path) override;
  diag::Outcome<std::vector<Path>> list(const Path& directory) override;
  diag::Status create_directories(const Path& directory) override;
  diag::Outcome<bool> create_directory_new(const Path& directory) override;
  diag::Outcome<Path> create_private_directory(const Path& parent, std::string_view prefix) override;
  diag::Status rename(const Path& from, const Path& to) override;
  diag::Status remove(const Path& path) override;
  std::optional<std::filesystem::file_time_type> modified_time(const Path& path) override;
};

/// In-memory file system for tests and sandboxed hosts. Directories are
/// implicit: a directory exists when a file below it exists or it was created.
class MemoryFileSystem final : public FileSystem {
 public:
  diag::Outcome<std::string> read(const Path& path) override;
  diag::Outcome<std::size_t> read_range(const Path& path, std::uint64_t offset, std::span<std::byte> out) override;
  [[nodiscard]] bool ranged_reads() const noexcept override { return true; }
  StreamRead read_stream(const Path& path) override;
  diag::Status write_atomic(const Path& path, std::string_view data) override;
  diag::Status write_at(const Path& path, std::uint64_t offset, std::string_view data) override;
  [[nodiscard]] bool positioned_writes() const noexcept override { return true; }
  diag::Status append(const Path& path, std::string_view data) override;
  bool exists(const Path& path) override;
  diag::Outcome<std::uint64_t> size(const Path& path) override;
  diag::Outcome<std::vector<Path>> list(const Path& directory) override;
  diag::Status create_directories(const Path& directory) override;
  diag::Status rename(const Path& from, const Path& to) override;
  diag::Status remove(const Path& path) override;

 private:
  [[nodiscard]] bool is_directory_locked(const Path& path) const;

  std::mutex mutex_;
  std::map<Path, std::string> files_;
  std::vector<Path> directories_;
};

}  // namespace hefesto::platform
