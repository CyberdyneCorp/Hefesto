// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Target folder rules (design D9; Q-TAPEOUT-30, -160).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/fs/target.hpp"

#include <algorithm>
#include <fstream>
#include <system_error>
#include <utility>

#include "hefesto/tapeout/shuttle/package/archive/manifest.hpp"
#include "hefesto/tapeout/shuttle/package/codes.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;
namespace fs = std::filesystem;

diag::Diagnostic refused(const fs::path& folder, std::string_view why) {
  return diag::make(codes::kTargetRefused, "target folder " + folder.string() + " refused: " + std::string{why});
}

/// The first `limit + 1` bytes of `file` (so a longer file is noticed).
std::string read_bounded(const fs::path& file, std::size_t limit) {
  std::ifstream in(file, std::ios::binary);
  std::string text(limit + 1, '\0');
  in.read(text.data(), static_cast<std::streamsize>(text.size()));
  text.resize(static_cast<std::size_t>(std::max<std::streamsize>(in.gcount(), 0)));
  return text;
}

bool folder_is_empty(const fs::path& folder) {
  std::error_code ec;
  return fs::directory_iterator(folder, ec) == fs::directory_iterator{} && !ec;
}

bool is_template_clone(const fs::path& folder, const TemplateMarker& marker) {
  if (marker.paths.empty()) {
    return false;
  }
  return std::all_of(marker.paths.begin(), marker.paths.end(), [&folder](const std::string& p) {
    std::error_code ec;
    return fs::exists(fs::symlink_status(folder / p, ec)) && !ec;
  });
}

/// The earlier manifest, or the reason it is not one Hefesto wrote.
diag::Outcome<Manifest> earlier_manifest(const fs::path& folder) {
  const fs::path file = folder / kManifestName;
  std::error_code ec;
  const fs::file_status status = fs::symlink_status(file, ec);
  if (ec || !fs::is_regular_file(status)) {
    return diag::make(codes::kManifestLimit, "no regular MANIFEST.sha256");
  }
  const ManifestLimits limits;
  return read_manifest(read_bounded(file, limits.max_bytes), limits);
}

std::vector<std::string> sorted_paths(const Manifest& manifest) {
  std::vector<std::string> paths;
  paths.reserve(manifest.files.size());
  for (const WrittenFile& file : manifest.files) {
    paths.push_back(file.path);
  }
  std::sort(paths.begin(), paths.end());
  return paths;
}

diag::Outcome<TargetInfo> inspect_existing(const fs::path& folder, const ProgramProfile& profile) {
  if (folder_is_empty(folder)) {
    return TargetInfo{TargetKind::empty, {}};
  }
  auto manifest = earlier_manifest(folder);
  if (manifest) {
    return TargetInfo{TargetKind::previous_export, sorted_paths(manifest.value())};
  }
  if (is_template_clone(folder, profile.template_marker)) {
    return TargetInfo{TargetKind::template_clone, {}};
  }
  std::string why = "it is not empty, not a clone of the " + profile.id + " template";
  if (!profile.template_marker.paths.empty()) {
    why += " (no " + profile.template_marker.paths.front() + ")";
  }
  return refused(folder, why + " and holds no Hefesto MANIFEST.sha256 (" + manifest.error().text + ")");
}

}  // namespace

std::string_view target_kind_name(TargetKind kind) noexcept {
  switch (kind) {
    case TargetKind::template_clone:
      return "template clone";
    case TargetKind::previous_export:
      return "previous export";
    case TargetKind::empty:
      break;
  }
  return "empty";
}

diag::Outcome<TargetInfo> inspect_target_info(const fs::path& folder, const ProgramProfile& profile) {
  std::error_code ec;
  const fs::file_status status = fs::symlink_status(folder, ec);
  if (ec || status.type() == fs::file_type::not_found) {
    return TargetInfo{TargetKind::empty, {}};
  }
  if (fs::is_symlink(status)) {
    return diag::make(codes::kSymlink, "target folder " + folder.string() + " is a symbolic link; nothing written");
  }
  if (!fs::is_directory(status)) {
    return refused(folder, "it is not a folder");
  }
  return inspect_existing(folder, profile);
}

diag::Outcome<TargetKind> inspect_target(const fs::path& folder, const ProgramProfile& profile) {
  auto info = inspect_target_info(folder, profile);
  if (!info) {
    return info.error();
  }
  return info.value().kind;
}

}  // namespace hefesto::tapeout::shuttle
