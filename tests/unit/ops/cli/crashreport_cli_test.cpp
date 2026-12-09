// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --crash-reports` and the `crashreport` command (capability
// hefesto-product-operations "Crash report storage and preview";
// openspec/changes/m13-operations tasks.md 5.5; Q-TAPEOUT-131) on a
// temporary state folder (HEFESTO_STATE_DIR). The CLI never prompts.
//
// Owner: CRASH.

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>

#include "app.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace cli = hefesto::cli;
namespace cmd = hefesto::cmd;

#define STORE_TAGS "[cap:hefesto-product-operations][req:Crash report storage and preview]"

namespace {

using Args = std::vector<std::string_view>;

constexpr std::string_view kId = "0123456789abcdef0123456789abcdef";
constexpr std::string_view kReport =
    R"({"format":"hefesto-crash/1","id":"0123456789abcdef0123456789abcdef","time":"2026-12-01T10:00:00Z",)"
    R"("process":"hefesto","signal":"SIGSEGV"})";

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

/// A temporary state folder with one pending report, as HEFESTO_STATE_DIR.
struct StateFolder {
  std::filesystem::path root;
  StateFolder() {
    root = std::filesystem::temp_directory_path() / ("hefesto-ops-cli-" + std::to_string(::getpid()));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "CrashReports" / "pending");
    std::ofstream(root / "CrashReports" / "pending" / (std::string{kId} + ".json")) << kReport;
    ::setenv("HEFESTO_STATE_DIR", root.c_str(), 1);
  }
  ~StateFolder() {
    ::unsetenv("HEFESTO_STATE_DIR");
    std::filesystem::remove_all(root);
  }
  StateFolder(const StateFolder&) = delete;
  StateFolder& operator=(const StateFolder&) = delete;
};

}  // namespace

TEST_CASE("hefesto-cli --crash-reports list, show and delete", STORE_TAGS) {
  const StateFolder state;
  Run r = run_cli({"--crash-reports", "list"});
  CHECK(r.status == 0);
  CHECK(r.out == std::string{kId} + " 2026-12-01T10:00:00Z hefesto SIGSEGV\n");
  r = run_cli({"--crash-reports", "show", kId});
  CHECK(r.status == 0);
  CHECK(r.out == std::string{kReport} + "\n");  // the exact stored bytes
  r = run_cli({"--crash-reports", "delete", kId});
  CHECK(r.status == 0);
  r = run_cli({"--crash-reports", "list"});
  CHECK(r.out.empty());
  r = run_cli({"--crash-reports", "show", kId});
  CHECK(r.status == 1);
  CHECK(r.err.find("OPS-CRASH-005") != std::string::npos);
}

TEST_CASE("hefesto-cli --crash-reports delete all, usage errors and send", STORE_TAGS) {
  const StateFolder state;
  Run r = run_cli({"--crash-reports", "send", kId});
  CHECK(r.status == 2);
  CHECK(r.err.find("OPS-NOTIMPL-001") != std::string::npos);
  r = run_cli({"--crash-reports", "frobnicate"});
  CHECK(r.status == 2);
  CHECK(r.err.find("OPS-CRASH-009") != std::string::npos);
  r = run_cli({"--crash-reports", "delete", "all"});
  CHECK(r.status == 0);
  CHECK(run_cli({"--crash-reports", "list"}).out.empty());
}

TEST_CASE("the crashreport command lists and shows the same reports", STORE_TAGS) {
  const StateFolder state;
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  cmd::Invocation list;
  list.name = "crashreport";
  list.args = {"list"};
  const auto listed = dispatcher.execute(list);
  REQUIRE(listed.ok());
  CHECK(listed.value.to_string() == std::string{kId} + " 2026-12-01T10:00:00Z hefesto SIGSEGV");
  cmd::Invocation show = list;
  show.args = {"show", std::string{kId}};
  const auto shown = dispatcher.execute(show);
  REQUIRE(shown.ok());
  CHECK(shown.value.to_string() == kReport);
  show.args = {"show", "nope"};
  CHECK_FALSE(dispatcher.execute(show).ok());
}
