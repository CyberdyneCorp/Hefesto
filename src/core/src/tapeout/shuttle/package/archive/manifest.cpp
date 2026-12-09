// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// MANIFEST.sha256 writer and bounded reader (design D9, D12; Q-TAPEOUT-24,
// -30).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/archive/manifest.hpp"

#include <algorithm>
#include <charconv>
#include <set>
#include <utility>

#include "hefesto/tapeout/shuttle/package/codes.hpp"
#include "hefesto/tapeout/shuttle/profile/validate.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;

bool is_hex_digest(std::string_view text) {
  return text.size() == 64 && std::all_of(text.begin(), text.end(), [](char c) {
           return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
         });
}

diag::Diagnostic manifest_error(std::size_t line, std::string_view why) {
  return diag::make(codes::kManifestLimit, "MANIFEST.sha256 line " + std::to_string(line) + ": " + std::string{why});
}

diag::Outcome<ManifestHeader> parse_header(std::string_view line) {
  if (!line.starts_with(kManifestHeaderPrefix)) {
    return manifest_error(1, "not a Hefesto manifest header");
  }
  const std::string_view rest = line.substr(kManifestHeaderPrefix.size());
  const std::size_t at = rest.rfind('@');
  if (at == std::string_view::npos || at == 0) {
    return manifest_error(1, "the header names no <profile>@<version>");
  }
  ManifestHeader header;
  header.profile_id = std::string{rest.substr(0, at)};
  const std::string_view number = rest.substr(at + 1);
  const auto [end, ec] = std::from_chars(number.data(), number.data() + number.size(), header.profile_version);
  if (ec != std::errc{} || end != number.data() + number.size()) {
    return manifest_error(1, "the header's version is not a number");
  }
  return header;
}

diag::Outcome<WrittenFile> parse_line(std::string_view line, std::size_t number) {
  if (line.size() < 67 || line.substr(64, 2) != "  " || !is_hex_digest(line.substr(0, 64))) {
    return manifest_error(number, "not `<sha256>  <path>`");
  }
  WrittenFile file;
  file.sha256 = std::string{line.substr(0, 64)};
  file.path = std::string{line.substr(66)};
  if (auto checked = check_package_path(file.path); !checked) {
    return manifest_error(number, checked.error().text);
  }
  return file;
}

/// The lines of `text` split on LF (a final empty piece dropped).
std::vector<std::string_view> split_lines(std::string_view text) {
  std::vector<std::string_view> lines;
  std::size_t at = 0;
  while (at < text.size()) {
    const std::size_t end = text.find('\n', at);
    if (end == std::string_view::npos) {
      lines.push_back(text.substr(at));
      break;
    }
    lines.push_back(text.substr(at, end - at));
    at = end + 1;
  }
  return lines;
}

}  // namespace

diag::Outcome<std::string> write_manifest(const ManifestHeader& header, std::span<const WrittenFile> files) {
  std::vector<const WrittenFile*> sorted;
  sorted.reserve(files.size());
  for (const WrittenFile& file : files) {
    if (file.path.find_first_of("\n\r") != std::string::npos) {
      return diag::make(codes::kPathRule, "package path \"" + file.path + "\" holds a line end");
    }
    sorted.push_back(&file);
  }
  std::sort(sorted.begin(), sorted.end(), [](const WrittenFile* a, const WrittenFile* b) { return a->path < b->path; });
  std::string text = std::string{kManifestHeaderPrefix} + header.profile_id + "@" +
                     std::to_string(header.profile_version) + "\n";
  for (const WrittenFile* file : sorted) {
    text += file->sha256 + "  " + file->path + "\n";
  }
  return text;
}

diag::Outcome<Manifest> read_manifest(std::string_view text, const ManifestLimits& limits) {
  if (text.size() > limits.max_bytes) {
    return diag::make(codes::kManifestLimit,
                      "MANIFEST.sha256 is larger than " + std::to_string(limits.max_bytes) + " bytes");
  }
  const std::vector<std::string_view> lines = split_lines(text);
  if (lines.size() > limits.max_lines) {
    return diag::make(codes::kManifestLimit,
                      "MANIFEST.sha256 has more than " + std::to_string(limits.max_lines) + " lines");
  }
  if (lines.empty()) {
    return manifest_error(1, "empty file");
  }
  auto header = parse_header(lines.front());
  if (!header) {
    return header.error();
  }
  Manifest manifest{std::move(header).value(), {}};
  std::set<std::string_view> paths;
  for (std::size_t i = 1; i < lines.size(); ++i) {
    auto file = parse_line(lines[i], i + 1);
    if (!file) {
      return file.error();
    }
    if (!paths.insert(lines[i].substr(66)).second) {
      return manifest_error(i + 1, "the path is listed twice");
    }
    manifest.files.push_back(std::move(file).value());
  }
  return manifest;
}

}  // namespace hefesto::tapeout::shuttle
