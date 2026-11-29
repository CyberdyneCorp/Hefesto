// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plot/io: AtomicFile (Q-MISC-53, both modes) and with_default_extension
// (Q-MISC-55, branch point plot::io::with_default_extension, one test per
// mode). Capability plot-output.
//
// Owner: PLOTCMD.

#include <catch2/catch_test_macros.hpp>

#include <sys/resource.h>

#include <csignal>

#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>

#include "hefesto/plot/io/atomic_file.hpp"

namespace fs = std::filesystem;
namespace plot = hefesto::plot;

namespace {

/// A fresh empty directory, removed with the object.
struct TempDir {
  fs::path path;
  TempDir() {
    std::random_device rd;
    path = fs::temp_directory_path() / ("hefesto-plot-io-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(path);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
  ~TempDir() {
    std::error_code ignored;
    fs::remove_all(path, ignored);
  }
  [[nodiscard]] std::size_t entries() const {
    return static_cast<std::size_t>(std::distance(fs::directory_iterator{path}, fs::directory_iterator{}));
  }
};

std::string slurp(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream s;
  s << in.rdbuf();
  return s.str();
}

void spit(const fs::path& p, const std::string& text) {
  std::ofstream out(p, std::ios::binary);
  out << text;
}

}  // namespace

TEST_CASE("an atomic plot file appears under its name only on commit",
          "[cap:plot-output][req:Plot output safety and limits]") {
  TempDir dir;
  const fs::path target = dir.path / "a.ps";
  auto file = plot::open_atomic(target);
  REQUIRE(file.ok());
  const fs::path temporary = file.value().temporary();
  CHECK(temporary.parent_path() == dir.path);
  CHECK(temporary.filename().string().starts_with(".a.ps.hefesto-tmp-"));
  file.value().stream() << "%!PS\n";
  CHECK_FALSE(fs::exists(target));
  REQUIRE(file.value().commit().ok());
  CHECK(slurp(target) == "%!PS\n");
  CHECK_FALSE(fs::exists(temporary));
  CHECK(dir.entries() == 1);
}

TEST_CASE("an interrupted plot leaves the old file and no temporary file",
          "[cap:plot-output][req:Plot output safety and limits]") {
  TempDir dir;
  const fs::path target = dir.path / "out.pnm";
  spit(target, "old image");
  {
    auto file = plot::open_atomic(target);
    REQUIRE(file.ok());
    file.value().stream() << "P6\n10 10\n255\npartial";
    // interrupted: the writer returns without commit()
  }
  CHECK(slurp(target) == "old image");
  CHECK(dir.entries() == 1);

  auto again = plot::open_atomic(target);
  REQUIRE(again.ok());
  again.value().stream() << "partial";
  again.value().discard();
  CHECK(slurp(target) == "old image");
  CHECK(dir.entries() == 1);
  CHECK_FALSE(again.value().commit().ok());  // nothing left to commit
}

TEST_CASE("a write error reports PLOT-IO-001 and keeps the existing target",
          "[cap:plot-output][req:Plot output safety and limits]") {
  TempDir dir;
  const fs::path target = dir.path / "x.ps";
  spit(target, "kept");
  auto file = plot::open_atomic(target);
  REQUIRE(file.ok());
  file.value().stream() << "data";
  file.value().stream().setstate(std::ios::badbit);  // the writer's stream failed
  const auto done = file.value().commit();
  REQUIRE_FALSE(done.ok());
  CHECK(done.error().code == "PLOT-IO-001");
  CHECK(slurp(target) == "kept");
  CHECK(dir.entries() == 1);
}

TEST_CASE("a full file system fails the commit and keeps the existing target",
          "[cap:plot-output][req:Plot output safety and limits]") {
  // A file-size limit makes the kernel refuse the writes past 4 KiB (EFBIG),
  // as a full file system refuses them (ENOSPC): the same error path of the
  // C stream, on every platform without a mounted small file system.
  TempDir dir;
  const fs::path target = dir.path / "full.ps";
  spit(target, "kept");
  auto file = plot::open_atomic(target);
  REQUIRE(file.ok());
  rlimit old{};
  REQUIRE(getrlimit(RLIMIT_FSIZE, &old) == 0);
  const auto previous = std::signal(SIGXFSZ, SIG_IGN);
  rlimit small = old;
  small.rlim_cur = 4096;
  REQUIRE(setrlimit(RLIMIT_FSIZE, &small) == 0);
  file.value().stream() << std::string(1 << 16, 'x');
  const auto done = file.value().commit();
  setrlimit(RLIMIT_FSIZE, &old);
  std::signal(SIGXFSZ, previous);
  REQUIRE_FALSE(done.ok());
  CHECK(done.error().code == "PLOT-IO-001");
  CHECK(slurp(target) == "kept");
  CHECK(dir.entries() == 1);
}

TEST_CASE("open_atomic fails in a missing directory", "[cap:plot-output][req:Plot output safety and limits]") {
  TempDir dir;
  const auto file = plot::open_atomic(dir.path / "no" / "such" / "a.ps");
  REQUIRE_FALSE(file.ok());
  CHECK(file.error().code == "PLOT-IO-001");
  CHECK(dir.entries() == 0);
}

TEST_CASE("an atomic plot file writes through a symbolic link", "[cap:plot-output][req:Plot output safety and limits]") {
  TempDir dir;
  spit(dir.path / "real.ps", "old");
  fs::create_symlink("real.ps", dir.path / "link.ps");
  auto file = plot::open_atomic(dir.path / "link.ps");
  REQUIRE(file.ok());
  file.value().stream() << "new";
  REQUIRE(file.value().commit().ok());
  CHECK(fs::is_symlink(dir.path / "link.ps"));
  CHECK(slurp(dir.path / "real.ps") == "new");
}

TEST_CASE("the default extension looks at the whole path with magic-compat on",
          "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  CHECK(plot::with_default_extension("out", ".pnm", true) == "out.pnm");
  CHECK(plot::with_default_extension("out.x", ".pnm", true) == "out.x");
  CHECK(plot::with_default_extension("dir.v2/out", ".pnm", true) == "dir.v2/out");
  CHECK(plot::with_default_extension("./out2", ".pnm", true) == "./out2");
}

TEST_CASE("the default extension looks at the last component with magic-compat off",
          "[cap:plot-output][req:Plot behaviour with magic-compat off]") {
  CHECK(plot::with_default_extension("out", ".pnm", false) == "out.pnm");
  CHECK(plot::with_default_extension("out.x", ".pnm", false) == "out.x");
  CHECK(plot::with_default_extension("dir.v2/out", ".pnm", false) == "dir.v2/out.pnm");
  CHECK(plot::with_default_extension("./out2", ".pnm", false) == "./out2.pnm");
}
