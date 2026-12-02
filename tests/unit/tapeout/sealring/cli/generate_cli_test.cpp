// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Generate from a script" through hefesto-cli: a sky130A technology loaded
// from a PDK-like folder on disk (`<root>/sky130A/libs.tech/magic/`), with
// synthetic seal ring templates next to it, and a script that runs
// `sealring generate`.
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "app.hpp"
#include "hefesto/tech/loader.hpp"
#include "sealring_fixture.hpp"

namespace fs = std::filesystem;
namespace test = hefesto::tapeout::sealring::test;

namespace {

std::string slurp(std::FILE* f) {
  std::fflush(f);
  std::rewind(f);
  std::string text;
  char buffer[4096];
  std::size_t n = 0;
  while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) {
    text.append(buffer, n);
  }
  return text;
}

void write(const fs::path& path, std::string_view text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out << text;
}

class ScratchDir {
 public:
  ScratchDir() {
    std::random_device rd;
    path_ = fs::temp_directory_path() / ("hefesto-sealring-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(path_);
  }
  ScratchDir(const ScratchDir&) = delete;
  ScratchDir& operator=(const ScratchDir&) = delete;
  ~ScratchDir() {
    std::error_code ignored;
    fs::remove_all(path_, ignored);
  }
  [[nodiscard]] const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

}  // namespace

TEST_CASE("Generate from a script", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  const ScratchDir dir;
  const fs::path magic = dir.path() / "sky130A/libs.tech/magic";
  std::string tech{hefesto::tech::builtin_technology_text()};
  tech.replace(tech.find("minimum"), 7, "sky130A");
  write(magic / "sky130A.tech", tech);
  for (const auto& [name, text] : test::synthetic_templates()) {
    write(magic / "seal_ring_generator" / name, text);
  }
  const fs::path out = dir.path() / "out";
  const std::string script = "puts [sealring generate sky130A 1000 1000 -dir " + out.string() + "]";
  const std::string tech_path = (magic / "sky130A.tech").string();
  const std::vector<std::string_view> args = {"--no-log", "-T", tech_path, "-c", script};

  std::FILE* stdout_file = std::tmpfile();
  std::FILE* stderr_file = std::tmpfile();
  REQUIRE(stdout_file != nullptr);
  REQUIRE(stderr_file != nullptr);
  const int status = hefesto::cli::run(args, stdout_file, stderr_file);
  const std::string printed = slurp(stdout_file);
  const std::string errors = slurp(stderr_file);
  std::fclose(stdout_file);
  std::fclose(stderr_file);
  INFO(printed << errors);
  CHECK(status == hefesto::cli::kExitOk);
  CHECK(printed.find("advSeal_6um_gen\n") != std::string::npos);
  CHECK(fs::exists(out / "advSeal_6um_gen.gds"));
  CHECK(fs::exists(out / "advSeal_6um_gen.mag"));
  CHECK(fs::exists(out / "seal_ring_corner_abstract.mag"));
}
