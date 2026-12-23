// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// AtomicPackageWriter (design D9; Q-TAPEOUT-30, -155, -160).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <system_error>
#include <utility>

#include "hefesto/pdk/sha256.hpp"
#include "hefesto/tapeout/shuttle/package/archive/manifest.hpp"
#include "hefesto/tapeout/shuttle/package/codes.hpp"
#include "hefesto/tapeout/shuttle/package/fs/read.hpp"
#include "hefesto/tapeout/shuttle/profile/validate.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;
namespace fs = std::filesystem;

diag::Diagnostic write_error(const fs::path& path, std::string_view why) {
  return diag::make(codes::kWriteFailed, "cannot write " + path.string() + ": " + std::string{why});
}

diag::Diagnostic symlink_error(const fs::path& path) {
  return diag::make(codes::kSymlink, path.string() + " is a symbolic link; export does not write through one");
}

/// The segments of a '/'-separated relative path.
std::vector<std::string_view> segments(std::string_view path) {
  std::vector<std::string_view> out;
  std::size_t at = 0;
  while (at <= path.size()) {
    const std::size_t end = std::min(path.find('/', at), path.size());
    out.push_back(path.substr(at, end - at));
    at = end + 1;
  }
  return out;
}

/// TAPEOUT-SHUTTLE-303 when `path` exists and is a symbolic link; -304 when
/// it exists and is not a folder while `folder` is wanted.
diag::Status check_component(const fs::path& path, bool folder) {
  std::error_code ec;
  const fs::file_status status = fs::symlink_status(path, ec);
  if (status.type() == fs::file_type::not_found) {
    return diag::Done{};
  }
  if (ec) {
    return write_error(path, ec.message());
  }
  if (fs::is_symlink(status)) {
    return symlink_error(path);
  }
  if (folder && !fs::is_directory(status)) {
    return write_error(path, "a file is in the way of a folder");
  }
  if (!folder && fs::is_directory(status)) {
    return write_error(path, "a folder is in the way of the file");
  }
  return diag::Done{};
}

struct FileCloser {
  void operator()(std::FILE* f) const noexcept { (void)std::fclose(f); }
};

/// Creates `path` exclusively and writes `bytes` into it.
diag::Status write_exclusive(const fs::path& path, std::string_view bytes) {
  std::unique_ptr<std::FILE, FileCloser> file{std::fopen(path.c_str(), "wbx")};
  if (!file) {
    return write_error(path, std::strerror(errno));
  }
  if (!bytes.empty() && std::fwrite(bytes.data(), 1, bytes.size(), file.get()) != bytes.size()) {
    return write_error(path, std::strerror(errno));
  }
  if (std::fflush(file.get()) != 0) {
    return write_error(path, std::strerror(errno));
  }
  return diag::Done{};
}

}  // namespace

// Kept out of line: the shuttle-bench job leaves this function out of the
// export's callgrind count by name and gates hashing by its throughput
// (bench/shuttle/shuttle_bench.py HASH_TOGGLE, Q-TAPEOUT-340).
[[gnu::noinline]] std::string sha256_hex(std::string_view bytes) {
  pdk::Sha256 hash;
  hash.update(bytes);
  return hash.finish_hex();
}

AtomicPackageWriter::AtomicPackageWriter(fs::path folder, ManifestHeader header)
    : folder_(std::move(folder)), header_(std::move(header)) {}

AtomicPackageWriter::~AtomicPackageWriter() {
  for (const fs::path& temporary : temporaries_) {
    std::error_code ec;
    fs::remove(temporary, ec);
  }
}

diag::Status AtomicPackageWriter::check(std::string_view relative_path) const {
  if (auto rule = check_package_path(relative_path); !rule) {
    return diag::make(codes::kPathRule, rule.error().text);
  }
  if (auto top = check_component(folder_, true); !top) {
    return top;
  }
  const std::vector<std::string_view> parts = segments(relative_path);
  fs::path at = folder_;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    at /= std::string{parts[i]};
    if (auto component = check_component(at, i + 1 < parts.size()); !component) {
      return component;
    }
  }
  return diag::Done{};
}

diag::Status AtomicPackageWriter::remove_earlier_manifest() {
  const fs::path manifest = folder_ / kManifestName;
  if (auto component = check_component(manifest, false); !component) {
    return component;
  }
  std::error_code ec;
  fs::remove(manifest, ec);
  if (ec) {
    return write_error(manifest, ec.message());
  }
  return diag::Done{};
}

diag::Status AtomicPackageWriter::write_file(std::string_view relative_path, std::string_view bytes) {
  if (auto checked = check(relative_path); !checked) {
    return checked;
  }
  const fs::path target = folder_ / std::string{relative_path};
  std::error_code ec;
  fs::create_directories(target.parent_path(), ec);
  if (ec) {
    return write_error(target.parent_path(), ec.message());
  }
  // Re-check after creating folders: nothing on the path became a link.
  if (auto checked = check(relative_path); !checked) {
    return checked;
  }
  fs::path temporary = target;
  temporary += std::string{kTemporarySuffix};
  if (auto stale = check_component(temporary, false); !stale) {
    return stale;
  }
  fs::remove(temporary, ec);  // a temporary file of an interrupted run (never a link: checked)
  temporaries_.push_back(temporary);
  if (auto written = write_exclusive(temporary, bytes); !written) {
    return written;
  }
  fs::rename(temporary, target, ec);
  if (ec) {
    return write_error(target, ec.message());
  }
  temporaries_.pop_back();
  return diag::Done{};
}

void AtomicPackageWriter::record(std::string_view relative_path, std::string_view bytes) {
  WrittenFile file{std::string{relative_path}, sha256_hex(bytes), bytes.size()};
  const auto same = [&file](const WrittenFile& w) { return w.path == file.path; };
  if (auto it = std::find_if(written_.begin(), written_.end(), same); it != written_.end()) {
    *it = std::move(file);
    return;
  }
  written_.push_back(std::move(file));
}

diag::Outcome<diag::Done> AtomicPackageWriter::write(std::string_view relative_path, std::string_view bytes) {
  if (relative_path == kManifestName) {
    return diag::make(codes::kPathRule, "package path \"MANIFEST.sha256\" is written by the export itself");
  }
  if (!started_) {
    if (auto removed = remove_earlier_manifest(); !removed) {
      return removed.error();
    }
    started_ = true;
  }
  if (auto written = write_file(relative_path, bytes); !written) {
    return written.error();
  }
  record(relative_path, bytes);
  return diag::Done{};
}

diag::Status AtomicPackageWriter::keep(std::string_view relative_path) {
  if (auto checked = check(relative_path); !checked) {
    return checked;
  }
  const fs::path path = folder_ / std::string{relative_path};
  const std::optional<std::string> bytes = read_whole_file(path);
  if (!bytes) {
    return write_error(path, "cannot read the existing file");
  }
  record(relative_path, *bytes);
  return diag::Done{};
}

diag::Outcome<std::string> AtomicPackageWriter::commit_manifest() {
  auto text = write_manifest(header_, written_);
  if (!text) {
    return text.error();
  }
  if (!started_) {
    if (auto removed = remove_earlier_manifest(); !removed) {
      return removed.error();
    }
    started_ = true;
  }
  if (auto written = write_file(kManifestName, text.value()); !written) {
    return written.error();
  }
  committed_ = true;
  return sha256_hex(text.value());
}

}  // namespace hefesto::tapeout::shuttle
