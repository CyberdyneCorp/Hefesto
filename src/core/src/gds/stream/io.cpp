// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Byte sources and sinks (see hefesto/gds/stream/io.hpp). platform::
// FileSystem reads and writes whole files, so a file source holds the file
// in memory (inflated on the fly when it is gzip) and a file sink writes
// the file atomically when it finishes. Owner: GDSR.

#include "hefesto/gds/stream/io.hpp"

#include <algorithm>
#include <array>
#include <string>

#include "hefesto/gds/stream/gzip.hpp"

namespace hefesto::gds {

namespace {

diag::Diagnostic seek_past_end(std::uint64_t offset, std::uint64_t size) {
  return diag::make("GDS-STREAM-003", "Seek to byte " + std::to_string(offset) +
                                          " is past the end of the GDS stream (" + std::to_string(size) + " bytes).");
}

/// Collects the output and replaces the file on finish().
class FileSink final : public ByteSink {
 public:
  FileSink(platform::FileSystem& fs, platform::Path path) : fs_(fs), path_(std::move(path)) {}

  [[nodiscard]] diag::Status write(std::span<const std::byte> bytes) override {
    data_.append(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return diag::Done{};
  }
  [[nodiscard]] std::uint64_t position() const noexcept override { return data_.size(); }
  [[nodiscard]] diag::Status finish() override {
    auto status = fs_.write_atomic(path_, data_);
    data_.clear();
    data_.shrink_to_fit();
    return status;
  }

 private:
  platform::FileSystem& fs_;
  platform::Path path_;
  std::string data_;
};

/// A plain file read in blocks of kBlock through FileSystem::read_range.
/// A read of a block or more goes straight into the caller's buffer.
class FileRangeSource final : public ByteSource {
 public:
  FileRangeSource(platform::FileSystem& fs, platform::Path path, std::uint64_t size)
      : fs_(fs), path_(std::move(path)), size_(size) {}

  [[nodiscard]] diag::Outcome<std::size_t> read(std::span<std::byte> out) override {
    if (out.size() >= kBlock) {
      auto got = fs_.read_range(path_, offset_, out);
      if (got.ok()) {
        offset_ += got.value();
      }
      return got;
    }
    if (offset_ < block_start_ || offset_ >= block_start_ + block_.size()) {
      auto filled = refill();
      if (!filled.ok()) {
        return filled.error();
      }
    }
    const std::size_t at = offset_ - block_start_;  // LP64: no cast (GCC -Wuseless-cast)
    const std::size_t count = std::min(out.size(), block_.size() - at);
    std::copy_n(block_.begin() + static_cast<std::ptrdiff_t>(at), count, out.begin());
    offset_ += count;
    return count;
  }

  [[nodiscard]] std::uint64_t position() const noexcept override { return offset_; }

  [[nodiscard]] diag::Status seek(std::uint64_t offset) override {
    if (offset > size_) {
      return seek_past_end(offset, size_);
    }
    offset_ = offset;
    return diag::Done{};
  }

 private:
  static constexpr std::size_t kBlock = std::size_t{4} << 20;

  /// The block at offset_ (empty at the end of the file).
  diag::Status refill() {
    block_.resize(kBlock);
    auto got = fs_.read_range(path_, offset_, block_);
    if (!got.ok()) {
      block_.clear();
      return got.error();
    }
    block_.resize(got.value());
    block_start_ = offset_;
    return diag::Done{};
  }

  platform::FileSystem& fs_;
  platform::Path path_;
  std::uint64_t size_ = 0;
  std::uint64_t offset_ = 0;
  std::vector<std::byte> block_;
  std::uint64_t block_start_ = 0;
};

}  // namespace

diag::Outcome<std::size_t> MemorySource::read(std::span<std::byte> out) {
  const std::uint64_t left = offset_ < view_.size() ? view_.size() - offset_ : 0;
  const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(left, out.size()));
  std::copy_n(view_.begin() + static_cast<std::ptrdiff_t>(offset_), count, out.begin());
  offset_ += count;
  return count;
}

diag::Status MemorySource::seek(std::uint64_t offset) {
  if (offset > view_.size()) {
    return seek_past_end(offset, view_.size());
  }
  offset_ = offset;
  return diag::Done{};
}

diag::Status MemorySink::write(std::span<const std::byte> bytes) {
  bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
  return diag::Done{};
}

diag::Outcome<std::unique_ptr<ByteSource>> open_source(platform::FileSystem& fs, const platform::Path& path) {
  auto text = fs.read(path);
  if (!text.ok()) {
    return text.error();
  }
  if (!is_gzip(std::as_bytes(std::span{text.value()}))) {
    // A plain file is read in place: no second copy of a large vendor GDS.
    return std::unique_ptr<ByteSource>{MemorySource::from_text(std::move(text.value()))};
  }
  std::vector<std::byte> bytes(text.value().size());
  std::copy_n(reinterpret_cast<const std::byte*>(text.value().data()), bytes.size(), bytes.begin());
  text = std::string{};  // release the copy before inflating
  return make_gzip_source(std::move(bytes));
}

diag::Outcome<std::unique_ptr<ByteSource>> open_streaming_source(platform::FileSystem& fs, const platform::Path& path) {
  if (!fs.ranged_reads()) {
    return open_source(fs, path);
  }
  std::array<std::byte, 2> head{};
  auto got = fs.read_range(path, 0, head);
  if (!got.ok()) {
    return got.error();
  }
  auto size = fs.size(path);
  if (!size.ok()) {
    return size.error();
  }
  if (is_gzip(std::span{head}.first(got.value()))) {
    return open_source(fs, path);
  }
  return std::unique_ptr<ByteSource>{std::make_unique<FileRangeSource>(fs, path, size.value())};
}

diag::Outcome<std::unique_ptr<ByteSink>> open_sink(platform::FileSystem& fs, const platform::Path& path,
                                                    int compress_level) {
  auto file = std::make_unique<FileSink>(fs, path);
  if (compress_level == 0) {
    return std::unique_ptr<ByteSink>{std::move(file)};
  }
  return make_gzip_sink(std::move(file), compress_level);
}

}  // namespace hefesto::gds
