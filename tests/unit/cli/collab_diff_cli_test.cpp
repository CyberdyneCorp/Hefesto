// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli diff` and the git diff driver (capability
// hefesto-collaboration-and-diff "Structural layout diff", "Git-friendly
// workflow"; openspec/changes/m10-diff-collab task 4.8).

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "collab_diff.hpp"

namespace fs = std::filesystem;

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

Run run(const std::vector<std::string>& args) {
  std::vector<std::string_view> views(args.begin(), args.end());
  std::FILE* out = std::tmpfile();
  std::FILE* err = std::tmpfile();
  Run r;
  r.status = hefesto::cli::run_diff(views, out, err);
  r.out = read_all(out);
  r.err = read_all(err);
  std::fclose(out);
  std::fclose(err);
  return r;
}

struct Dir {
  fs::path path;
  Dir() {
    std::random_device rd;
    path = fs::temp_directory_path() / ("hefesto-diff-" + std::to_string(rd()) + std::to_string(rd()));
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

std::string mag(const std::string& body, const std::string& stamp = "100") {
  return "magic\ntech tiny\ntimestamp " + stamp + "\n" + body + "<< end >>\n";
}

const std::string kUse0 = "use inv inv_0\ntimestamp 5\ntransform 1 0 0 0 1 0\nbox 0 0 8 12\n";
const std::string kUse1 = "use inv inv_0\ntimestamp 5\ntransform 1 0 10 0 1 0\nbox 0 0 8 12\n";

}  // namespace

TEST_CASE("hefesto-cli diff exits 0, 1 or 2",
          "[cap:hefesto-collaboration-and-diff][req:Structural layout diff][golden:COLLAB-DIFF-03]") {
  const Dir dir;
  const auto a = dir.write("a.mag", mag(kUse0));
  const auto b = dir.write("b.mag", mag(kUse1));
  const auto stamped = dir.write("s.mag", mag(kUse0, "200"));
  const auto moved = run({a, b});
  CHECK(moved.status == 1);
  CHECK(moved.out == "a: instance moved inv_0 transform 1 0 0 0 1 0 -> 1 0 10 0 1 0\n");
  const auto same = run({a, stamped});
  CHECK(same.status == 0);
  CHECK(same.out.empty());
  const auto meta = run({"--metadata", a, stamped});
  CHECK(meta.status == 0);
  CHECK(meta.out == "a: metadata changed timestamp 100 -> 200\n");
  CHECK(run({a}).status == 2);
  CHECK(run({"--scope", "wide", a, b}).status == 2);
  const auto missing = run({a, (dir.path / "none.mag").string()});
  CHECK(missing.status == 2);
  CHECK(missing.err.find("COLLAB-DIFF-001") != std::string::npos);
  const auto json = (dir.path / "r.json").string();
  CHECK(run({"--json", json, a, b}).status == 1);
  CHECK(fs::exists(json));
}

TEST_CASE("the git diff driver takes git's seven arguments and exits 0",
          "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow][golden:COLLAB-DIFF-11]") {
  const Dir dir;
  const auto old_file = dir.write("tmp_old", mag(kUse0));
  const auto new_file = dir.write("tmp_new", mag(kUse1));
  const auto r = run({"--git-driver", "cells/top.mag", old_file, "1111111", "100644", new_file, "2222222", "100644"});
  CHECK(r.status == 0);
  CHECK(r.out ==
        "diff --hefesto a/cells/top.mag b/cells/top.mag\n"
        "top: instance moved inv_0 transform 1 0 0 0 1 0 -> 1 0 10 0 1 0\n");
  const auto added = run({"--git-driver", "top.mag", "/dev/null", ".", ".", new_file, "2222222", "100644"});
  CHECK(added.status == 0);
  CHECK(added.out.find("top: instance added inv_0 of inv") != std::string::npos);
  const auto same = run({"--git-driver", "top.mag", old_file, "1", "100644", old_file, "1", "100644"});
  CHECK(same.status == 0);
  CHECK(same.out.empty());
  CHECK(run({"--git-driver", "top.mag", old_file}).status == 2);
}

TEST_CASE("COLLAB-DIFF cases through hefesto-cli diff",
          "[cap:hefesto-collaboration-and-diff][req:Structural layout diff][golden:COLLAB-DIFF-01]"
          "[golden:COLLAB-DIFF-03][golden:COLLAB-DIFF-04][golden:COLLAB-DIFF-11]") {
  const fs::path cases = fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/COLLAB/cases";
  const auto input = [&](const std::string& id, const std::string& file) {
    return (cases / id / "input" / file).string();
  };
  const auto moved = run({input("COLLAB-DIFF-01", "a.mag"), input("COLLAB-DIFF-01", "b.mag")});
  CHECK(moved.status == 1);
  CHECK(moved.out.find("instance moved inv_0 transform 1 0 0 0 1 0 -> 1 0 100 0 1 0") != std::string::npos);
  CHECK(run({input("COLLAB-DIFF-03", "a.mag"), input("COLLAB-DIFF-03", "b.mag")}).status == 0);
  CHECK(run({input("COLLAB-DIFF-04", "a.mag"), input("COLLAB-DIFF-04", "b.mag")}).status == 0);
  const auto driver = run({"--git-driver", "top.mag", input("COLLAB-DIFF-11", "a.mag"), "0", "100644",
                           input("COLLAB-DIFF-11", "b.mag"), "1", "100644"});
  CHECK(driver.status == 0);
  CHECK(driver.out.starts_with("diff --hefesto a/top.mag b/top.mag\n"));
}
