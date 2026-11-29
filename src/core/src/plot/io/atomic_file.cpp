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
// and <n> a per-process counter. It is created exclusively, so two plots of
// the same name never share a temporary file. commit() flushes and closes
// the stream, checks it, and renames the temporary file onto the target; a
// write error, an interrupt or a destructor without commit() removes the
// temporary file and leaves an existing target unchanged.
//
// Owner: PLOTCMD.

#include "hefesto/plot/io/atomic_file.hpp"

#include <atomic>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <system_error>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::plot {

namespace {

namespace fs = std::filesystem;

constexpr std::string_view kWriteError = "PLOT-IO-001";
constexpr int kCreateAttempts = 8;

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

fs::path temporary_for(const fs::path& target) {
  static std::atomic<unsigned> counter{0};
  const fs::path dir = target.parent_path();
  const std::string name =
      "." + target.filename().string() + ".hefesto-tmp-" + process_tag() + "-" + std::to_string(counter.fetch_add(1));
  return dir.empty() ? fs::path{name} : dir / name;
}

struct FileCloser {
  void operator()(std::FILE* f) const noexcept { std::fclose(f); }
};

enum class Created : std::uint8_t { yes, taken, failed };

// Creates `path` exclusively ("x": never opens a file another writer made).
Created create_exclusive(const fs::path& path) {
  const std::unique_ptr<std::FILE, FileCloser> file{std::fopen(path.string().c_str(), "wbx")};
  if (file) {
    return Created::yes;
  }
  std::error_code ec;
  return fs::exists(path, ec) ? Created::taken : Created::failed;
}

diag::Diagnostic write_error(const fs::path& target, std::string_view what, const std::error_code& ec = {}) {
  std::string text = std::string{what} + " \"" + target.string() + "\"";
  if (ec) {
    text += ": " + ec.message();
  }
  return diag::make(kWriteError, std::move(text));
}

}  // namespace

AtomicFile::AtomicFile(std::filesystem::path target, std::filesystem::path temporary)
    : target_(std::move(target)), temporary_(std::move(temporary)) {
  if (!temporary_.empty()) {
    out_.open(temporary_, std::ios::binary | std::ios::trunc);
  }
}

AtomicFile::AtomicFile(AtomicFile&& other) noexcept
    : target_(std::move(other.target_)),
      temporary_(std::move(other.temporary_)),
      out_(std::move(other.out_)),
      committed_(other.committed_) {
  other.temporary_.clear();
}

AtomicFile& AtomicFile::operator=(AtomicFile&& other) noexcept {
  if (this != &other) {
    discard();
    target_ = std::move(other.target_);
    temporary_ = std::move(other.temporary_);
    out_ = std::move(other.out_);
    committed_ = other.committed_;
    other.temporary_.clear();
  }
  return *this;
}

AtomicFile::~AtomicFile() { discard(); }

void AtomicFile::discard() noexcept {
  if (out_.is_open()) {
    out_.close();
  }
  if (!committed_ && !temporary_.empty()) {
    std::error_code ignored;
    std::filesystem::remove(temporary_, ignored);
  }
  temporary_.clear();
}

diag::Status AtomicFile::commit() {
  if (committed_ || temporary_.empty()) {
    return write_error(target_, "nothing to commit for");
  }
  out_.flush();
  const bool written = static_cast<bool>(out_);
  out_.close();
  if (!written || out_.fail()) {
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

diag::Outcome<AtomicFile> open_atomic(const std::filesystem::path& target) {
  if (target.empty() || !target.has_filename()) {
    return write_error(target, "cannot write");
  }
  for (int attempt = 0; attempt < kCreateAttempts; ++attempt) {
    fs::path temporary = temporary_for(target);
    switch (create_exclusive(temporary)) {
      case Created::yes: {
        AtomicFile file{target, std::move(temporary)};
        if (!file.stream()) {
          return write_error(target, "cannot write");  // the destructor removes the temporary file
        }
        return file;
      }
      case Created::failed:
        return write_error(target, "cannot write");
      case Created::taken:
        break;  // another writer's name: pick the next one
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
