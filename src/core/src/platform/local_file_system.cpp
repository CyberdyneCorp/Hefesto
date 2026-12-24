// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#if !defined(_WIN32)
#include <sys/stat.h>  // mkdir with a mode
#endif
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <system_error>

#include "hefesto/diag/codes.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::platform {

namespace fs = std::filesystem;
using diag::Done;
namespace codes = diag::codes;

namespace {

diag::Diagnostic io_error(std::string_view code, std::string_view what, const Path& path,
                          const std::error_code& ec = {}) {
  std::string text = std::string{what} + " '" + path.generic_string() + "'";
  if (ec) {
    text += ": " + ec.message();
  }
  return diag::make(code, std::move(text));
}

// A random per-process tag, so concurrent processes saving the same file pick
// different temp names (the exclusive create below catches any collision).
std::string process_tag() {
  static const std::string tag = [] {
    std::random_device rd;
    const auto bits = (static_cast<unsigned long long>(rd()) << 32U) ^ rd();
    char buffer[17];
    std::snprintf(buffer, sizeof buffer, "%016llx", bits);
    return std::string{buffer};
  }();
  return tag;
}

constexpr int kPrivateDirectoryAttempts = 16;

/// `<prefix><16 random hex digits>`: a private folder's name.
std::string random_name(std::string_view prefix) {
  std::random_device random;
  const auto bits = (static_cast<unsigned long long>(random()) << 32U) ^ random();
  char suffix[17];
  std::snprintf(suffix, sizeof suffix, "%016llx", bits);
  return std::string{prefix} + suffix;
}

Path temp_sibling(const Path& path) {
  static std::atomic<unsigned> counter{0};
  Path tmp = path;
  tmp += ".tmp-" + process_tag() + "-" + std::to_string(counter.fetch_add(1));
  return tmp;
}

struct FileCloser {
  void operator()(std::FILE* f) const noexcept { std::fclose(f); }
};
using UniqueFile = std::unique_ptr<std::FILE, FileCloser>;

enum class NewFile { written, exists, failed };

// Creates `path` exclusively ("x" mode: never opens a file another writer
// created) and writes what `produce` streams; a partly written file is
// removed.
NewFile write_new_file(const Path& path, const ChunkProducer& produce) {
  UniqueFile file{std::fopen(path.string().c_str(), "wbx")};
  if (!file) {
    std::error_code ec;
    return fs::exists(path, ec) ? NewFile::exists : NewFile::failed;
  }
  std::FILE* out = file.get();
  const ChunkSink sink = [out](std::string_view piece) {
    return std::fwrite(piece.data(), 1, piece.size(), out) == piece.size();
  };
  const bool written = produce(sink);
  if (std::fclose(file.release()) == 0 && written) {
    return NewFile::written;
  }
  std::error_code ignored;
  fs::remove(path, ignored);
  return NewFile::failed;
}

// Writes `data` to a fresh sibling of `path` that no other writer can share.
std::optional<Path> write_temp_sibling(const Path& path, const ChunkProducer& produce) {
  constexpr int kAttempts = 8;
  for (int attempt = 0; attempt < kAttempts; ++attempt) {
    const Path tmp = temp_sibling(path);
    switch (write_new_file(tmp, produce)) {
      case NewFile::written: return tmp;
      case NewFile::failed: return std::nullopt;
      case NewFile::exists: break;  // name taken by another writer: pick another
    }
  }
  return std::nullopt;
}

bool write_file(const Path& path, std::string_view data, std::ios::openmode mode) {
  std::ofstream out(path, std::ios::binary | mode);
  out.write(data.data(), static_cast<std::streamsize>(data.size()));
  out.close();
  return static_cast<bool>(out);
}

// Opens a regular file for reading; the error of read() otherwise.
std::optional<diag::Diagnostic> open_regular(const Path& path, std::ifstream& in) {
  std::error_code ec;
  const fs::file_status status = fs::status(path, ec);
  if (status.type() == fs::file_type::not_found) {
    return io_error(codes::kPlatformNotFound, "no such file", path);
  }
  if (ec) {
    return io_error(codes::kPlatformRead, "cannot read", path, ec);
  }
  // An ifstream opens a directory without error and reads nothing from it.
  if (fs::is_directory(status)) {
    return io_error(codes::kPlatformRead, "not a regular file", path, std::make_error_code(std::errc::is_a_directory));
  }
  if (!fs::is_regular_file(status)) {
    return io_error(codes::kPlatformRead, "not a regular file", path);
  }
  errno = 0;
  in.open(path, std::ios::binary);
  if (!in) {
    const int err = errno;  // the failed open(2)'s reason (Permission denied)
    return io_error(codes::kPlatformRead, "cannot read", path,
                    err != 0 ? std::error_code{err, std::generic_category()} : std::error_code{});
  }
  return std::nullopt;
}

// Copies [offset, offset + out.size()) of `text` into `out`.
std::size_t copy_range(std::string_view text, std::uint64_t offset, std::span<std::byte> out) {
  if (offset >= text.size()) {
    return 0;
  }
  const std::size_t start = offset;  // LP64: no cast (GCC -Wuseless-cast)
  const std::size_t count = std::min(out.size(), text.size() - start);
  std::memcpy(out.data(), text.data() + start, count);
  return count;
}

}  // namespace

StreamRead FileSystem::read_stream(const Path& path) {
  auto text = read(path);
  if (text.ok()) {
    return StreamRead{std::move(text).value(), {}};
  }
  const std::errc reason =
      text.error().code == codes::kPlatformNotFound ? std::errc::no_such_file_or_directory : std::errc::io_error;
  return StreamRead{{}, std::make_error_code(reason)};
}

diag::Outcome<std::string> FileSystem::read_at_most(const Path& path, std::size_t max_bytes) {
  auto text = read(path);
  if (text.ok() && text.value().size() > max_bytes) {
    return std::string{text.value().substr(0, max_bytes)};
  }
  return text;
}

diag::Outcome<std::size_t> FileSystem::read_range(const Path& path, std::uint64_t offset, std::span<std::byte> out) {
  auto text = read(path);
  if (!text.ok()) {
    return text.error();
  }
  return copy_range(text.value(), offset, out);
}

std::optional<fs::file_time_type> FileSystem::modified_time(const Path& /*path*/) {
  return std::nullopt;
}

diag::Outcome<bool> FileSystem::create_directory_new(const Path& directory) {
  if (exists(directory)) {
    return false;
  }
  auto made = create_directories(directory);
  if (!made.ok()) {
    return made.error();
  }
  return true;
}

diag::Outcome<Path> FileSystem::create_private_directory(const Path& parent, std::string_view prefix) {
  for (int attempt = 0; attempt < kPrivateDirectoryAttempts; ++attempt) {
    Path candidate = parent / random_name(prefix);
    auto made = create_directory_new(candidate);
    if (!made.ok()) {
      return made.error();
    }
    if (made.value()) {
      return candidate;
    }
  }
  return io_error(codes::kPlatformDirectory, "cannot create a new folder in", parent);
}

diag::Outcome<std::size_t> LocalFileSystem::read_range(const Path& path, std::uint64_t offset,
                                                       std::span<std::byte> out) {
  std::ifstream in;
  if (auto error = open_regular(path, in)) {
    return *error;
  }
  if (!in.seekg(static_cast<std::streamoff>(offset))) {
    return std::size_t{0};  // past the end
  }
  in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
  if (in.bad()) {
    return io_error(codes::kPlatformRead, "cannot read", path);
  }
  return static_cast<std::size_t>(in.gcount());
}

diag::Outcome<std::string> LocalFileSystem::read_at_most(const Path& path, std::size_t max_bytes) {
  std::ifstream in;
  if (auto error = open_regular(path, in)) {
    return *error;
  }
  constexpr std::size_t kChunk = std::size_t{1} << 16U;  // grows with the file, never past max_bytes
  std::string text;
  while (text.size() < max_bytes && in) {
    const std::size_t old = text.size();
    text.resize(old + std::min(kChunk, max_bytes - old));
    in.read(text.data() + old, static_cast<std::streamsize>(text.size() - old));
    text.resize(old + static_cast<std::size_t>(in.gcount()));
  }
  if (in.bad()) {
    return io_error(codes::kPlatformRead, "cannot read", path);
  }
  return text;
}

StreamRead LocalFileSystem::read_stream(const Path& path) {
  std::error_code ec;
  const fs::file_status status = fs::status(path, ec);
  if (!ec && fs::exists(status) && !fs::is_regular_file(status)) {
    return {};  // a directory, device or FIFO: nothing is read (see the header)
  }
  errno = 0;
  const UniqueFile file{std::fopen(path.string().c_str(), "rb")};
  if (!file) {
    const int err = errno;  // ENOENT, ENOTDIR, EACCES, ... as perror reports it
    return StreamRead{{}, std::error_code{err != 0 ? err : EIO, std::generic_category()}};
  }
  StreamRead out;
  char chunk[1U << 14U];
  std::size_t got = 0;
  while ((got = std::fread(chunk, 1, sizeof chunk, file.get())) > 0) {
    out.text.append(chunk, got);
  }
  if (std::ferror(file.get()) != 0) {
    out.error = std::make_error_code(std::errc::io_error);
  }
  return out;
}

diag::Outcome<std::string> LocalFileSystem::read(const Path& path) {
  std::ifstream in;
  if (auto error = open_regular(path, in)) {
    return *error;
  }
  std::ostringstream buffer;
  if (in.peek() != std::ifstream::traits_type::eof()) {
    buffer << in.rdbuf();  // sets failbit on `buffer` when nothing could be extracted
  }
  if (in.bad() || buffer.fail()) {
    return io_error(codes::kPlatformRead, "cannot read", path);
  }
  return std::move(buffer).str();
}

diag::Status FileSystem::write_atomic_stream(const Path& path, const ChunkProducer& produce) {
  std::string data;
  const ChunkSink gather = [&data](std::string_view piece) {
    data.append(piece);
    return true;
  };
  if (!produce(gather)) {
    return io_error(codes::kPlatformWrite, "cannot write", path);
  }
  return write_atomic(path, data);
}

diag::Status LocalFileSystem::write_atomic(const Path& path, std::string_view data) {
  return write_atomic_stream(path, [data](const ChunkSink& sink) { return sink(data); });
}

diag::Status LocalFileSystem::write_atomic_stream(const Path& path, const ChunkProducer& produce) {
  const std::optional<Path> written = write_temp_sibling(path, produce);
  if (!written) {
    return io_error(codes::kPlatformWrite, "cannot write", path);
  }
  const Path& tmp = *written;
  std::error_code ec;
  fs::rename(tmp, path, ec);
  if (ec) {
    std::error_code ignored;
    fs::remove(tmp, ignored);
    return io_error(codes::kPlatformWrite, "cannot replace", path, ec);
  }
  return Done{};
}

diag::Status FileSystem::write_at(const Path& path, std::uint64_t offset, std::string_view data) {
  auto text = read(path);
  if (!text.ok()) {
    return text.error();
  }
  std::string& bytes = text.value();
  if (offset > bytes.size()) {
    return io_error(codes::kPlatformWrite, "cannot write past the end of", path);
  }
  const std::size_t at = offset;  // the same type on Linux (gcc -Wuseless-cast), unsigned long long on macOS
  bytes.replace(at, std::min(data.size(), bytes.size() - at), data);
  return write_atomic(path, bytes);
}

diag::Status LocalFileSystem::write_at(const Path& path, std::uint64_t offset, std::string_view data) {
  std::error_code ec;
  const auto size = fs::file_size(path, ec);
  if (ec) {
    return io_error(codes::kPlatformNotFound, "no such file", path, ec);
  }
  if (offset > size) {
    return io_error(codes::kPlatformWrite, "cannot write past the end of", path);
  }
  // in | out: opens the existing file without truncating it.
  std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
  file.seekp(static_cast<std::streamoff>(offset));
  file.write(data.data(), static_cast<std::streamsize>(data.size()));
  file.close();
  if (!file) {
    return io_error(codes::kPlatformWrite, "cannot write", path);
  }
  return Done{};
}

diag::Status LocalFileSystem::append(const Path& path, std::string_view data) {
  if (!write_file(path, data, std::ios::app)) {
    return io_error(codes::kPlatformWrite, "cannot append to", path);
  }
  return Done{};
}

bool LocalFileSystem::exists(const Path& path) {
  std::error_code ec;
  return fs::exists(path, ec);
}

diag::Outcome<std::uint64_t> LocalFileSystem::size(const Path& path) {
  std::error_code ec;
  const auto bytes = fs::file_size(path, ec);
  if (ec) {
    return io_error(codes::kPlatformNotFound, "no such file", path, ec);
  }
  const std::uint64_t result = bytes;  // implicit: uintmax_t and uint64_t may be the same type
  return result;
}

diag::Outcome<std::vector<Path>> LocalFileSystem::list(const Path& directory) {
  std::error_code ec;
  fs::directory_iterator it(directory, ec);
  if (ec) {
    return io_error(codes::kPlatformDirectory, "cannot list", directory, ec);
  }
  std::vector<Path> entries;
  for (const auto& entry : it) {
    entries.push_back(entry.path());
  }
  std::sort(entries.begin(), entries.end());
  return entries;
}

diag::Status LocalFileSystem::create_directories(const Path& directory) {
  std::error_code ec;
  fs::create_directories(directory, ec);
  if (ec) {
    return io_error(codes::kPlatformDirectory, "cannot create directory", directory, ec);
  }
  return Done{};
}

diag::Outcome<bool> LocalFileSystem::create_directory_new(const Path& directory) {
  std::error_code ec;
  if (directory.has_parent_path()) {
    fs::create_directories(directory.parent_path(), ec);
    if (ec) {
      return io_error(codes::kPlatformDirectory, "cannot create directory", directory.parent_path(), ec);
    }
  }
  const bool made = fs::create_directory(directory, ec);  // one mkdir: EEXIST answers false
  if (ec) {
    return io_error(codes::kPlatformDirectory, "cannot create directory", directory, ec);
  }
  return made;
}

diag::Outcome<Path> LocalFileSystem::create_private_directory(const Path& parent, std::string_view prefix) {
#if defined(_WIN32)
  return FileSystem::create_private_directory(parent, prefix);
#else
  std::error_code ec;
  fs::create_directories(parent, ec);
  if (ec) {
    return io_error(codes::kPlatformDirectory, "cannot create directory", parent, ec);
  }
  // As mkdtemp(3): one exclusive mkdir with mode 0700 per random name.
  for (int attempt = 0; attempt < kPrivateDirectoryAttempts; ++attempt) {
    Path candidate = parent / random_name(prefix);
    if (::mkdir(candidate.c_str(), S_IRWXU) == 0) {
      return candidate;
    }
    if (errno != EEXIST) {
      return io_error(codes::kPlatformDirectory, "cannot create a private folder", candidate,
                      std::error_code{errno, std::generic_category()});
    }
  }
  return io_error(codes::kPlatformDirectory, "cannot create a new folder in", parent);
#endif
}

diag::Status LocalFileSystem::rename(const Path& from, const Path& to) {
  std::error_code ec;
  fs::rename(from, to, ec);
  if (ec) {
    return io_error(codes::kPlatformWrite, "cannot rename", from, ec);
  }
  return Done{};
}

diag::Status LocalFileSystem::remove(const Path& path) {
  std::error_code ec;
  fs::remove(path, ec);
  if (ec) {
    return io_error(codes::kPlatformDirectory, "cannot remove", path, ec);
  }
  return Done{};
}

std::optional<fs::file_time_type> LocalFileSystem::modified_time(const Path& path) {
  std::error_code ec;
  const fs::file_time_type time = fs::last_write_time(path, ec);
  if (ec) {
    return std::nullopt;
  }
  return time;
}

}  // namespace hefesto::platform
