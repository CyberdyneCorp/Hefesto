// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Atomic plot output files and the default extension rule (capability
// plot-output "Plot output safety and limits", "Plot behaviour with
// magic-compat off"; Q-MISC-53 fix, Q-MISC-55 compat; design D5, D7).
//
// The temporary file is `.<name>.hefesto-tmp-<tag>-<n>` next to the target:
// <tag> is a random per-process tag (the core may not include the process
// API, scripts/check_core_includes.py, so the process id is not available)
// and <n> a per-process counter. It is created exclusively ("wbx"), so two
// plots of the same name never share a temporary file. commit() flushes the
// stream, syncs the file to storage (fcntl F_FULLFSYNC on Apple systems,
// sync_file_range on Linux: <unistd.h>'s fsync is outside what the core may
// include), closes it and renames it onto the target; a write error, an
// interrupt or a destructor without commit() removes the temporary file and
// leaves an existing target unchanged.
//
// Owner: PLOTCMD.

#include "hefesto/plot/io/atomic_file.hpp"

#include <fcntl.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <random>
#include <streambuf>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::plot {

namespace detail {

/// The temporary file: a C stream created with "wbx" (exclusive) and an
/// std::streambuf over it. The put area is a buffer of its own, so the
/// writers' `<<` of single characters and numbers stays inside the buffer
/// instead of a virtual overflow and a locked fputc per character (task 14.1,
/// the plot postscript instruction gate); a failed write of the buffer sets
/// the stream's badbit, and close() reports a failed last write.
struct AtomicStream final : std::streambuf {
  static constexpr std::size_t kBufferBytes = std::size_t{64} * 1024;

  std::FILE* file = nullptr;
  std::vector<char> buffer = std::vector<char>(kBufferBytes);
  std::ostream out{this};

  explicit AtomicStream(std::FILE* f) : file(f) {
    setp(buffer.data(), buffer.data() + buffer.size());
    if (file == nullptr) {
      out.setstate(std::ios::badbit);
    }
  }
  AtomicStream(const AtomicStream&) = delete;
  AtomicStream& operator=(const AtomicStream&) = delete;
  AtomicStream(AtomicStream&&) = delete;
  AtomicStream& operator=(AtomicStream&&) = delete;
  ~AtomicStream() override { close(); }

  /// Writes the buffered characters and closes the C stream; false when the
  /// write or the close (its last flush) failed.
  bool close() noexcept {
    if (file == nullptr) {
      return true;
    }
    const bool drained = drain();
    const bool ok = std::fclose(file) == 0 && drained;
    file = nullptr;
    return ok;
  }

 protected:
  int_type overflow(int_type c) override {
    if (!drain()) {
      return traits_type::eof();
    }
    if (traits_type::eq_int_type(c, traits_type::eof())) {
      return traits_type::not_eof(c);
    }
    *pptr() = traits_type::to_char_type(c);
    pbump(1);
    return c;
  }
  int sync() override { return drain() && file != nullptr && std::fflush(file) == 0 ? 0 : -1; }

 private:
  /// Writes the put area to the C stream and empties it; false on a failed write.
  bool drain() noexcept {
    const auto pending = static_cast<std::size_t>(pptr() - pbase());
    setp(buffer.data(), buffer.data() + buffer.size());
    if (pending == 0) {
      return true;
    }
    return file != nullptr && std::fwrite(buffer.data(), 1, pending, file) == pending;
  }
};

bool sync_unsupported(int error) noexcept {
  // An array, not a chain of ==: ENOTSUP and EOPNOTSUPP are equal on Linux.
  constexpr std::array<int, 5> kUnsupported = {EINVAL, ENOTSUP, EOPNOTSUPP, ENOTTY, ESPIPE};
  return std::find(kUnsupported.begin(), kUnsupported.end(), error) != kUnsupported.end();
}

}  // namespace detail

namespace {

namespace fs = std::filesystem;

constexpr std::string_view kWriteError = "PLOT-IO-001";
constexpr int kCreateAttempts = 8;

std::string process_tag() {
  static const std::string tag = [] {
    std::random_device rd;
    const auto bits = (static_cast<unsigned long long>(rd()) << 32U) ^ rd();
    std::array<char, 17> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "%016llx", bits);
    return std::string{buffer.data()};
  }();
  return tag;
}

fs::path temporary_for(const fs::path& target) {
  static std::atomic<unsigned> counter{0};
  const fs::path dir = target.parent_path();
  const std::string name =
      "." + target.filename().string() + ".hefesto-tmp-" + process_tag() + "-" + std::to_string(counter.fetch_add(1));
  return dir.empty() ? fs::path{name} : dir / name;
}

/// Writes the file's data to storage. A file that cannot be synced (a
/// file system without the operation) is not an error; any other failure
/// is (ENOSPC or EDQUOT on a delayed-allocation file system would otherwise
/// rename a truncated file over the target).
bool sync_to_storage(std::FILE* file) noexcept {
  const int fd = fileno(file);
  if (fd < 0) {
    return false;
  }
#if defined(__APPLE__)
  const int result = fcntl(fd, F_FULLFSYNC);
#elif defined(__linux__)
  const int result =
      sync_file_range(fd, 0, 0, SYNC_FILE_RANGE_WAIT_BEFORE | SYNC_FILE_RANGE_WRITE | SYNC_FILE_RANGE_WAIT_AFTER);
#else
  const int result = 0;
#endif
  return result == 0 || detail::sync_unsupported(errno);
}

/// The file a symbolic link `target` points to (Magic's fopen writes
/// through the link; a rename onto the link would replace the link itself).
fs::path follow_links(fs::path target) {
  constexpr int kMaxLinkHops = 40;
  for (int hop = 0; hop < kMaxLinkHops; ++hop) {
    std::error_code ec;
    if (!fs::is_symlink(target, ec)) {
      return target;
    }
    const fs::path link = fs::read_symlink(target, ec);
    if (ec) {
      return target;
    }
    target = link.is_absolute() ? link : target.parent_path() / link;
  }
  return target;
}

diag::Diagnostic write_error(const fs::path& target, std::string_view what, const std::error_code& ec = {}) {
  std::string text = std::string{what} + " \"" + target.string() + "\"";
  if (ec) {
    text += ": " + ec.message();
  }
  return diag::make(kWriteError, std::move(text));
}

}  // namespace

AtomicFile::AtomicFile() noexcept = default;

AtomicFile::AtomicFile(std::filesystem::path target, std::filesystem::path temporary)
    : target_(std::move(target)), temporary_(std::move(temporary)) {
  std::FILE* file = temporary_.empty() ? nullptr : std::fopen(temporary_.string().c_str(), "wbx");
  file_ = std::make_unique<detail::AtomicStream>(file);
  if (file == nullptr) {
    temporary_.clear();  // not created by us: never removed
  }
}

AtomicFile::AtomicFile(AtomicFile&& other) noexcept
    : target_(std::move(other.target_)),
      temporary_(std::exchange(other.temporary_, {})),
      file_(std::move(other.file_)),
      committed_(other.committed_) {}

AtomicFile& AtomicFile::operator=(AtomicFile&& other) noexcept {
  if (this != &other) {
    discard();
    target_ = std::move(other.target_);
    temporary_ = std::exchange(other.temporary_, {});
    file_ = std::move(other.file_);
    committed_ = other.committed_;
  }
  return *this;
}

AtomicFile::~AtomicFile() { discard(); }

std::ostream& AtomicFile::stream() noexcept {
  if (file_ == nullptr) {
    static thread_local std::ostream null_stream{nullptr};  // badbit: writes go nowhere
    return null_stream;
  }
  return file_->out;
}

void AtomicFile::discard() noexcept {
  if (file_ != nullptr) {
    file_->close();
  }
  if (!committed_ && !temporary_.empty()) {
    std::error_code ignored;
    std::filesystem::remove(temporary_, ignored);
  }
  temporary_.clear();
}

diag::Status AtomicFile::commit() {
  if (committed_ || temporary_.empty() || file_ == nullptr || file_->file == nullptr) {
    return write_error(target_, "cannot write");
  }
  file_->out.flush();
  const bool written = static_cast<bool>(file_->out) && std::ferror(file_->file) == 0 &&
                       std::fflush(file_->file) == 0 && sync_to_storage(file_->file);
  if (!file_->close() || !written) {
    discard();
    return write_error(target_, "cannot write");
  }
  std::error_code ec;
  std::filesystem::rename(temporary_, target_, ec);
  if (ec) {
    discard();
    return write_error(target_, "cannot replace", ec);
  }
  committed_ = true;
  temporary_.clear();
  return diag::Done{};
}

diag::Outcome<AtomicFile> open_atomic(const std::filesystem::path& target_as_typed) {
  if (target_as_typed.empty() || !target_as_typed.has_filename()) {
    return write_error(target_as_typed, "cannot write");
  }
  const fs::path target = follow_links(target_as_typed);
  for (int attempt = 0; attempt < kCreateAttempts; ++attempt) {
    errno = 0;
    AtomicFile file{target, temporary_for(target)};
    if (file.stream()) {
      return file;
    }
    if (errno != EEXIST) {
      break;  // no such directory, no permission: another name does not help
    }
  }
  return write_error(target, "cannot write");
}

std::filesystem::path with_default_extension(const std::filesystem::path& path, std::string_view ext,
                                             bool magic_compat) {
  // Magic tests strchr(fileName, '.') on the whole name as typed
  // (plot/plotPNM.c:819-821); OFF looks only after the last '/'.
  const std::string text = path.string();
  const std::size_t slash = text.rfind('/');
  const std::string_view tested =
      magic_compat || slash == std::string::npos ? std::string_view{text} : std::string_view{text}.substr(slash + 1);
  if (tested.find('.') != std::string_view::npos) {
    return path;
  }
  return fs::path{text + std::string{ext}};
}

}  // namespace hefesto::plot
