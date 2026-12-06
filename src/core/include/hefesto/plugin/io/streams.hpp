// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Host byte streams for importers and exporters, and the atomic output of
// an export (capability plugin-api, requirement "Import and export
// commands"; Q-PLUGIN-14, Q-PLUGIN-15).
//
// HostIStream: chunked reading, seeking and the total size over a
// ByteSource; HostOStream: writing only, over a ByteSink, with the
// `plugins.export.maxBytes` cap checked on every write. Files are reached
// only through platform::FileSystem (FileSource, AtomicOutput), so the
// plugin never sees a path and the sandboxed file system of a script
// applies.
//
// Owner: IO (openspec/changes/m13-plugins design D3, D11).

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::app {
class SettingsStack;
}

namespace hefesto::plugin::io {

/// Settings keys and defaults (design D4; Q-PLUGIN-15).
inline constexpr std::string_view kImportMaxBytesSetting = "plugins.import.maxBytes";
inline constexpr std::string_view kExportMaxBytesSetting = "plugins.export.maxBytes";
inline constexpr std::uint64_t kDefaultImportMaxBytes = std::uint64_t{4} << 30;   // 4 GiB
inline constexpr std::uint64_t kDefaultExportMaxBytes = std::uint64_t{16} << 30;  // 16 GiB

/// The effective value of a byte-cap setting: a decimal number of bytes
/// greater than 0; anything else (or no setting) is the default.
[[nodiscard]] std::uint64_t byte_cap(const app::SettingsStack* settings, std::string_view key,
                                     std::uint64_t fallback);

/// Where an input stream's bytes come from.
class ByteSource {
 public:
  ByteSource() = default;
  ByteSource(const ByteSource&) = delete;
  ByteSource& operator=(const ByteSource&) = delete;
  virtual ~ByteSource() = default;

  [[nodiscard]] virtual std::uint64_t size() const = 0;
  /// Copies up to `out.size()` bytes from `offset`; the count copied (0 at
  /// the end), or why it failed.
  [[nodiscard]] virtual hefesto::diag::Outcome<std::size_t> read_at(std::uint64_t offset, std::span<std::byte> out) = 0;
};

/// A file through platform::FileSystem. The size comes from
/// FileSystem::size(), so the import cap is checked without reading; the
/// bytes are read on the first read_at() (the interface has no ranged
/// read yet; see the m13-plugins round-1 open item).
class FileSource final : public ByteSource {
 public:
  /// Opens `path`, refusing a file larger than `max_bytes` with
  /// PLUGIN-IO-003 before anything is read.
  [[nodiscard]] static hefesto::diag::Outcome<std::unique_ptr<FileSource>> open(platform::FileSystem& files,
                                                                     const platform::Path& path,
                                                                     std::uint64_t max_bytes);

  [[nodiscard]] std::uint64_t size() const override { return size_; }
  [[nodiscard]] hefesto::diag::Outcome<std::size_t> read_at(std::uint64_t offset, std::span<std::byte> out) override;

 private:
  FileSource(platform::FileSystem& files, platform::Path path, std::uint64_t size)
      : files_(files), path_(std::move(path)), size_(size) {}

  platform::FileSystem& files_;
  platform::Path path_;
  std::uint64_t size_ = 0;
  std::optional<std::string> bytes_;  // loaded on the first read
};

/// The importer's input stream (hf_istream).
class HostIStream {
 public:
  explicit HostIStream(ByteSource& source) : source_(source) {}

  /// Reads up to `out.size()` bytes at the current position and advances
  /// it; 0 at the end.
  [[nodiscard]] hefesto::diag::Outcome<std::size_t> read(std::span<std::byte> out);
  /// Moves the position; past the end is refused.
  [[nodiscard]] bool seek(std::uint64_t offset) noexcept;
  [[nodiscard]] std::uint64_t size() const { return source_.size(); }
  [[nodiscard]] std::uint64_t position() const noexcept { return position_; }

 private:
  ByteSource& source_;
  std::uint64_t position_ = 0;
};

/// Where an output stream's bytes go.
class ByteSink {
 public:
  ByteSink() = default;
  ByteSink(const ByteSink&) = delete;
  ByteSink& operator=(const ByteSink&) = delete;
  virtual ~ByteSink() = default;

  [[nodiscard]] virtual hefesto::diag::Status write(std::span<const std::byte> data) = 0;
  [[nodiscard]] virtual hefesto::diag::Status flush() { return hefesto::diag::Done{}; }
};

/// The exporter's output stream (hf_ostream): every write is counted
/// against `max_bytes` before it reaches the sink, and the first refusal
/// is kept (later writes fail too).
class HostOStream {
 public:
  HostOStream(ByteSink& sink, std::uint64_t max_bytes) : sink_(sink), max_bytes_(max_bytes) {}

  [[nodiscard]] hefesto::diag::Status write(std::span<const std::byte> data);
  [[nodiscard]] std::uint64_t written() const noexcept { return written_; }
  /// The first failure (PLUGIN-IO-004 or a file error), if any.
  [[nodiscard]] const std::optional<hefesto::diag::Diagnostic>& failure() const noexcept { return failure_; }

 private:
  ByteSink& sink_;
  std::uint64_t max_bytes_;
  std::uint64_t written_ = 0;
  std::optional<hefesto::diag::Diagnostic> failure_;
};

/// An export's output file: bytes go to `<file>.hf-tmp` in the same
/// directory (appended in chunks of up to 1 MiB), which commit() renames
/// over `<file>` and abort() removes, leaving an existing `<file>`
/// unchanged. The destructor aborts an output that was not committed.
class AtomicOutput final : public ByteSink {
 public:
  static constexpr std::size_t kChunkBytes = std::size_t{1} << 20;

  [[nodiscard]] static hefesto::diag::Outcome<std::unique_ptr<AtomicOutput>> create(platform::FileSystem& files,
                                                                         const platform::Path& path);
  ~AtomicOutput() override;
  AtomicOutput(const AtomicOutput&) = delete;
  AtomicOutput& operator=(const AtomicOutput&) = delete;

  [[nodiscard]] hefesto::diag::Status write(std::span<const std::byte> data) override;
  [[nodiscard]] hefesto::diag::Status flush() override;
  [[nodiscard]] hefesto::diag::Status commit();
  void abort() noexcept;

  [[nodiscard]] static platform::Path temporary_path(const platform::Path& path);

 private:
  AtomicOutput(platform::FileSystem& files, platform::Path path)
      : files_(files), path_(std::move(path)), temporary_(temporary_path(path_)) {}

  platform::FileSystem& files_;
  platform::Path path_;
  platform::Path temporary_;
  std::string buffer_;
  bool done_ = false;
};

}  // namespace hefesto::plugin::io
