// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The operations flags of hefesto-cli (openspec/changes/m13-operations
// tasks.md 2.4, design D3): parsing, mutual exclusion, and the scaffold
// stubs that exit 2 with OPS-NOTIMPL-001 until their workstreams land.
//
// Owner: SCAFFOLD (each workstream replaces its stub check).

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "app.hpp"
#include "options.hpp"

namespace cli = hefesto::cli;

#define CLI_TAGS "[cap:hefesto-architecture][req:Headless command-line tool]"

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

TEST_CASE("the operations flags parse with their arguments", CLI_TAGS) {
  auto parsed = cli::parse_args(Args{"--crash-reports", "show", "0123"});
  REQUIRE_FALSE(parsed.error);
  REQUIRE(parsed.options.crash_reports);
  CHECK(*parsed.options.crash_reports == std::vector<std::string>{"show", "0123"});
  CHECK(parsed.options.sources.empty());

  parsed = cli::parse_args(Args{"--check-updates", "stable.json"});
  REQUIRE_FALSE(parsed.error);
  REQUIRE(parsed.options.check_updates);
  CHECK(*parsed.options.check_updates == std::vector<std::string>{"stable.json"});

  parsed = cli::parse_args(Args{"--new-project", "/tmp/p", "--template", "analog-block", "--pdk", "sky130A"});
  REQUIRE_FALSE(parsed.error);
  REQUIRE(parsed.options.new_project);
  CHECK(parsed.options.new_project->folder == "/tmp/p");
  CHECK(parsed.options.new_project->template_id == "analog-block");
  CHECK(parsed.options.new_project->pdk == "sky130A");
  CHECK_FALSE(parsed.options.netlist);

  parsed = cli::parse_args(Args{"--telemetry=status"});
  REQUIRE_FALSE(parsed.error);
  CHECK(*parsed.options.telemetry == std::vector<std::string>{"status"});
  CHECK(cli::parse_args(Args{"--check-system"}).options.check_system);
}

TEST_CASE("the operations flags exclude one another and scripts", CLI_TAGS) {
  CHECK(cli::parse_args(Args{"--check-system", "--check-updates"}).error);
  CHECK(cli::parse_args(Args{"--check-system", "extra"}).error);
  CHECK(cli::parse_args(Args{"--telemetry", "show", "-c", "box"}).error);
  CHECK(cli::parse_args(Args{"--crash-reports", "list", "--magic"}).error);
  CHECK(cli::parse_args(Args{"--crash-reports", "list", "a.mag"}).error);
  CHECK(cli::parse_args(Args{"--check-system", "--flow-results", "run"}).error);
  CHECK(cli::parse_args(Args{"--new-project", "p", "--flow-run", "d", "--allow-external-flow"}).error);
  CHECK(cli::parse_args(Args{"--template", "x"}).error);
  CHECK(cli::parse_args(Args{"--crash-reports"}).error);  // needs a subcommand
  // --pdk still belongs to --netlist without --new-project.
  const auto netlist = cli::parse_args(Args{"--netlist", "a.sch", "--pdk", "sky130A"});
  REQUIRE_FALSE(netlist.error);
  CHECK(netlist.options.netlist->pdk == "sky130A");
}

TEST_CASE("not-yet-implemented operations flags exit 2 with OPS-NOTIMPL-001", CLI_TAGS) {
  for (const Args& args : {Args{"--telemetry", "show"}, Args{"--check-system"}}) {
    INFO(args.front());
    const Run r = run_cli(args);
    CHECK(r.status == 2);
    CHECK(r.err.find("OPS-NOTIMPL-001") != std::string::npos);
  }
}

TEST_CASE("hefesto-cli --help lists the operations flags", CLI_TAGS) {
  const std::string usage = cli::usage_text();
  for (const std::string_view flag : {"--new-project", "--crash-reports", "--telemetry", "--check-system",
                                      "--check-updates"}) {
    CHECK(usage.find(flag) != std::string::npos);
  }
}
