// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The read-only git service over a fake process runner (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", desktop git, and
// "Diff and merge input limits"; Q-COLLAB-15, -21; openspec/changes/
// m10-diff-collab task 6.1, design D9): the exact argument vectors and
// environment, the version check, the revision check, the limits, the
// output parsers; and the `git:` sides of `diff` over a fake service (task
// 6.2). The runner's own git is in tests/unit/platform/git_service_test.cpp.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "collab_fixture.hpp"
#include "hefesto/collab/cmd/sides.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/git/git_service.hpp"

namespace collab = hefesto::collab;
namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;
using collab::GitCommit;
using collab::GitFile;
using collab::test::mag;
using collab::test::Session;

#define GIT_TAGS "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow]"
#define LIMIT_TAGS "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits]"

namespace {

using Words = std::vector<std::string>;

class FakeRunner final : public platform::ProcessRunner {
 public:
  [[nodiscard]] bool supported() const noexcept override { return true; }
  diag::Outcome<platform::ProcessOutput> run(const platform::ProcessRequest& request) override {
    requests.push_back(request);
    if (request.args.back() == "version") {
      return platform::ProcessOutput{0, version, {}};
    }
    return answer;
  }

  std::string version = "git version 2.43.0\n";
  platform::ProcessOutput answer;
  std::vector<platform::ProcessRequest> requests;
};

const Words kOverrides = {"-c", "core.fsmonitor=false",    "-c", "core.hooksPath=/app/no-hooks",
                          "-c", "diff.external=",          "-c", "core.pager=cat",
                          "-c", "log.showSignature=false", "-c", "protocol.allow=never"};

Words expected(const std::string& folder, const Words& sub) {
  Words out = {"-C", folder};
  out.insert(out.end(), kOverrides.begin(), kOverrides.end());
  out.insert(out.end(), sub.begin(), sub.end());
  return out;
}

std::unique_ptr<collab::GitService> service(FakeRunner& runner) {
  collab::GitOptions options;
  options.environment = {{"HOME", "/home/u"}, {"PATH", "/usr/bin"}};
  options.hooks_dir = "/app/no-hooks";
  return collab::make_git_service(runner, options);
}

const std::string kHash(40, 'a');

}  // namespace

TEST_CASE("git calls are exact argument vectors with repository programs disabled", GIT_TAGS) {
  FakeRunner runner;
  const auto git = service(runner);
  runner.answer.stdout_data = "/w/repo\ncells/\n";
  const auto file = git->locate("/w/repo/cells/inv.mag");
  REQUIRE(file.ok());
  CHECK(file.value() == GitFile{"/w/repo", "cells/inv.mag"});
  runner.answer.stdout_data = kHash + std::string{"\0Ada\0", 5} + "2026-12-22T10:00:00+01:00" + '\0' + "Move inv_0\n";
  const auto log = git->log(file.value(), 50);
  REQUIRE(log.ok());
  CHECK(log.value() == std::vector<GitCommit>{{kHash, "Ada", "2026-12-22T10:00:00+01:00", "Move inv_0"}});
  runner.answer.stdout_data = std::string{"bytes\0\n", 7};
  const auto bytes = git->show("HEAD~1", file.value());
  REQUIRE(bytes.ok());
  CHECK(bytes.value() == runner.answer.stdout_data);  // nothing is trimmed

  REQUIRE(runner.requests.size() == 4);  // the version is asked once
  CHECK(runner.requests[0].args == expected("/", {"version"}));
  CHECK(runner.requests[1].args == expected("/w/repo/cells", {"rev-parse", "--show-toplevel", "--show-prefix"}));
  CHECK(runner.requests[2].args == expected("/w/repo", {"log", "--no-textconv", "--no-ext-diff",
                                                        "--format=%H%x00%an%x00%aI%x00%s", "-n", "50", "--",
                                                        "cells/inv.mag"}));
  CHECK(runner.requests[3].args == expected("/w/repo", {"show", "--no-textconv", "--no-ext-diff", "--end-of-options",
                                                        "HEAD~1:cells/inv.mag"}));
  for (const auto& request : runner.requests) {
    CHECK(request.program == "git");
    CHECK(request.stdin_data.empty());
    CHECK(request.timeout == std::chrono::seconds{30});
    CHECK(request.max_output_bytes == std::uint64_t{256} << 20U);
    CHECK(request.environment == std::map<std::string, std::string>{{"GIT_ALLOW_PROTOCOL", ""},
                                                                    {"GIT_LITERAL_PATHSPECS", "1"},
                                                                    {"GIT_NO_LAZY_FETCH", "1"},
                                                                    {"GIT_OPTIONAL_LOCKS", "0"},
                                                                    {"GIT_TERMINAL_PROMPT", "0"},
                                                                    {"HOME", "/home/u"},
                                                                    {"LC_ALL", "C"},
                                                                    {"PATH", "/usr/bin"}});
  }
  CHECK(collab::git_arguments("/w", "", {"version"})[5] == "core.hooksPath=/dev/null");
}

TEST_CASE("the git environment drops variables that redirect git", GIT_TAGS) {
  const auto env = collab::git_environment({{"GIT_DIR", "/evil"},
                                            {"GIT_EXTERNAL_DIFF", "/evil/run"},
                                            {"GIT_SSH_COMMAND", "/evil/run"},
                                            {"GIT_CONFIG_COUNT", "1"},
                                            {"GIT_CONFIG_GLOBAL", "/home/u/.gitconfig"},
                                            {"GIT_ALLOW_PROTOCOL", "ext"},
                                            {"LC_ALL", "de_DE.UTF-8"}});
  CHECK_FALSE(env.contains("GIT_DIR"));
  CHECK_FALSE(env.contains("GIT_EXTERNAL_DIFF"));
  CHECK_FALSE(env.contains("GIT_SSH_COMMAND"));
  CHECK_FALSE(env.contains("GIT_CONFIG_COUNT"));
  CHECK(env.at("GIT_CONFIG_GLOBAL") == "/home/u/.gitconfig");
  CHECK(env.at("GIT_ALLOW_PROTOCOL").empty());
  CHECK(env.at("LC_ALL") == "C");
}

TEST_CASE("git older than 2.25 is refused before anything else runs", GIT_TAGS) {
  FakeRunner runner;
  runner.version = "git version 2.24.4\n";
  const auto git = service(runner);
  const auto version = git->version();
  REQUIRE_FALSE(version.ok());
  CHECK(version.error().code == collab::codes::kGitVersion);
  CHECK(version.error().text.find("2.24.4") != std::string::npos);
  CHECK(git->locate("/w/a.mag").error().code == collab::codes::kGitVersion);
  CHECK(git->log({"/w", "a.mag"}, 5).error().code == collab::codes::kGitVersion);
  CHECK(git->show("HEAD", {"/w", "a.mag"}).error().code == collab::codes::kGitVersion);
  for (const auto& request : runner.requests) {
    CHECK(request.args.back() == "version");
  }
  CHECK(collab::parse_git_version("git version 2.25.0\n").value() == "2.25.0");
  CHECK(collab::parse_git_version("git version 2.39.3 (Apple Git-146)\n").value() == "2.39.3");
  CHECK(collab::parse_git_version("git version 3.0.rc1\n").value() == "3.0.rc1");
  for (const char* text : {"", "git version ", "git version x.y", "git version 2", "hg 2.43", "git version 99999999999.1"}) {
    INFO(text);
    CHECK(collab::parse_git_version(text).error().code == collab::codes::kGitFailed);
  }
}

TEST_CASE("a revision that git could read as anything else is not passed on", GIT_TAGS) {
  for (const char* good : {"HEAD", "HEAD~2", "v1.0", "4f2a9c1", "feature/x", "main@{1}", "HEAD^"}) {
    INFO(good);
    CHECK(collab::check_revision(good).ok());
  }
  FakeRunner runner;
  const auto git = service(runner);
  const std::vector<std::string> bad = {"",        "--output=/tmp/x", "-p",         "^HEAD",
                                        "a..b",    "HEAD:other.mag",  ":/message",  "a b",
                                        "a\nb",    std::string{"a\0b", 3}, "\xc3\xa9", std::string(257, 'a')};
  for (const std::string& revision : bad) {
    INFO(revision);
    CHECK(git->show(revision, {"/w", "a.mag"}).error().code == collab::codes::kGitRevision);
  }
  CHECK(runner.requests.empty());
}

TEST_CASE("a git call past its time or output limit names the limit", LIMIT_TAGS) {
  FakeRunner runner;
  const auto git = service(runner);
  runner.answer.stopped = platform::ProcessStop::output_limit;
  const auto big = git->show("HEAD", {"/w", "a.mag"});
  CHECK(big.error().code == collab::codes::kLimitGitOutput);
  CHECK(big.error().text.find("268435456") != std::string::npos);
  runner.answer.stopped = platform::ProcessStop::timeout;
  const auto slow = git->log({"/w", "a.mag"}, 5);
  CHECK(slow.error().code == collab::codes::kLimitGitDuration);
  CHECK(slow.error().text.find("30 s") != std::string::npos);
}

TEST_CASE("git failures and unreadable output are diagnostics", GIT_TAGS) {
  FakeRunner runner;
  const auto git = service(runner);
  runner.answer = {128, {}, "fatal: not a git repository\nmore\n"};
  const auto outside = git->locate("/w/a.mag");
  CHECK(outside.error().code == collab::codes::kGitUnavailable);
  CHECK(outside.error().text.ends_with("fatal: not a git repository"));
  CHECK(git->show("nope", {"/w", "a.mag"}).error().code == collab::codes::kGitFailed);
  CHECK(git->locate("a.mag").error().code == collab::codes::kGitUnavailable);  // not absolute
  CHECK(collab::parse_git_log("", 5).value().empty());
  CHECK(collab::parse_git_log("not a log line\n", 5).error().code == collab::codes::kGitFailed);
  const std::string line = kHash + std::string{"\0A\0D\0S\n", 7};
  CHECK(collab::parse_git_log(line + line + line, 2).value().size() == 2);
  for (const char* text : {"", "/w/repo\n", "relative\n\n", "/w/repo\ncells\n", "/w/a\nb\ncells/\n"}) {
    INFO(text);
    CHECK(collab::parse_git_location(text, "a.mag").error().code == collab::codes::kGitFailed);
  }
  // Without process execution (iPadOS) the service is unavailable.
  platform::UnsupportedProcessRunner none;
  CHECK(collab::make_git_service(none, {})->version().error().code == collab::codes::kGitUnavailable);
}

namespace {

/// One repository at /w holding files by "<revision>:<path>".
class FakeGit final : public collab::GitService {
 public:
  diag::Outcome<std::string> version() override { return std::string{"2.43.0"}; }
  diag::Outcome<GitFile> locate(const std::string& path) override {
    located.push_back(path);
    if (!path.starts_with("/w/")) {
      return diag::make(collab::codes::kGitUnavailable, path + " is not in a git repository");
    }
    return GitFile{"/w", path.substr(3)};
  }
  diag::Outcome<std::vector<GitCommit>> log(const GitFile&, std::size_t) override { return std::vector<GitCommit>{}; }
  diag::Outcome<std::string> show(const std::string& revision, const GitFile& file) override {
    if (file.path == slow) {
      return diag::make(collab::codes::kLimitGitDuration, "git show ran longer than 30 s");
    }
    const auto it = files.find(revision + ":" + file.path);
    if (it == files.end()) {
      return diag::make(collab::codes::kGitFailed, "git show failed: no such path");
    }
    return it->second;
  }

  std::map<std::string, std::string> files;
  std::vector<std::string> located;
  std::string slow;
};

struct GitSession : Session {
  std::shared_ptr<FakeGit> git = std::make_shared<FakeGit>();
  GitSession() {
    editor.collab.git = git;
    editor.cell_session.host = hefesto::cell::make_memory_file_host(files(), "/w");
  }
  cmd::CommandResult typed(std::string_view line) { return run(line, cmd::Origin::gui); }
};

std::string use(const std::string& child, const std::string& path = {}) {
  return "use " + child + " " + child + "_0" + (path.empty() ? "" : " " + path) +
         "\ntransform 1 0 0 0 1 0\nbox 0 0 4 4\n";
}

}  // namespace

TEST_CASE("diff compares a git revision of a cell with the loaded cell", GIT_TAGS) {
  for (const bool compat : {true, false}) {
    GitSession s;
    s.project.compat.magic_compat = compat;
    s.git->files["4f2a9c1:cells/inv.mag"] = mag("<< metal1 >>\nrect 0 0 10 10\n");
    s.write("/w/cells/inv.mag", mag("<< metal1 >>\nrect 5 0 15 10\n"));
    REQUIRE(s.run("load /w/cells/inv").ok());
    const std::vector<std::string> text = {
        "inv: paint added metal1 10 0 15 10\ninv: paint removed metal1 0 0 5 10"};
    for (const char* line : {"diff git:4f2a9c1:cells/inv.mag inv", "diff git:4f2a9c1:cells/inv",
                             "diff git:4f2a9c1:/w/cells/inv.mag inv"}) {
      INFO(line);
      const auto r = s.typed(line);
      REQUIRE(r.ok());
      CHECK(Session::texts(r, collab::codes::kDiffReport) == text);
    }
    CHECK(s.git->located == std::vector<std::string>(3, "/w/cells/inv.mag"));
  }
}

TEST_CASE("git sides that name nothing are errors", GIT_TAGS) {
  GitSession s;
  s.git->files["HEAD:a.mag"] = mag("");
  const auto code = [&](const char* line) { return s.typed(line).diagnostics.back().code; };
  CHECK(code("diff git:9z:a.mag git:HEAD:a.mag") == collab::codes::kDiffSide);
  CHECK(code("diff git:HEAD:b.mag git:HEAD:a.mag") == collab::codes::kDiffSide);
  CHECK(code("diff git:HEAD:/other/a.mag git:HEAD:a.mag") == collab::codes::kGitUnavailable);
  for (const char* line : {"diff git: a", "diff git:HEAD a", "diff git:HEAD: a", "diff git::a.mag a"}) {
    INFO(line);
    CHECK(code(line) == collab::codes::kDiffUsage);
  }
}

TEST_CASE("diff -scope hier reads a git side's children at the same revision", GIT_TAGS) {
  GitSession s;
  s.git->files["HEAD:cells/top.mag"] = mag(use("mid", "../lib") + use("std", "/pdk"));
  s.git->files["HEAD:lib/mid.mag"] = mag("<< metal1 >>\nrect 0 0 4 4\n" + use("leaf"));
  s.git->files["HEAD:lib/leaf.mag"] = mag("<< metal1 >>\nrect 0 0 1 1\n");
  // The work tree: mid changed; std lives outside the repository.
  s.write("/w/cells/top.mag", mag(use("mid", "../lib") + use("std", "/pdk")));
  s.write("/w/lib/mid.mag", mag("<< metal1 >>\nrect 0 0 4 6\n" + use("leaf")));
  s.write("/w/lib/leaf.mag", mag("<< metal1 >>\nrect 0 0 1 1\n"));
  s.write("/pdk/std.mag", mag("<< metal2 >>\nrect 0 0 1 1\n"));
  const auto r = s.typed("diff -scope hier git:HEAD:cells/top.mag /w/cells/top.mag");
  REQUIRE(r.ok());
  CHECK(Session::texts(r, collab::codes::kDiffReport) == std::vector<std::string>{"mid: paint added metal1 0 4 4 6"});
  // A relative path that leaves the repository names no revision.
  s.git->files["HEAD:up.mag"] = mag(use("mid", "../../etc"));
  const auto up = s.typed("diff -scope hier git:HEAD:up.mag git:HEAD:up.mag");
  CHECK(up.ok());
  // A child whose git call was stopped must not read as a missing cell.
  s.git->slow = "lib/leaf.mag";
  const auto stopped = s.typed("diff -scope hier git:HEAD:cells/top.mag /w/cells/top.mag");
  REQUIRE_FALSE(stopped.ok());
  CHECK(stopped.diagnostics.back().code == collab::codes::kLimitGitDuration);
  CHECK(Session::texts(stopped, collab::codes::kDiffReport).empty());
}

TEST_CASE("a script cannot make diff start git", GIT_TAGS "[cap:hefesto-security][req:Script sandbox enforcement]") {
  GitSession s;
  s.git->files["HEAD:a.mag"] = mag("");
  for (const auto origin : {cmd::Origin::script, cmd::Origin::key, cmd::Origin::plugin, cmd::Origin::agent}) {
    const auto r = s.run("diff git:HEAD:a.mag git:HEAD:a.mag", origin);
    REQUIRE_FALSE(r.ok());
    CHECK(r.diagnostics.back().code == "SCRIPT-SANDBOX-001");
  }
  CHECK(s.git->located.empty());
  CHECK(s.typed("diff git:HEAD:a.mag git:HEAD:a.mag").ok());
}
