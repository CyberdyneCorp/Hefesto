// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli merge` and `hefesto-cli git setup` (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", merge helper and
// setup; Q-COLLAB-10, -14, -16, -26; openspec/changes/m10-diff-collab tasks
// 5.1, 5.5, 5.6, 5.8): the COLLAB-MRG-01..10 hand oracles through the CLI,
// exit codes, the sidecar and its removal, and `git setup` on a temporary
// repository with the runner's git.

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "collab_git_setup.hpp"
#include "collab_merge.hpp"
#include "hefesto/collab/merge/sidecar.hpp"
#include "hefesto/platform/storage.hpp"
#include "hefesto/platform_posix/process_runner.hpp"

namespace fs = std::filesystem;
namespace cli = hefesto::cli;

namespace {

struct Run {
  int status = 0;
  std::string out;
  std::string err;
};

std::string read_all(std::FILE* f) {
  std::rewind(f);
  std::string s;
  char buf[4096];
  for (std::size_t n = 0; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) {
    s.append(buf, n);
  }
  return s;
}

template <typename Body>
Run capture(const Body& body) {
  std::FILE* out = std::tmpfile();
  std::FILE* err = std::tmpfile();
  Run r;
  r.status = body(out, err);
  r.out = read_all(out);
  r.err = read_all(err);
  std::fclose(out);
  std::fclose(err);
  return r;
}

std::string slurp(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream s;
  s << in.rdbuf();
  return s.str();
}

struct Dir {
  fs::path path;
  Dir() {
    std::random_device rd;
    path = fs::temp_directory_path() / ("hefesto-merge-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(path);
  }
  Dir(const Dir&) = delete;
  Dir& operator=(const Dir&) = delete;
  ~Dir() {
    std::error_code ignored;
    fs::remove_all(path, ignored);
  }
  std::string write(const std::string& name, const std::string& text) const {
    std::ofstream(path / name, std::ios::binary) << text;
    return (path / name).string();
  }
};

const fs::path kCases = fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/COLLAB/cases";

/// A PDK store with nothing in it (COLLAB-MRG-08: no technology anywhere).
class EmptyStore final : public hefesto::platform::PdkStore {
 public:
  std::vector<hefesto::platform::Path> roots() const override { return {}; }
  hefesto::diag::Outcome<hefesto::platform::Path> find_technology(std::string_view) override {
    return hefesto::diag::make("PLATFORM-PDK-001", "not found");
  }
};

/// One COLLAB-MRG case staged in a temporary folder: its three sides and
/// the drctest technology.
struct Staged {
  Dir dir;
  std::string base, ours, theirs, tech;

  explicit Staged(const std::string& id) {
    const fs::path in = kCases / id / "input";
    base = dir.write("base.mag", slurp(in / "base.mag"));
    ours = dir.write("ours.mag", slurp(in / "ours.mag"));
    theirs = dir.write("theirs.mag", slurp(in / "theirs.mag"));
    tech = dir.write("drctest.tech", slurp(kCases / "COLLAB-MRG-01/input/drctest.tech"));
  }

  Run merge(std::vector<std::string> args) const {
    std::vector<std::string_view> views(args.begin(), args.end());
    EmptyStore store;
    cli::MergeEnvironment env;
    env.store = &store;
    return capture([&](std::FILE* out, std::FILE* err) { return cli::run_merge(views, out, err, env); });
  }

  Run merge() const { return merge({"--tech", tech, base, ours, theirs}); }

  [[nodiscard]] std::string result() const { return slurp(ours); }
  [[nodiscard]] fs::path sidecar() const { return ours + ".conflicts.json"; }
};

}  // namespace

#define MERGE_CLI_TAGS "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow]"

TEST_CASE("COLLAB-MRG cases through hefesto-cli merge",
          MERGE_CLI_TAGS "[golden:COLLAB-MRG-01][golden:COLLAB-MRG-03][golden:COLLAB-MRG-04][golden:COLLAB-MRG-09]"
                         "[golden:COLLAB-MRG-10]") {
  {
    const Staged s{"COLLAB-MRG-01"};
    const auto r = s.merge();
    CHECK(r.status == 0);
    CHECK(r.err.empty());
    CHECK(s.result().find("<< metal1 >>\nrect 0 20 30 30\nrect 0 0 10 10\nrect 20 0 30 10\n<< end >>") != std::string::npos);
    CHECK_FALSE(fs::exists(s.sidecar()));
  }
  {
    const Staged s{"COLLAB-MRG-03"};
    CHECK(s.merge().status == 0);
    CHECK(s.result().find("<< metal1 >>\nrect 0 0 20 10\n<< end >>") != std::string::npos);
  }
  {
    const Staged s{"COLLAB-MRG-04"};
    CHECK(s.merge().status == 0);
    CHECK(s.result().find("timestamp 1700000200\n") != std::string::npos);
  }
  {
    const Staged s{"COLLAB-MRG-09"};
    CHECK(s.merge().status == 0);
    CHECK(s.result() ==
          "magic\ntech drctest\nmagscale 1 2\ntimestamp 1700000000\n<< metal1 >>\nrect 0 40 20 60\n"
          "rect 0 0 20 20\nrect 41 0 61 20\n<< end >>\n");
  }
  {
    const Staged s{"COLLAB-MRG-10"};
    CHECK(s.merge().status == 0);
    CHECK(s.result() == slurp(kCases / "COLLAB-MRG-10/input/theirs.mag"));
  }
}

TEST_CASE("COLLAB-MRG conflict cases through hefesto-cli merge",
          MERGE_CLI_TAGS "[golden:COLLAB-MRG-02][golden:COLLAB-MRG-05][golden:COLLAB-MRG-06][golden:COLLAB-MRG-07]"
                         "[golden:COLLAB-MRG-08]") {
  {
    const Staged s{"COLLAB-MRG-02"};
    const auto r = s.merge();
    CHECK(r.status == 1);
    CHECK(r.err == s.ours + ": conflict paint active at (5,0)-(10,10)\n");
    const auto sidecar = hefesto::collab::parse_sidecar(slurp(s.sidecar()), {});
    REQUIRE(sidecar.ok());
    CHECK(sidecar.value().cell == "ours");
    REQUIRE(sidecar.value().conflicts.size() == 1);
    CHECK(sidecar.value().conflicts[0].box == hefesto::collab::Box{5, 0, 10, 10});
    CHECK(s.result().find("<< ndiffusion >>\nrect 0 0 10 10\n<< pdiffusion >>\nrect 10 0 15 10\n") !=
          std::string::npos);
  }
  for (const char* id : {"COLLAB-MRG-05", "COLLAB-MRG-06"}) {
    const Staged s{id};
    const auto r = s.merge();
    CHECK(r.status == 1);
    CHECK(fs::exists(s.sidecar()));
  }
  {
    const Staged s{"COLLAB-MRG-07"};
    const std::string ours = s.result();
    CHECK(s.merge().status == 1);
    CHECK(s.result() == ours);
    CHECK(slurp(s.sidecar()).find("\"kind\": \"technology\"") != std::string::npos);
  }
  {
    const Staged s{"COLLAB-MRG-08"};
    const std::string ours = s.result();
    const auto r = s.merge({s.base, s.ours, s.theirs, (s.dir.path / "top.mag").string()});
    CHECK(r.status == 1);
    CHECK(s.result() == ours);
    // With git's %P the sidecar goes beside the merged path (Q-COLLAB-26).
    CHECK(slurp(s.dir.path / "top.mag.conflicts.json").find("\"kind\": \"no-technology\"") != std::string::npos);
    CHECK_FALSE(fs::exists(s.sidecar()));
  }
}

TEST_CASE("a clean merge removes a stale sidecar", MERGE_CLI_TAGS) {
  const Staged s{"COLLAB-MRG-01"};
  s.dir.write("ours.mag.conflicts.json", "{}");
  CHECK(s.merge().status == 0);
  CHECK_FALSE(fs::exists(s.sidecar()));
}

TEST_CASE("merge usage and read errors exit 2 and write nothing", MERGE_CLI_TAGS) {
  const Staged s{"COLLAB-MRG-01"};
  const std::string ours = s.result();
  CHECK(s.merge({s.base, s.ours}).status == 2);
  CHECK(s.merge({"--bogus", s.base, s.ours, s.theirs}).status == 2);
  const auto missing = s.merge({"--tech", s.tech, s.base, s.ours, (s.dir.path / "none.mag").string()});
  CHECK(missing.status == 2);
  CHECK(missing.err.find("COLLAB-MERGE-004") != std::string::npos);
  const auto broken = s.dir.write("broken.mag", "magic\ntech drctest\n<< metal1 >>\nrect 0 0\n<< end >>\n");
  CHECK(s.merge({"--tech", s.tech, s.base, s.ours, broken}).status == 2);
  CHECK(s.merge({"--tech", (s.dir.path / "none.tech").string(), s.base, s.ours, s.theirs}).status == 2);
  CHECK(s.result() == ours);
  CHECK_FALSE(fs::exists(s.sidecar()));
}

namespace {

hefesto::platform_posix::PosixProcessRunner& runner() {
  static hefesto::platform_posix::PosixProcessRunner r;
  return r;
}

bool have_git() {
  auto v = runner().run(hefesto::platform::ProcessRequest{"git", {"--version"}, std::nullopt, {}});
  return v.ok() && v.value().exit_code == 0;
}

// Sets (or with nullopt unsets) an environment variable until destroyed.
class ScopedEnv {
 public:
  ScopedEnv(const char* name, const std::optional<std::string>& value) : name_(name) {
    if (const char* old = std::getenv(name)) {
      old_ = old;
    }
    set(value);
  }
  ScopedEnv(const ScopedEnv&) = delete;
  ScopedEnv& operator=(const ScopedEnv&) = delete;
  ~ScopedEnv() { set(old_); }

 private:
  void set(const std::optional<std::string>& value) const {
    if (value) {
      ::setenv(name_, value->c_str(), 1);
    } else {
      ::unsetenv(name_);
    }
  }
  const char* name_;
  std::optional<std::string> old_;
};

// Keeps git inside `folder`. `git setup` writes to the repository it finds, so
// with the temporary folder inside a repository (TMPDIR in a checkout), or
// with GIT_DIR set by a git hook, the tests would change that repository.
class GitSandbox {
 public:
  explicit GitSandbox(const fs::path& folder)
      : ceiling_("GIT_CEILING_DIRECTORIES", fs::canonical(folder).parent_path().string()) {}

 private:
  ScopedEnv ceiling_;
  ScopedEnv dir_{"GIT_DIR", std::nullopt};
  ScopedEnv work_tree_{"GIT_WORK_TREE", std::nullopt};
  ScopedEnv common_dir_{"GIT_COMMON_DIR", std::nullopt};
};

Run git_setup(const fs::path& folder, std::vector<std::string> args) {
  std::vector<std::string_view> views(args.begin(), args.end());
  hefesto::platform::LocalFileSystem fs;
  return capture([&](std::FILE* out, std::FILE* err) { return cli::run_git(views, out, err, runner(), fs, folder); });
}

std::string git_config(const fs::path& folder, const std::string& key) {
  auto r = runner().run(hefesto::platform::ProcessRequest{"git", {"config", "--get", key}, folder, {}});
  REQUIRE(r.ok());
  return r.value().stdout_data;
}

}  // namespace

TEST_CASE("git setup writes the attributes, the ignore line and the drivers once",
          "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow][golden:COLLAB-GIT-01]") {
  if (!have_git()) {
    SKIP("git is not installed");
  }
  const Dir dir;
  const GitSandbox sandbox(dir.path);
  REQUIRE(runner().run(hefesto::platform::ProcessRequest{"git", {"init", "-q"}, dir.path, {}}).value().exit_code == 0);
  dir.write(".gitignore", "build/");  // no final newline
  fs::create_directories(dir.path / "cells");
  const auto first = git_setup(dir.path / "cells", {"setup"});
  CHECK(first.status == 0);
  CHECK(first.out ==
        ".gitattributes: added \"*.mag diff=hefesto merge=hefesto\"\n"
        ".gitignore: added \".hefesto/workspace.json\"\n"
        "git config --local: diff.hefesto.command = hefesto-cli diff --git-driver\n"
        "git config --local: merge.hefesto.name = Hefesto layout merge\n"
        "git config --local: merge.hefesto.driver = hefesto-cli merge %O %A %B %P\n");
  CHECK(slurp(dir.path / ".gitattributes") == "*.mag diff=hefesto merge=hefesto\n");
  CHECK(slurp(dir.path / ".gitignore") == "build/\n.hefesto/workspace.json\n");
  CHECK(git_config(dir.path, "merge.hefesto.driver") == "hefesto-cli merge %O %A %B %P\n");
  const auto second = git_setup(dir.path, {"setup"});
  CHECK(second.status == 0);
  CHECK(second.out == "git setup: nothing to change\n");
  CHECK(slurp(dir.path / ".gitattributes") == "*.mag diff=hefesto merge=hefesto\n");
}

TEST_CASE("git setup --global writes the drivers to the global configuration",
          "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow]") {
  if (!have_git()) {
    SKIP("git is not installed");
  }
  const Dir dir;
  const GitSandbox sandbox(dir.path);
  const std::string global = (dir.path / "gitconfig").string();
  const ScopedEnv global_config("GIT_CONFIG_GLOBAL", global);
  const auto r = git_setup(dir.path, {"setup", "--global"});
  CHECK(r.status == 0);
  CHECK(r.out.find("not in a git repository") != std::string::npos);
  CHECK(slurp(global).find("driver = hefesto-cli merge %O %A %B %P") != std::string::npos);
  CHECK(git_setup(dir.path, {"setup", "--global"}).out.find("nothing to change") != std::string::npos);
}

TEST_CASE("git setup outside a repository without --global fails", "[cap:hefesto-collaboration-and-diff]") {
  if (!have_git()) {
    SKIP("git is not installed");
  }
  const Dir dir;
  const GitSandbox sandbox(dir.path);
  CHECK(git_setup(dir.path, {"setup"}).status == 2);
  CHECK(git_setup(dir.path, {"setup", "--now"}).status == 2);
  CHECK(git_setup(dir.path, {"init"}).status == 2);
  CHECK_FALSE(fs::exists(dir.path / ".gitattributes"));
}
