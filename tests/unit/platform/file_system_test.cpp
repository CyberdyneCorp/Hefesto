// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// LocalFileSystem read errors carry the OS reason (capability
// hefesto-architecture "Platform services abstraction"; M7 tasks.md 10.6).
// Owner: PLATFORM.

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <filesystem>
#include <random>
#include <span>
#include <string>
#include <system_error>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

#include "hefesto/diag/codes.hpp"
#include "hefesto/platform/file_system.hpp"

namespace platform = hefesto::platform;
namespace codes = hefesto::diag::codes;
namespace fs = std::filesystem;

#define FS_TAGS "[cap:hefesto-architecture][req:Platform services abstraction]"

namespace {

class ScratchDir {
 public:
  ScratchDir() {
    std::random_device rd;
    path_ = fs::temp_directory_path() / ("hefesto-fs-test-" + std::to_string(rd()));
    fs::create_directories(path_);
  }
  ScratchDir(const ScratchDir&) = delete;
  ScratchDir& operator=(const ScratchDir&) = delete;
  ~ScratchDir() {
    std::error_code ec;
    fs::permissions(path_ / "locked", fs::perms::owner_all, ec);
    fs::remove_all(path_, ec);
  }
  [[nodiscard]] const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

std::string reason(std::errc e) {
  return std::make_error_code(e).message();
}

}  // namespace

TEST_CASE("a local read of a directory ends in the OS text 'Is a directory'", FS_TAGS) {
  ScratchDir dir;
  platform::LocalFileSystem local;
  for (const auto& result : {local.read(dir.path()), local.read_at_most(dir.path(), 10)}) {
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().code == codes::kPlatformRead);
    CHECK(result.error().text == "not a regular file '" + dir.path().generic_string() + "': " +
                                     reason(std::errc::is_a_directory));
  }
}

TEST_CASE("a local read of a file without read permission ends in the OS text", FS_TAGS) {
  if (::geteuid() == 0) {
    SKIP("root reads any file");
  }
  ScratchDir dir;
  platform::LocalFileSystem local;
  const fs::path file = dir.path() / "locked";
  REQUIRE(local.write_atomic(file, "x=1\n").ok());
  fs::permissions(file, fs::perms::none);
  const auto result = local.read(file);
  REQUIRE_FALSE(result.ok());
  CHECK(result.error().code == codes::kPlatformRead);
  CHECK(result.error().text == "cannot read '" + file.generic_string() + "': " + reason(std::errc::permission_denied));
  const platform::StreamRead stream = local.read_stream(file);
  CHECK(stream.error == std::make_error_code(std::errc::permission_denied));
  CHECK(stream.text.empty());
}

TEST_CASE("a stream read gives the text or the errno of the failed fopen", FS_TAGS) {
  ScratchDir dir;
  platform::LocalFileSystem local;
  platform::MemoryFileSystem memory;
  for (platform::FileSystem* fs : {static_cast<platform::FileSystem*>(&local), static_cast<platform::FileSystem*>(&memory)}) {
    REQUIRE(fs->write_atomic(dir.path() / "syms", "a=1\nb=2\n").ok());
    const platform::StreamRead ok = fs->read_stream(dir.path() / "syms");
    CHECK_FALSE(ok.error);
    CHECK(ok.text == "a=1\nb=2\n");
    const auto missing = fs->read_stream(dir.path() / "nope");
    CHECK(missing.error == std::make_error_code(std::errc::no_such_file_or_directory));
    CHECK(fs->read(dir.path() / "nope").error().text == "no such file '" + (dir.path() / "nope").generic_string() + "'");
    // fopen opens a directory and reads nothing from it: no error.
    const auto folder = fs->read_stream(dir.path());
    CHECK_FALSE(folder.error);
    CHECK(folder.text.empty());
  }
  // A path through a plain file: fopen's ENOTDIR, not ENOENT.
  const auto through = local.read_stream(dir.path() / "syms" / "x");
  CHECK(through.error == std::make_error_code(std::errc::not_a_directory));
}

TEST_CASE("a stream read of a FIFO does not wait for a writer", FS_TAGS) {
  ScratchDir dir;
  const fs::path fifo = dir.path() / "pipe";
  REQUIRE(::mkfifo(fifo.c_str(), 0600) == 0);
  platform::LocalFileSystem local;
  const auto read = local.read_stream(fifo);
  CHECK_FALSE(read.error);
  CHECK(read.text.empty());
}

namespace {

/// A file system with only the required members, so read_range() is the
/// default (whole read, then the range).
class WholeReadFileSystem final : public platform::FileSystem {
 public:
  hefesto::diag::Outcome<std::string> read(const platform::Path& p) override { return base.read(p); }
  hefesto::diag::Status write_atomic(const platform::Path& p, std::string_view d) override {
    return base.write_atomic(p, d);
  }
  hefesto::diag::Status append(const platform::Path& p, std::string_view d) override { return base.append(p, d); }
  bool exists(const platform::Path& p) override { return base.exists(p); }
  hefesto::diag::Outcome<std::uint64_t> size(const platform::Path& p) override { return base.size(p); }
  hefesto::diag::Outcome<std::vector<platform::Path>> list(const platform::Path& d) override { return base.list(d); }
  hefesto::diag::Status create_directories(const platform::Path& d) override { return base.create_directories(d); }
  hefesto::diag::Status rename(const platform::Path& a, const platform::Path& b) override { return base.rename(a, b); }
  hefesto::diag::Status remove(const platform::Path& p) override { return base.remove(p); }

  platform::MemoryFileSystem base;
};

std::string range_of(platform::FileSystem& files, const platform::Path& path, std::uint64_t offset, std::size_t count) {
  std::string out(count, '\0');
  const auto got = files.read_range(path, offset, std::as_writable_bytes(std::span{out}));
  REQUIRE(got.ok());
  out.resize(got.value());
  return out;
}

}  // namespace

TEST_CASE("a ranged read copies the bytes from an offset, fewer at the end and none past it", FS_TAGS) {
  ScratchDir dir;
  platform::LocalFileSystem local;
  platform::MemoryFileSystem memory;
  WholeReadFileSystem whole;
  CHECK(local.ranged_reads());
  CHECK(memory.ranged_reads());
  CHECK_FALSE(whole.ranged_reads());
  for (platform::FileSystem* files : {static_cast<platform::FileSystem*>(&local), static_cast<platform::FileSystem*>(&memory),
                                      static_cast<platform::FileSystem*>(&whole)}) {
    const fs::path file = dir.path() / "data.bin";
    REQUIRE(files->write_atomic(file, "0123456789").ok());
    CHECK(range_of(*files, file, 0, 4) == "0123");
    CHECK(range_of(*files, file, 3, 4) == "3456");
    CHECK(range_of(*files, file, 8, 4) == "89");
    CHECK(range_of(*files, file, 10, 4).empty());
    CHECK(range_of(*files, file, 50, 4).empty());
    std::array<std::byte, 4> out{};
    const auto missing = files->read_range(dir.path() / "nope", 0, out);
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().code == codes::kPlatformNotFound);
  }
  std::array<std::byte, 4> out{};
  const auto folder = local.read_range(dir.path(), 0, out);
  REQUIRE_FALSE(folder.ok());
  CHECK(folder.error().code == codes::kPlatformRead);
}

// Q-SIM-40: result.raw is written while its run lasts, its header written
// over the first one at the end. write_at overwrites the range, grows the
// file past its end, and refuses a missing file or an offset past the end.
TEST_CASE("a positioned write overwrites the range and keeps the other bytes", FS_TAGS) {
  ScratchDir dir;
  platform::LocalFileSystem local;
  platform::MemoryFileSystem memory;
  WholeReadFileSystem whole;
  CHECK(local.positioned_writes());
  CHECK(memory.positioned_writes());
  CHECK_FALSE(whole.positioned_writes());  // the default reads and rewrites the file
  for (platform::FileSystem* files : {static_cast<platform::FileSystem*>(&local), static_cast<platform::FileSystem*>(&memory),
                                      static_cast<platform::FileSystem*>(&whole)}) {
    const fs::path file = dir.path() / "part.bin";
    REQUIRE(files->write_atomic(file, "0123456789").ok());
    REQUIRE(files->write_at(file, 0, "ab").ok());
    REQUIRE(files->write_at(file, 4, "XY").ok());
    CHECK(files->read(file).value() == "ab23XY6789");
    REQUIRE(files->write_at(file, 8, "uvwz").ok());  // grows the file
    CHECK(files->read(file).value() == "ab23XY67uvwz");
    REQUIRE(files->write_at(file, 12, "!").ok());  // at the end: appends
    CHECK(files->read(file).value() == "ab23XY67uvwz!");
    const auto past = files->write_at(file, 20, "?");
    REQUIRE_FALSE(past.ok());
    CHECK(past.error().code == codes::kPlatformWrite);
    CHECK(files->read(file).value() == "ab23XY67uvwz!");
    const auto missing = files->write_at(dir.path() / "nope", 0, "x");
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().code == codes::kPlatformNotFound);
    CHECK_FALSE(files->exists(dir.path() / "nope"));
    REQUIRE(files->remove(file).ok());
  }
}

// Shuttle export review (m13 round 3): the seal-ring files went to a fixed
// /tmp folder that every export and user shared. A private folder is a new
// one per call, mode 0700 on the local disk.
TEST_CASE("a private folder is new per call and only its owner opens it", FS_TAGS) {
  ScratchDir dir;
  platform::LocalFileSystem local;
  const auto first = local.create_private_directory(dir.path() / "cache", "run-");
  const auto second = local.create_private_directory(dir.path() / "cache", "run-");
  REQUIRE(first.ok());
  REQUIRE(second.ok());
  CHECK(first.value() != second.value());
  CHECK(first.value().parent_path() == dir.path() / "cache");
  CHECK(first.value().filename().string().rfind("run-", 0) == 0);
  CHECK(fs::is_directory(first.value()));
  const fs::perms perms = fs::status(first.value()).permissions();
  CHECK((perms & fs::perms::all) == fs::perms::owner_all);
}

TEST_CASE("the default private folder claims a new name through create_directory_new", FS_TAGS) {
  platform::MemoryFileSystem memory;
  const auto first = memory.create_private_directory("/cache", "run-");
  const auto second = memory.create_private_directory("/cache", "run-");
  REQUIRE(first.ok());
  REQUIRE(second.ok());
  CHECK(first.value() != second.value());
  CHECK(memory.exists(first.value()));
  CHECK(first.value().filename().string().rfind("run-", 0) == 0);
}

// M9 R10 (sim-bench): result.raw is streamed into the file piece by piece;
// a producer that gives up leaves the old file and no temporary behind.
TEST_CASE("a streamed atomic write writes the pieces or keeps the old file", FS_TAGS) {
  ScratchDir dir;
  const fs::path file = dir.path() / "result.raw";
  for (const bool local : {true, false}) {
    platform::LocalFileSystem local_fs;
    platform::MemoryFileSystem memory_fs;
    platform::FileSystem& files = local ? static_cast<platform::FileSystem&>(local_fs) : memory_fs;
    if (!local) {
      REQUIRE(files.create_directories(dir.path()).ok());
    }
    REQUIRE(files.write_atomic(file, "old").ok());
    const auto pieces = [](const platform::ChunkSink& sink) { return sink("Binary:\n") && sink("abc") && sink(""); };
    REQUIRE(files.write_atomic_stream(file, pieces).ok());
    CHECK(files.read(file).value() == "Binary:\nabc");
    const auto refused = files.write_atomic_stream(file, [](const platform::ChunkSink& sink) {
      return sink("partial") && false;
    });
    CHECK_FALSE(refused.ok());
    CHECK(files.read(file).value() == "Binary:\nabc");
  }
  std::size_t entries = 0;
  for ([[maybe_unused]] const auto& entry : fs::directory_iterator(dir.path())) {
    ++entries;
  }
  CHECK(entries == 1);  // no temporary sibling left
}
