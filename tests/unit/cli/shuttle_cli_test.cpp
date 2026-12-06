// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-cli --shuttle (capability tapeout-shuttle-packages "Shuttle export
// command"; openspec/changes/m13-tapeout-shuttle tasks.md 2.4, 9.2): option
// parsing, and exit status 2 with nothing written when the export cannot
// run (the end-to-end export is tested in tests/unit/tapeout/shuttle/cmd/).
//
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "app.hpp"
#include "options.hpp"

namespace cli = hefesto::cli;

#define SHUTTLE_TAGS "[cap:tapeout-shuttle-packages][req:Shuttle export command]"

namespace {

using Args = std::vector<std::string_view>;

std::string slurp(std::FILE* f) {
  std::string text;
  std::rewind(f);
  char buffer[4096];
  std::size_t n = 0;
  while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) {
    text.append(buffer, n);
  }
  return text;
}

struct Run {
  int status = 0;
  std::string out;
  std::string err;
};

Run run_cli(const Args& args) {
  std::FILE* out = std::tmpfile();
  std::FILE* err = std::tmpfile();
  REQUIRE(out != nullptr);
  REQUIRE(err != nullptr);
  const int status = cli::run(args, out, err);
  Run r{status, slurp(out), slurp(err)};
  std::fclose(out);
  std::fclose(err);
  return r;
}

}  // namespace

TEST_CASE("hefesto-cli --shuttle option parsing", SHUTTLE_TAGS) {
  const auto parsed = cli::parse_args(Args{"--shuttle", "tinytapeout-sky130A", "-o", "out", "--top", "tt_um_x",
                                           "--slot=1x2", "--zip", "out.zip", "--draft", "--project=proj"});
  REQUIRE_FALSE(parsed.error.has_value());
  REQUIRE(parsed.options.shuttle.has_value());
  const auto& s = *parsed.options.shuttle;
  CHECK(s.profile == "tinytapeout-sky130A");
  CHECK(s.folder == std::filesystem::path{"out"});
  CHECK(s.top == std::optional<std::string>{"tt_um_x"});
  CHECK(s.slot == std::optional<std::string>{"1x2"});
  CHECK(s.zip == std::optional<std::filesystem::path>{"out.zip"});
  CHECK(s.draft);
  CHECK(s.project == std::optional<std::filesystem::path>{"proj"});
  CHECK_FALSE(parsed.options.netlist.has_value());

  const auto minimal = cli::parse_args(Args{"--shuttle", "x", "-o", "y"});
  REQUIRE_FALSE(minimal.error.has_value());
  REQUIRE(minimal.options.shuttle.has_value());
  CHECK(minimal.options.shuttle->folder == std::filesystem::path{"y"});
  CHECK_FALSE(minimal.options.shuttle->draft);
  CHECK_FALSE(minimal.options.shuttle->top.has_value());
  CHECK_FALSE(cli::parse_args(Args{"-c", "echo"}).options.shuttle.has_value());
}

TEST_CASE("hefesto-cli --shuttle usage errors", SHUTTLE_TAGS) {
  CHECK(cli::parse_args(Args{"--shuttle", "x"}).error == std::optional<std::string>{"--shuttle needs -o <folder>"});
  CHECK(cli::parse_args(Args{"--shuttle"}).error.has_value());
  CHECK(cli::parse_args(Args{"--shuttle", "x", "-o", "y", "-c", "echo"}).error.has_value());
  CHECK(cli::parse_args(Args{"--shuttle", "x", "-o", "y", "--netlist", "a.sch"}).error.has_value());
  CHECK(cli::parse_args(Args{"--shuttle", "x", "-o", "y", "--lvs"}).error.has_value());
  CHECK(cli::parse_args(Args{"--draft"}).error ==
        std::optional<std::string>{"--top, --slot, --zip and --draft need --shuttle"});
  CHECK(cli::parse_args(Args{"--top", "t"}).error.has_value());
  CHECK(run_cli(Args{"--no-log", "--shuttle", "x"}).status == cli::kExitUsage);
}

TEST_CASE("hefesto-cli --shuttle x -o y exits 2 for an unknown profile and writes nothing", SHUTTLE_TAGS) {
  std::random_device rd;
  const auto folder =
      std::filesystem::temp_directory_path() / ("hefesto-cli-shuttle-" + std::to_string(rd()) + std::to_string(rd()));
  const std::string folder_text = folder.string();
  const Run r = run_cli(Args{"--no-log", "--shuttle", "x", "-o", folder_text});
  CHECK(r.status == 2);
  CHECK(r.err.find("TAPEOUT-SHUTTLE-113") != std::string::npos);
  CHECK(r.err.find("CORE-NOTIMPL-011") == std::string::npos);
  CHECK_FALSE(std::filesystem::exists(folder));
}
