// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Host byte streams and the atomic export output (see streams.hpp).
// Owner: IO (openspec/changes/m13-plugins design D3, D11).

#include "hefesto/plugin/io/streams.hpp"

#include <algorithm>
#include <charconv>
#include <cstring>
#include <system_error>
#include <utility>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/plugin/io/codes.hpp"

namespace hefesto::plugin::io {

std::uint64_t byte_cap(const app::SettingsStack* settings, std::string_view key, std::uint64_t fallback) {
  if (settings == nullptr) {
    return fallback;
  }
  const auto setting = settings->effective(key);
  if (!setting) {
    return fallback;
  }
  const std::string& text = setting->value;
  std::uint64_t value = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (ec != std::errc{} || end != text.data() + text.size() || value == 0) {
    return fallback;
  }
  return value;
}

// --- FileSource ---------------------------------------------------------

hefesto::diag::Outcome<std::unique_ptr<FileSource>> FileSource::open(platform::FileSystem& files, const platform::Path& path,
                                                            std::uint64_t max_bytes) {
  const auto size = files.size(path);
  if (!size.ok()) {
    return hefesto::diag::make(codes::kFileError, "cannot open \"" + path.generic_string() + "\": " + size.error().text);
  }
  if (size.value() > max_bytes) {
    return hefesto::diag::make(codes::kInputTooLarge, "\"" + path.generic_string() + "\" is " + std::to_string(size.value()) +
                                                 " bytes, more than " + std::string{kImportMaxBytesSetting} + " (" +
                                                 std::to_string(max_bytes) + "); the importer was not called");
  }
  return std::unique_ptr<FileSource>(new FileSource(files, path, size.value()));
}

hefesto::diag::Outcome<std::size_t> FileSource::read_at(std::uint64_t offset, std::span<std::byte> out) {
  if (!bytes_) {
    const std::size_t limit = size_;  // LP64: no cast (GCC -Wuseless-cast)
    auto read = files_.read_at_most(path_, limit);
    if (!read.ok()) {
      return hefesto::diag::make(codes::kFileError, "cannot read \"" + path_.generic_string() + "\": " + read.error().text);
    }
    bytes_ = std::move(read).value();
  }
  if (offset >= bytes_->size()) {
    return std::size_t{0};
  }
  const std::size_t start = offset;  // LP64: no cast (GCC -Wuseless-cast)
  const std::size_t count = std::min(out.size(), bytes_->size() - start);
  std::memcpy(out.data(), bytes_->data() + offset, count);
  return count;
}

// --- HostIStream --------------------------------------------------------

hefesto::diag::Outcome<std::size_t> HostIStream::read(std::span<std::byte> out) {
  auto count = source_.read_at(position_, out);
  if (count.ok()) {
    position_ += count.value();
  }
  return count;
}

bool HostIStream::seek(std::uint64_t offset) noexcept {
  if (offset > source_.size()) {
    return false;
  }
  position_ = offset;
  return true;
}

// --- HostOStream --------------------------------------------------------

hefesto::diag::Status HostOStream::write(std::span<const std::byte> data) {
  if (failure_) {
    return *failure_;
  }
  if (data.size() > max_bytes_ - written_) {
    failure_ = hefesto::diag::make(codes::kOutputTooLarge, "the export output passed " + std::string{kExportMaxBytesSetting} +
                                                      " (" + std::to_string(max_bytes_) + " bytes); the export failed");
    return *failure_;
  }
  if (auto status = sink_.write(data); !status.ok()) {
    failure_ = status.error();
    return status;
  }
  written_ += data.size();
  return hefesto::diag::Done{};
}

// --- AtomicOutput -------------------------------------------------------

platform::Path AtomicOutput::temporary_path(const platform::Path& path) {
  platform::Path temporary = path;
  temporary += ".hf-tmp";
  return temporary;
}

hefesto::diag::Outcome<std::unique_ptr<AtomicOutput>> AtomicOutput::create(platform::FileSystem& files,
                                                                  const platform::Path& path) {
  std::unique_ptr<AtomicOutput> output(new AtomicOutput(files, path));
  // A stale temporary file from an interrupted export is replaced.
  if (auto status = files.write_atomic(output->temporary_, {}); !status.ok()) {
    output->done_ = true;  // nothing to remove
    return hefesto::diag::make(codes::kFileError,
                      "cannot write \"" + output->temporary_.generic_string() + "\": " + status.error().text);
  }
  return output;
}

AtomicOutput::~AtomicOutput() {
  abort();
}

hefesto::diag::Status AtomicOutput::write(std::span<const std::byte> data) {
  const auto* bytes = reinterpret_cast<const char*>(data.data());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  buffer_.append(bytes, data.size());
  if (buffer_.size() >= kChunkBytes) {
    return flush();
  }
  return hefesto::diag::Done{};
}

hefesto::diag::Status AtomicOutput::flush() {
  if (buffer_.empty()) {
    return hefesto::diag::Done{};
  }
  auto status = files_.append(temporary_, buffer_);
  buffer_.clear();
  if (!status.ok()) {
    return hefesto::diag::make(codes::kFileError,
                      "cannot write \"" + temporary_.generic_string() + "\": " + status.error().text);
  }
  return hefesto::diag::Done{};
}

hefesto::diag::Status AtomicOutput::commit() {
  if (auto status = flush(); !status.ok()) {
    abort();
    return status;
  }
  if (auto status = files_.rename(temporary_, path_); !status.ok()) {
    abort();
    return hefesto::diag::make(codes::kFileError, "cannot replace \"" + path_.generic_string() + "\": " + status.error().text);
  }
  done_ = true;
  return hefesto::diag::Done{};
}

void AtomicOutput::abort() noexcept {
  if (done_) {
    return;
  }
  done_ = true;
  buffer_.clear();
  try {
    (void)files_.remove(temporary_);
  } catch (...) {  // NOLINT(bugprone-empty-catch): a destructor path never throws
  }
}

}  // namespace hefesto::plugin::io
