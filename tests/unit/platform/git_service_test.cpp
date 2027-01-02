// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The read-only git service with the installed git (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", scenario
// "Repository configuration cannot run code"; Q-COLLAB-15; COLLAB-GIT-03;
// openspec/changes/m10-diff-collab tasks 6.1, 6.2, design D9).
//
// Every attack test has a control: the same repository read by plain git
// does run the configured program, so an absent marker proves the service's
// overrides and not a broken trap. Repositories live in a temporary folder
// with their own HOME; no configuration outside it is read or written.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/git/git_service.hpp"
#include "hefesto/platform_posix/process_runner.hpp"

namespace collab = hefesto::collab;
namespace fs = std::filesystem;
namespace platform = hefesto::platform;
using collab::GitFile;

#define GIT_TAGS "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow]"

namespace {

using Words = std::vector<std::string>;

/// A repository in a temporary folder, its isolated environment, and the
/// marker that every planted program writes.
class Repo {
 public:
  Repo() {
    std::random_device rd;
    root = fs::canonical(fs::temp_directory_path()) / ("hefesto-git-" + std::to_string(rd()) + std::to_string(rd()));
    repo = root / "repo";
    fs::create_directories(repo / "cells");
    fs::create_directories(root / "home");
    const char* path = std::getenv("PATH");
    environment = {{"HOME", (root / "home").string()},
                   {"PATH", path == nullptr ? "/usr/bin:/bin" : path},
                   {"GIT_CONFIG_NOSYSTEM", "1"},
                   {"GIT_CONFIG_GLOBAL", "/dev/null"}};
    git({"init", "-q"});
    git({"config", "user.name", "Ada"});
    git({"config", "user.email", "ada@example.invalid"});
    // `git commit` starts maintenance in the background, whose lock file
    // comes and goes after the commit has returned.
    git({"config", "maintenance.auto", "false"});
  }
  Repo(const Repo&) = delete;
  Repo& operator=(const Repo&) = delete;
  ~Repo() {
    std::error_code ignored;
    fs::remove_all(root, ignored);
  }

  void write(const std::string& name, std::string_view text) const {
    std::ofstream(repo / name, std::ios::binary) << text;
  }
  /// Plain git, as a user would run it; the exit code is the caller's.
  platform::ProcessOutput plain(Words args, std::string input = {}) {
    platform::ProcessRequest request{"git", std::move(args), repo, std::move(input)};
    request.environment = environment;
    request.timeout = std::chrono::seconds{30};
    auto out = runner.run(request);
    REQUIRE(out.ok());
    return out.value();
  }
  /// `sub` with the service's overrides and, unless `plain_environment`, its
  /// environment. The service's own calls never reach some of the traps
  /// (`log` and `show` do not refresh the index, for example), so what the
  /// overrides do is shown on the commands that do.
  platform::ProcessOutput overridden(const Words& sub, bool plain_environment = false) {
    platform::ProcessRequest request{"git", collab::git_arguments(repo.string(), "", sub), std::nullopt, {}};
    request.environment = plain_environment ? environment : collab::git_environment(environment);
    request.timeout = std::chrono::seconds{30};
    auto out = runner.run(request);
    REQUIRE(out.ok());
    return out.value();
  }
  std::string git(Words args, std::string input = {}) {
    const auto out = plain(std::move(args), std::move(input));
    INFO(out.stderr_data);
    REQUIRE(out.exit_code == 0);
    return out.stdout_data;
  }
  void commit(const std::string& subject) {
    git({"add", "-A"});
    git({"commit", "-q", "-m", subject});
  }
  /// A program that writes the marker, for the configuration to name.
  std::string trap(const std::string& name, const std::string& then = "exit 1") {
    const fs::path file = root / name;
    std::ofstream(file) << "#!/bin/sh\n: > '" << marker().string() << "'\n" << then << "\n";
    fs::permissions(file, fs::perms::owner_all);
    return file.string();
  }
  [[nodiscard]] fs::path marker() const { return root / "marker"; }
  [[nodiscard]] bool sprung() const {
    std::error_code ignored;
    const bool ran = fs::exists(marker());
    fs::remove(marker(), ignored);
    return ran;
  }
  std::unique_ptr<collab::GitService> service(collab::Limits limits = {}) {
    return collab::make_git_service(runner, collab::GitOptions{"git", environment, {}, limits});
  }
  /// Everything the Compare dialog and `diff` ask for, on one cell.
  void read_all(const std::string& path) {
    const auto service_ = service();
    const auto file = service_->locate((repo / path).string());
    REQUIRE(file.ok());
    CHECK(service_->log(file.value(), 50).ok());
    CHECK(service_->show("HEAD", file.value()).ok());
  }

  fs::path root;
  fs::path repo;
  std::map<std::string, std::string> environment;
  hefesto::platform_posix::PosixProcessRunner runner;
};

/// A variable of this process's own environment, put back afterwards.
class HostVariable {
 public:
  HostVariable(const char* name, const std::string& value) : name_(name) {
    if (const char* old = std::getenv(name)) {
      old_ = old;
    }
    ::setenv(name, value.c_str(), 1);
  }
  ~HostVariable() {
    if (old_) {
      ::setenv(name_, old_->c_str(), 1);
    } else {
      ::unsetenv(name_);
    }
  }
  HostVariable(const HostVariable&) = delete;
  HostVariable& operator=(const HostVariable&) = delete;

 private:
  const char* name_;
  std::optional<std::string> old_;
};

bool have_git() {
  hefesto::platform_posix::PosixProcessRunner runner;
  auto v = runner.run(platform::ProcessRequest{"git", {"--version"}, std::nullopt, {}});
  return v.ok() && v.value().exit_code == 0;
}

#define NEED_GIT()                  \
  if (!have_git()) {                \
    SKIP("git is not installed");   \
  }

}  // namespace

TEST_CASE("a commit in a test repository leaves no git process behind", GIT_TAGS) {
  NEED_GIT();
  Repo r;
  r.write("cells/inv.mag", "magic\n");
  r.git({"add", "-A"});
  r.environment["GIT_TRACE"] = "1";
  const auto out = r.plain({"commit", "-q", "-m", "Traced"});
  CHECK(out.exit_code == 0);
  CHECK(out.stderr_data.find("commit") != std::string::npos);  // the trace is on
  CHECK(out.stderr_data.find("maintenance run") == std::string::npos);
}

TEST_CASE("these tests never reach the repository the host's environment names", GIT_TAGS) {
  NEED_GIT();
  // Another throwaway repository stands for the one a hook or a developer's
  // shell has in GIT_DIR.
  Repo decoy;
  decoy.write("cells/inv.mag", "magic\ndecoy\n");
  decoy.commit("Decoy");
  const auto state = [&] {
    std::map<std::string, std::string> out;
    for (const auto& entry : fs::recursive_directory_iterator(decoy.repo)) {
      if (entry.is_regular_file()) {
        std::ifstream in(entry.path(), std::ios::binary);
        out[entry.path().string()] = std::string{std::istreambuf_iterator<char>{in}, {}};
      }
    }
    return out;
  };
  const auto before = state();
  const HostVariable dir("GIT_DIR", (decoy.repo / ".git").string());
  const HostVariable tree("GIT_WORK_TREE", decoy.repo.string());
  const HostVariable index("GIT_INDEX_FILE", (decoy.repo / ".git" / "index").string());
  Repo r;
  r.write("cells/inv.mag", "magic\nmine\n");
  r.commit("Mine");
  const auto git = r.service();
  const auto file = git->locate((r.repo / "cells" / "inv.mag").string());
  REQUIRE(file.ok());
  CHECK(file.value().toplevel == r.repo.string());
  CHECK(git->show("HEAD", file.value()).value() == "magic\nmine\n");
  CHECK(state() == before);
}

TEST_CASE("the git service lists a cell's history and reads its revisions", GIT_TAGS) {
  NEED_GIT();
  Repo r;
  r.write("cells/inv.mag", "magic\none\n");
  r.commit("Initial inverter");
  r.write("cells/inv.mag", "magic\ntwo\n");
  r.commit("Widen output strap");
  r.write("other.mag", "magic\n");
  r.commit("Another cell");

  const auto git = r.service();
  CHECK(git->version().ok());
  const auto file = git->locate((r.repo / "cells" / "inv.mag").string());
  REQUIRE(file.ok());
  CHECK(file.value() == GitFile{r.repo.string(), "cells/inv.mag"});
  const auto log = git->log(file.value(), 50);
  REQUIRE(log.ok());
  REQUIRE(log.value().size() == 2);  // the commits that touched the cell, newest first
  CHECK(log.value()[0].subject == "Widen output strap");
  CHECK(log.value()[1].subject == "Initial inverter");
  CHECK(log.value()[0].author == "Ada");
  CHECK(git->log(file.value(), 1).value().size() == 1);
  CHECK(git->show("HEAD", file.value()).value() == "magic\ntwo\n");
  CHECK(git->show(log.value()[1].hash, file.value()).value() == "magic\none\n");
  CHECK(git->show("nope", file.value()).error().code == collab::codes::kGitFailed);
  CHECK(git->show("HEAD", GitFile{r.repo.string(), "gone.mag"}).error().code == collab::codes::kGitFailed);
  // Reading changes nothing in the repository.
  CHECK(r.git({"status", "--porcelain"}).empty());
}

TEST_CASE("a file whose name looks like a pathspec or an option is only a name", GIT_TAGS) {
  NEED_GIT();
  Repo r;
  for (const std::string name : {"*.mag", ":(glob)a.mag", "--output=x.mag", "a b.mag"}) {
    INFO(name);
    r.write(name, "magic\n" + name + "\n");
    r.commit("Add " + name);
    const auto git = r.service();
    const auto file = git->locate((r.repo / name).string());
    REQUIRE(file.ok());
    const auto log = git->log(file.value(), 50);
    REQUIRE(log.ok());
    REQUIRE(log.value().size() == 1);
    CHECK(log.value()[0].subject == "Add " + name);
    CHECK(git->show("HEAD", file.value()).value() == "magic\n" + name + "\n");
  }
  CHECK_FALSE(fs::exists(r.repo / "x.mag"));
}

TEST_CASE("outside a repository the git service says so", GIT_TAGS) {
  NEED_GIT();
  Repo r;
  fs::create_directories(r.root / "plain");
  r.environment["GIT_DIR"] = (r.repo / ".git").string();  // the host's own redirection is dropped
  r.environment["GIT_CEILING_DIRECTORIES"] = r.root.string();
  const auto git = r.service();
  CHECK(git->locate((r.root / "plain" / "a.mag").string()).error().code == collab::codes::kGitUnavailable);
  CHECK(git->locate((r.root / "missing" / "a.mag").string()).error().code == collab::codes::kGitUnavailable);
}

TEST_CASE("Repository configuration cannot run code", GIT_TAGS "[golden:COLLAB-GIT-03]") {
  NEED_GIT();
  Repo r;
  r.write("cells/inv.mag", "magic\none\n");

  SECTION("core.fsmonitor") {
    r.commit("base");
    r.git({"config", "core.fsmonitor", r.trap("fsmonitor")});
    r.read_all("cells/inv.mag");
    CHECK_FALSE(r.sprung());
    CHECK(r.overridden({"status"}).exit_code == 0);
    CHECK_FALSE(r.sprung());
    (void)r.plain({"status"});
    CHECK(r.sprung());  // control
  }
  SECTION("a textconv filter named by .gitattributes") {
    r.write(".gitattributes", "*.mag diff=evil\n");
    r.commit("base");
    r.git({"config", "diff.evil.textconv", r.trap("textconv", "cat \"$1\"")});
    r.read_all("cells/inv.mag");
    CHECK_FALSE(r.sprung());
    (void)r.plain({"show", "--textconv", "HEAD:cells/inv.mag"});
    CHECK(r.sprung());  // control
  }
  SECTION("external diff programs") {
    r.commit("base");
    r.write("cells/inv.mag", "magic\ntwo\n");
    r.write(".gitattributes", "*.mag diff=evil\n");
    r.git({"config", "diff.external", r.trap("external")});
    r.git({"config", "diff.evil.command", r.trap("command")});
    r.read_all("cells/inv.mag");
    CHECK_FALSE(r.sprung());
    // The overrides leave a driver's own command to --no-ext-diff.
    CHECK(r.overridden({"diff", "--no-ext-diff"}).exit_code == 0);
    CHECK_FALSE(r.sprung());
    (void)r.plain({"diff"});
    CHECK(r.sprung());  // control
  }
  SECTION("gpg.program through log.showSignature and a signed commit") {
    r.commit("base");
    const std::string tree = r.git({"rev-parse", "HEAD^{tree}"});
    const std::string commit = "tree " + tree +
                               "author Ada <a@example.invalid> 1700000000 +0000\n"
                               "committer Ada <a@example.invalid> 1700000000 +0000\n"
                               "gpgsig -----BEGIN PGP SIGNATURE-----\n \n x\n -----END PGP SIGNATURE-----\n\nsigned\n";
    std::string hash = r.git({"hash-object", "-t", "commit", "-w", "--stdin"}, commit);
    hash.pop_back();
    r.git({"update-ref", "HEAD", hash});
    r.git({"config", "gpg.program", r.trap("gpg")});
    r.git({"config", "log.showSignature", "true"});
    r.read_all("cells/inv.mag");
    CHECK_FALSE(r.sprung());
    (void)r.plain({"log"});
    CHECK(r.sprung());  // control
  }
  SECTION("hooks and a pager") {
    r.commit("base");
    fs::create_directories(r.root / "hooks");
    for (const char* hook : {"post-index-change", "reference-transaction", "post-checkout"}) {
      fs::copy_file(r.trap("hook"), r.root / "hooks" / hook);
    }
    r.git({"config", "core.pager", r.trap("pager")});
    r.git({"config", "core.hooksPath", (r.root / "hooks").string()});
    r.read_all("cells/inv.mag");
    CHECK_FALSE(r.sprung());
    CHECK(r.overridden({"update-ref", "refs/heads/y", "HEAD"}).exit_code == 0);
    CHECK_FALSE(r.sprung());
    (void)r.plain({"update-ref", "refs/heads/x", "HEAD"});
    CHECK(r.sprung());  // control: the hooks are live
  }
  SECTION("a partial clone's lazy fetch through the remote's own programs") {
    r.commit("base");
    std::string blob = r.git({"rev-parse", "HEAD:cells/inv.mag"});
    blob.pop_back();
    r.git({"config", "core.repositoryFormatVersion", "1"});
    r.git({"config", "extensions.partialClone", "origin"});
    r.git({"config", "remote.origin.promisor", "true"});
    r.git({"config", "remote.origin.partialclonefilter", "blob:none"});
    r.git({"config", "remote.origin.url", (r.root / "upstream").string()});
    r.git({"config", "remote.origin.uploadpack", r.trap("uploadpack")});
    r.git({"config", "protocol.allow", "always"});
    fs::create_directories(r.root / "upstream");
    fs::remove(r.repo / ".git" / "objects" / blob.substr(0, 2) / blob.substr(2));
    const auto git = r.service();
    const auto file = git->locate((r.repo / "cells" / "inv.mag").string());
    REQUIRE(file.ok());
    CHECK(git->log(file.value(), 50).ok());
    CHECK(git->show("HEAD", file.value()).error().code == collab::codes::kGitFailed);
    CHECK_FALSE(r.sprung());
    (void)r.plain({"show", "HEAD:cells/inv.mag"});
    CHECK(r.sprung());  // control
    // Three layers stop the fetch, and each must hold by itself: gits before
    // 2.45 do not know GIT_NO_LAZY_FETCH.
    for (const char* only : {"GIT_ALLOW_PROTOCOL", "GIT_NO_LAZY_FETCH"}) {
      INFO(only);
      const auto saved = r.environment;
      r.environment[only] = collab::git_environment({}).at(only);
      (void)r.plain({"show", "HEAD:cells/inv.mag"});
      r.environment = saved;
      CHECK_FALSE(r.sprung());
    }
  }
}

TEST_CASE("one git call is stopped at its output limit",
          "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits]") {
  NEED_GIT();
  Repo r;
  r.write("big.mag", std::string(1 << 20, 'x'));
  r.commit("big");
  collab::Limits limits;
  limits.git_output_bytes = 1 << 16;
  const auto git = r.service(limits);
  const auto file = git->locate((r.repo / "big.mag").string());
  REQUIRE(file.ok());
  CHECK(git->show("HEAD", file.value()).error().code == collab::codes::kLimitGitOutput);
  CHECK(r.service()->show("HEAD", file.value()).value().size() == 1 << 20);
}
