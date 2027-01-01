// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The POSIX file-versions service (capability hefesto-collaboration-and-diff
// "Document sync"; Q-COLLAB-20; openspec/changes/m10-diff-collab task 8.1,
// design D10): files changed by size, by modification time only and by
// content.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <string_view>

#include "hefesto/platform_posix/file_versions.hpp"

namespace fs = std::filesystem;

#define SYNC_TAGS "[cap:hefesto-collaboration-and-diff][req:Document sync]"

namespace {

struct TempFile {
  TempFile() : path(fs::temp_directory_path() / ("hefesto-stamp-" + std::to_string(std::random_device{}()) + ".mag")) {}
  ~TempFile() {
    std::error_code ignored;
    fs::remove(path, ignored);
  }
  /// Writes `text` with the modification time `at`.
  void write(std::string_view text, fs::file_time_type at) const {
    std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
    fs::last_write_time(path, at);
  }
  fs::path path;
};

const fs::file_time_type kThen = fs::file_time_type::clock::now() - std::chrono::hours{1};

}  // namespace

TEST_CASE("a file's stamp is its size, time and content hash", SYNC_TAGS) {
  const auto versions = hefesto::platform_posix::make_file_versions();
  const TempFile file;
  CHECK_FALSE(versions->stamp(file.path).exists);
  file.write("abc", kThen);
  const auto stamp = versions->stamp(file.path);
  CHECK(stamp.exists);
  CHECK(stamp.size == 3);
  CHECK(stamp.modified_ns > 0);
  CHECK(stamp.sha256 == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(versions->unresolved_conflicts(file.path).empty());
}

TEST_CASE("a change on disk is seen by size and by content, not by time alone", SYNC_TAGS) {
  const auto versions = hefesto::platform_posix::make_file_versions();
  const TempFile file;
  file.write("abc", kThen);
  const auto loaded = versions->stamp(file.path);
  CHECK_FALSE(versions->changed_since_load(file.path, loaded));

  file.write("abcd", kThen);  // another size, the same time
  CHECK(versions->changed_since_load(file.path, loaded));

  file.write("abc", kThen + std::chrono::seconds{5});  // rewritten with the same bytes
  CHECK_FALSE(versions->changed_since_load(file.path, loaded));

  file.write("abd", kThen + std::chrono::seconds{5});  // the same size, other bytes
  CHECK(versions->changed_since_load(file.path, loaded));

  file.write("abd", kThen + std::chrono::milliseconds{1});  // a time that differs by less than a second
  CHECK(versions->changed_since_load(file.path, loaded));

  fs::remove(file.path);  // nothing would be overwritten
  CHECK_FALSE(versions->changed_since_load(file.path, loaded));

  // A file that did not exist when it was stamped.
  const auto absent = versions->stamp(file.path);
  CHECK_FALSE(versions->changed_since_load(file.path, absent));
  file.write("new", kThen);
  CHECK(versions->changed_since_load(file.path, absent));
}
