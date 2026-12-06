// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-cli --density and --fill (capability tapeout-fill-and-density
// "Fill and density commands"; openspec/changes/m13-tapeout-fill tasks.md
// 9.2): option parsing and the exit status of a run without fill data. The
// pass (0) and rule-failure (10) statuses come from tapeout::fill::cli_status
// (tests/unit/tapeout/fill/cmd/commands_test.cpp "Headless density failure").
//
// Owner: COMMANDS (m13-tapeout-fill).

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app.hpp"
#include "options.hpp"

namespace cli = hefesto::cli;

#define FILL_CLI_TAGS "[cap:tapeout-fill-and-density][req:Fill and density commands]"

namespace {

using Args = std::vector<std::string_view>;

std::string slurp(std::FILE* f) {
  std::string text;
  std::rewind(f);
  char buffer[4096];
  for (std::size_t n = 0; (n = std::fread(buffer, 1, sizeof buffer, f)) > 0;) {
    text.append(buffer, n);
  }
  return text;
}

}  // namespace

TEST_CASE("hefesto-cli --density and --fill options", FILL_CLI_TAGS) {
  const auto density = cli::parse_args(Args{"--density", "chip.gds", "--rules", "sky130-precheck", "-o", "out"});
  REQUIRE_FALSE(density.error.has_value());
  REQUIRE(density.options.density.has_value());
  CHECK(density.options.density->layout == "chip.gds");
  CHECK(density.options.density->rules == std::optional<std::string>{"sky130-precheck"});
  CHECK(density.options.density->output_dir == std::optional<std::filesystem::path>{"out"});
  CHECK_FALSE(density.options.netlist.has_value());

  const auto fill = cli::parse_args(Args{"--fill", "chip.gds", "-keep", "-gds_layers", "x28"});
  REQUIRE_FALSE(fill.error.has_value());
  REQUIRE(fill.options.fill.has_value());
  CHECK(fill.options.fill->keep);
  CHECK(fill.options.fill->gds_layers == std::optional<std::string>{"x28"});

  CHECK(cli::parse_args(Args{"--density", "a.gds", "--fill", "b.gds"}).error.has_value());
  CHECK(cli::parse_args(Args{"--density", "a.gds", "-c", "echo"}).error.has_value());
  CHECK(cli::parse_args(Args{"-keep"}).error.has_value());
  CHECK(cli::parse_args(Args{"--rules", "x"}).error.has_value());
  CHECK(cli::parse_args(Args{"--density"}).error.has_value());
}

TEST_CASE("hefesto-cli --density exits 1 when the PDK has no density rules", FILL_CLI_TAGS) {
  std::FILE* out = std::tmpfile();
  std::FILE* err = std::tmpfile();
  REQUIRE(out != nullptr);
  REQUIRE(err != nullptr);
  const int status = cli::run(Args{"--no-log", "--density", "no-such-layout.gds"}, out, err);
  const std::string errors = slurp(err);
  std::fclose(out);
  std::fclose(err);
  CHECK(status == 1);
  CHECK(errors.find("TAPEOUT-DENSITY-011") != std::string::npos);
}
