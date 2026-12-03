// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The project profile source (Q-TAPEOUT-22, Q-TAPEOUT-24; design D5):
// <project>/shuttle/profiles/*.json, at most 64 files in file-name order;
// each failing profile is reported once and skipped.
//
// Owner: PROFILE.

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "hefesto/tapeout/shuttle/profile/codes.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = profile_codes;
namespace fs = std::filesystem;

/// The regular `*.json` files of `dir`, sorted by name; empty when `dir` is
/// missing or unreadable. The listing stops after `kMaxListed` + 1 files,
/// so a folder of any size costs a bounded scan.
std::vector<fs::path> json_files(const fs::path& dir) {
  std::vector<fs::path> out;
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) {
    return out;
  }
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end && out.size() <= ProjectProfileSource::kMaxListed;
       it.increment(ec)) {
    if (it->path().extension() == ".json" && it->is_regular_file(ec)) {
      out.push_back(it->path());
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

}  // namespace

ProjectProfileSource::ProjectProfileSource(const fs::path& project_dir, const pdk::Catalog* catalog,
                                           std::size_t max_files) {
  const fs::path dir = project_dir / "shuttle" / "profiles";
  std::vector<fs::path> files = json_files(dir);
  const bool truncated = files.size() > kMaxListed;
  files.resize(std::min(files.size(), kMaxListed));
  for (std::size_t i = 0; i < files.size() && i < max_files; ++i) {
    read_file(files[i], catalog);
  }
  if (truncated || files.size() > max_files) {
    const std::string count = truncated ? "more than " + std::to_string(kMaxListed) : std::to_string(files.size());
    report(diag::make(codes::kProjectFileLimit,
                      "project profile limit exceeded: " + count + " files in " + dir.generic_string() +
                          ", only the first " + std::to_string(max_files) + " are read",
                      diag::SourceLocation{dir.generic_string(), 0}));
  }
}

void ProjectProfileSource::read_file(const fs::path& file, const pdk::Catalog* catalog) {
  const std::string location = file.generic_string();
  const ProfileLimits limits;
  std::error_code ec;
  const auto size = fs::file_size(file, ec);
  if (!ec && size > limits.max_bytes) {
    report(diag::make(codes::kSizeLimit,
                      "profile size limit exceeded: " + std::to_string(size) + " bytes, at most " +
                          std::to_string(limits.max_bytes),
                      diag::SourceLocation{location, 0}));
    return;
  }
  std::ifstream in(file, std::ios::binary);
  std::string text(limits.max_bytes + 1, '\0');
  if (in) {
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
  }
  if (ec || !in.is_open() || in.bad()) {
    report(diag::make(codes::kProjectRead, "cannot read project profile " + location,
                      diag::SourceLocation{location, 0}));
    return;
  }
  text.resize(static_cast<std::size_t>(in.gcount()));
  add_document(text, ProfileOrigin::project, location, catalog);
}

}  // namespace hefesto::tapeout::shuttle
