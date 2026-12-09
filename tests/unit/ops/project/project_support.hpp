// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Test helpers of the PROJECT workstream (m13-operations tasks 10.1-10.4):
// a temporary folder, file helpers, a scripted PdkVersions, a file system
// that fails after a number of writes, and user-template builders.
//
// Owner: PROJECT.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/ops/project/project.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::test::ops {

inline constexpr std::string_view kOpenPdksPin = "5740c4a81c42f9fe4af5ef2ee258a99151053d28";
inline constexpr std::string_view kIhpPin = "5e6d592e4002946a4616f798c357f0f3c06cf3b6";

class TempDir {
 public:
  TempDir() {
    std::random_device rd;
    path_ = std::filesystem::temp_directory_path() /
            ("hefesto-ops-test-" + std::to_string(rd()) + std::to_string(rd()));
    std::filesystem::create_directories(path_);
    path_ = std::filesystem::canonical(path_);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
  ~TempDir() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
  }
  [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

 private:
  std::filesystem::path path_;
};

inline void write_file(const std::filesystem::path& path, std::string_view text) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out{path, std::ios::binary | std::ios::trunc};
  out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

inline std::string read_file(const std::filesystem::path& path) {
  std::ifstream in{path, std::ios::binary};
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

/// Every regular file below `root`, relative, sorted.
inline std::vector<std::string> tree_files(const std::filesystem::path& root) {
  std::vector<std::string> out;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
    if (entry.is_regular_file()) {
      out.push_back(std::filesystem::relative(entry.path(), root).generic_string());
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

/// Direct children of `folder`, by name, sorted.
inline std::vector<std::string> children(const std::filesystem::path& folder) {
  std::vector<std::string> out;
  for (const auto& entry : std::filesystem::directory_iterator(folder)) {
    out.push_back(entry.path().filename().string());
  }
  std::sort(out.begin(), out.end());
  return out;
}

/// A scripted PDK manager: the three built-in variants' families, and the
/// installs the test lists.
class FakePdks final : public hefesto::ops::project::PdkVersions {
 public:
  explicit FakePdks(std::vector<hefesto::ops::project::InstalledPdk> installed = pinned())
      : installed_(std::move(installed)) {}

  [[nodiscard]] diag::Outcome<std::string> resolve_variant(std::string_view name) const override {
    for (const auto& [family, variant] : kVariants) {
      if (name == family || name == variant) {
        return std::string{variant};
      }
    }
    return diag::make("PDK-CATALOG-001", "unknown PDK " + std::string{name});
  }
  [[nodiscard]] diag::Outcome<std::vector<hefesto::ops::project::InstalledPdk>> installed() const override {
    return installed_;
  }

  /// The pinned versions of the reference data sets, one per variant, none enabled.
  static std::vector<hefesto::ops::project::InstalledPdk> pinned() {
    return {{"sky130", "sky130A", std::string{kOpenPdksPin}, {}, false},
            {"gf180mcu", "gf180mcuD", std::string{kOpenPdksPin}, {}, false},
            {"ihp-sg13", "ihp-sg13g2", std::string{kIhpPin}, {}, false}};
  }

 private:
  static constexpr std::pair<std::string_view, std::string_view> kVariants[] = {
      {"sky130", "sky130A"}, {"gf180mcu", "gf180mcuD"}, {"ihp-sg13", "ihp-sg13g2"}};
  std::vector<hefesto::ops::project::InstalledPdk> installed_;
};

/// LocalFileSystem whose write_atomic fails from the `fail_at`-th call on
/// (1-based; 0 = never): the "interrupted creation" of task 10.3.
class FailingFileSystem final : public platform::FileSystem {
 public:
  explicit FailingFileSystem(std::size_t fail_at) : fail_at_(fail_at) {}

  [[nodiscard]] std::size_t writes() const noexcept { return writes_; }

  diag::Outcome<std::string> read(const platform::Path& path) override { return local_.read(path); }
  diag::Status write_atomic(const platform::Path& path, std::string_view data) override {
    ++writes_;
    if (fail_at_ != 0 && writes_ >= fail_at_) {
      return diag::make("PLATFORM-IO-002", "injected write failure on " + path.string());
    }
    return local_.write_atomic(path, data);
  }
  diag::Status append(const platform::Path& path, std::string_view data) override { return local_.append(path, data); }
  bool exists(const platform::Path& path) override { return local_.exists(path); }
  diag::Outcome<std::uint64_t> size(const platform::Path& path) override { return local_.size(path); }
  diag::Outcome<std::vector<platform::Path>> list(const platform::Path& directory) override {
    return local_.list(directory);
  }
  diag::Status create_directories(const platform::Path& directory) override {
    return local_.create_directories(directory);
  }
  diag::Outcome<bool> create_directory_new(const platform::Path& directory) override {
    return local_.create_directory_new(directory);
  }
  diag::Status rename(const platform::Path& from, const platform::Path& to) override { return local_.rename(from, to); }
  diag::Status remove(const platform::Path& path) override { return local_.remove(path); }

 private:
  platform::LocalFileSystem local_;
  std::size_t fail_at_;
  std::size_t writes_ = 0;
};

/// A user template folder `<root>/<id>/` with `template.json` (built from
/// `files_json`, the JSON array of the "files" member) and the given files.
inline std::filesystem::path make_user_template(const std::filesystem::path& root, std::string_view id,
                                                std::string_view files_json,
                                                const std::vector<std::pair<std::string, std::string>>& files = {
                                                    {"top.mag", "magic\ntech sky130A\n<< end >>\n"}}) {
  const auto folder = root / std::string{id};
  write_file(folder / "template.json",
             std::string{"{\"format\":\"hefesto-template/1\",\"id\":\""} + std::string{id} +
                 "\",\"kind\":\"empty-layout\",\"pdk\":{\"family\":\"sky130\",\"variants\":[\"sky130A\"]},"
                 "\"top_cell\":\"{name}\",\"files\":" +
                 std::string{files_json} + "}");
  for (const auto& [name, text] : files) {
    write_file(folder / name, text);
  }
  return folder;
}

}  // namespace hefesto::test::ops
