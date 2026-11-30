// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Engine-level replay of the LEG-MZ golden cases (m10-plot-route tasks.md
// 10.3-10.6; the hefesto-cli replay of `iroute route` is R3, task 11.2).
// For each case the test loads Magic's scmos technology (the golden
// `[[external]] scmos` input: $HEFESTO_SCMOS_TECH, else the one the
// reference build generates) and the case's input cells with the real
// commands, runs the case's paint commands, builds the request its
// `iroute route -slabel A -dlabel B` line makes, routes, copies the result
// into the cell as irRoute does and compares the paint with the captured
// `.mag` file, and the engine's lines (statistics, bloom limit, cleanup
// diagnostics, unreachable destination) and result code with the captured
// console output. Skipped when no scmos technology is available.
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "maze_session.hpp"

namespace maze = hefesto::route::maze;
namespace fs = std::filesystem;

#define GOLDEN_REQ "[cap:router-maze][req:Windowed bloom search]"

namespace {

std::string read_text(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

fs::path scmos_tech() {
  if (const char* env = std::getenv("HEFESTO_SCMOS_TECH"); env != nullptr && fs::exists(env)) {
    return env;
  }
#ifdef HEFESTO_SCMOS_TECH_GENERATED
  if (fs::exists(HEFESTO_SCMOS_TECH_GENERATED)) {
    return HEFESTO_SCMOS_TECH_GENERATED;
  }
#endif
  const fs::path cached = fs::path(HEFESTO_SOURCE_DIR) / ".cache" / "golden" / "scmos.tech";
  return fs::exists(cached) ? cached : fs::path{};
}

fs::path case_dir(const std::string& id) {
  return fs::path(HEFESTO_SOURCE_DIR) / "tests" / "golden" / "LEGACY" / "cases" / id;
}

// One `load` and `iroute route` of a case.
struct GoldenRoute {
  std::string cell;                              // the cell `load`ed before
  std::vector<std::string> commands;             // paint commands before the route
  std::function<void(hefesto::route::MazeStyle&)> tweak;   // the case's `iroute` settings (persist)
  std::string expected_mag;                      // the saved cell ("" = not compared)
};

struct GoldenCase {
  std::string id;
  std::vector<GoldenRoute> routes;
};

// The lines of the captured console output the engine itself prints.
std::vector<std::string> engine_lines(const std::string& stdout_text, const std::string& stderr_text) {
  std::vector<std::string> out;
  for (const std::string* text : {&stdout_text, &stderr_text}) {
    std::istringstream in(*text);
    std::string line;
    while (std::getline(in, line)) {
      for (const char* prefix : {"Initial Cost Estimate", "  Blms:", "PATH #", "Bloom limit", "Diagnostic:",
                                 "No reachable destination", "Start points on both sides", "Zero length route"}) {
        if (line.rfind(prefix, 0) == 0) {
          out.push_back(line);
        }
      }
    }
  }
  return out;
}

// The `{Route ...}` results of the probes, in order.
std::vector<std::string> result_lines(const std::string& stdout_text) {
  std::vector<std::string> out;
  std::istringstream in(stdout_text);
  std::string line;
  while (std::getline(in, line)) {
    const auto at = line.find("{Route ");
    if (at != std::string::npos) {
      out.push_back(line.substr(at + 1, line.find('}', at) - at - 1));
    }
  }
  return out;
}

std::string result_text(maze::ResultCode code) {
  switch (code) {
    case maze::ResultCode::success:
      return "Route success";
    case maze::ResultCode::best_before_interrupt:
      return "Route best before interrupt";
    case maze::ResultCode::failure:
      return "Route failure";
    case maze::ResultCode::unroutable:
      return "Route unroutable";
    case maze::ResultCode::interrupted:
      return "Route interrupted";
    case maze::ResultCode::already_routed:
      return "Route already routed";
  }
  return {};
}

const std::vector<GoldenCase>& golden_cases() {
  const auto penalty_13 = [](hefesto::route::MazeStyle& s) { s.penalty = hefesto::route::Penalty{2, 1}; };
  static const std::vector<GoldenCase> cases = {
      {"LEG-MZ-03", {{"top", {}, {}, "routed"}}},
      {"LEG-MZ-04", {{"top", {}, {}, "routed"}}},
      {"LEG-MZ-05", {{"top", {"box -10 -50 114 54", "paint rotate"}, {}, "routed"}}},
      {"LEG-MZ-06", {{"top", {"box 0 20 104 24", "paint magnet"}, {}, "routed"}}},
      {"LEG-MZ-07", {{"top", {"box -10 -10 20 20", "paint fence"}, {}, "routed"}}},
      {"LEG-MZ-08",
       {{"top", {}, [penalty_13](hefesto::route::MazeStyle& s) { penalty_13(s), s.bloom_limit = 5; }, "routed"}}},
      {"LEG-MZ-12",
       {{"top", {}, [](hefesto::route::MazeStyle& s) { s.estimate = false; }, "r1"},
        {"top2", {}, [](hefesto::route::MazeStyle& s) { s.estimate = true; }, "r2"}}},
      {"LEG-MZ-13", {{"top", {"box -10 -10 214 14"}, {}, "routed"}}},
      {"LEG-MZ-14",
       {{"top", {}, [](hefesto::route::MazeStyle& s) { s.verbosity = 2, s.estimate = true; }, "r1"},
        {"top2", {}, [](hefesto::route::MazeStyle& s) { s.estimate = false; }, "r2"}}},
      {"LEG-MZ-16", {{"top", {}, {}, "routed"}}},
      {"LEG-MZ-17", {{"top", {}, {}, "up"}, {"top2", {}, {}, "down"}}},
      {"LEG-MZ-18", {{"top", {}, {}, "routed"}}},
      {"LEG-MZ-19",
       {{"top",
         {"box 0 10 104 14", "paint magnet", "box 30 -20 70 30", "paint rotate"},
         [](hefesto::route::MazeStyle& s) { s.verbosity = 2; },
         "routed"}}},
      {"LEG-MZ-20",
       {{"top", {}, [](hefesto::route::MazeStyle& s) { s.window_width = 1000, s.bloom_limit = 5; }, "routed"}}},
  };
  return cases;
}

struct CaseOutcome {
  bool paint_ok = true;
  bool lines_ok = true;
  bool codes_ok = true;
  std::string detail;
};

CaseOutcome replay(const GoldenCase& c, const fs::path& tech_path) {
  CaseOutcome outcome;
  const fs::path dir = case_dir(c.id);
  maze::test::MazeSession s(true);
  s.file("/case/scmos.tech", read_text(tech_path));
  for (const auto& entry : fs::directory_iterator(dir / "input")) {
    if (entry.path().extension() == ".mag") {
      s.file("/case/" + entry.path().filename().string(), read_text(entry.path()));
    }
  }
  s.run("tech load /case/scmos.tech -noprompt");
  std::optional<hefesto::route::MazeStyle> style;
  std::vector<std::string> lines;
  std::vector<std::string> codes;
  for (const GoldenRoute& r : c.routes) {
    s.load("/case", r.cell);
    for (const std::string& command : r.commands) {
      s.run(command);
    }
    if (!style) {
      style = s.irouter();
    }
    if (r.tweak) {
      r.tweak(*style);
    }
    const maze::RouteResult result = maze::route(s.label_request(*style, "A", "B"));
    for (const auto& m : result.messages) {
      if (m.code != "ROUTE-MZ-002") {
        lines.push_back(m.text);
      }
    }
    codes.push_back(result_text(result.code));
    REQUIRE(maze::copy_result(result, s.technology(), hefesto::db::kIdentity, *s.editor.edit_cell).ok());
    if (r.expected_mag.empty()) {
      continue;
    }
    const auto expected = maze::test::mag_paint(read_text(dir / "expected" / (r.expected_mag + ".mag")));
    const auto actual = s.paint();
    if (expected != actual) {
      outcome.paint_ok = false;
      outcome.detail += r.expected_mag + " expected:\n" + maze::test::describe(expected) + "actual:\n" +
                        maze::test::describe(actual);
    }
  }
  const std::string out = read_text(dir / "expected" / "stdout.txt");
  const std::string err = read_text(dir / "expected" / "stderr.txt");
  if (engine_lines(out, err) != lines) {
    outcome.lines_ok = false;
    outcome.detail += "engine lines differ:\n";
    for (const auto& l : engine_lines(out, err)) {
      outcome.detail += "  want: " + l + "\n";
    }
    for (const auto& l : lines) {
      outcome.detail += "  got:  " + l + "\n";
    }
  }
  if (result_lines(out) != codes) {
    outcome.codes_ok = false;
    outcome.detail += "result codes differ\n";
  }
  return outcome;
}

}  // namespace

TEST_CASE("LEG-MZ cases replayed through the engine", GOLDEN_REQ "[golden-engine]") {
  const fs::path tech_path = scmos_tech();
  if (tech_path.empty()) {
    SKIP("no scmos technology (set HEFESTO_SCMOS_TECH)");
  }
  int passed = 0;
  for (const GoldenCase& c : golden_cases()) {
    DYNAMIC_SECTION(c.id) {
      const CaseOutcome o = replay(c, tech_path);
      INFO(o.detail);
      CHECK(o.paint_ok);
      CHECK(o.lines_ok);
      CHECK(o.codes_ok);
      if (o.paint_ok && o.lines_ok && o.codes_ok) {
        ++passed;
      }
    }
  }
  UNSCOPED_INFO("engine-level LEG-MZ cases passing: " << passed);
}

TEST_CASE("regression: LEG-MZ-15 expandEndpoints destination does not crash", "[cap:router-maze][req:Destination areas]") {
  // Magic's mzCWalksFunc2 dereferences a null data pointer here (exit 139,
  // Q-LEGACY-111); the engine paints the contact walks in both modes.
  const fs::path tech_path = scmos_tech();
  if (tech_path.empty()) {
    SKIP("no scmos technology (set HEFESTO_SCMOS_TECH)");
  }
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    maze::test::MazeSession s(compat);
    s.file("/case/scmos.tech", read_text(tech_path));
    s.file("/case/top.mag", read_text(case_dir("LEG-MZ-15") / "input" / "top.mag"));
    s.run("tech load /case/scmos.tech -noprompt");
    s.load("/case", "top");
    hefesto::route::MazeStyle style = s.irouter();
    style.expand_endpoints = true;
    const maze::RouteResult result = maze::route(s.label_request(style, "A", "B"));
    CHECK(result.code == maze::ResultCode::success);
    CHECK_FALSE(result.paint.empty());
  }
}

TEST_CASE("LEG-MZ-01 saveParameters matches the capture apart from the unnamed spacing slots",
          "[cap:router-maze][req:Width and spacing derivation from DRC]") {
  // deviations.toml masks the whole p.ir of LEG-MZ-01 for Q-LEGACY-35
  // (Magic lists a spacing for every type slot up to TT_MAXTYPES, the
  // unnamed ones as "(null)"); every other line is compared here.
  const fs::path tech_path = scmos_tech();
  if (tech_path.empty()) {
    SKIP("no scmos technology (set HEFESTO_SCMOS_TECH)");
  }
  maze::test::MazeSession s(true);
  s.file("/case/scmos.tech", read_text(tech_path));
  s.run("tech load /case/scmos.tech -noprompt");
  // saveParameters writes with the C library, as Magic's fopen, so the file
  // goes to the local disk rather than the session's in-memory file system.
  const fs::path dir = fs::temp_directory_path() / "hefesto_maze_golden_test";
  fs::create_directories(dir);
  const fs::path file = dir / "p.ir";
  fs::remove(file);
  s.run("iroute saveParameters " + file.string());
  const std::string written = read_text(file);
  fs::remove(file);
  REQUIRE_FALSE(written.empty());
  std::istringstream expected_in(read_text(case_dir("LEG-MZ-01") / "expected" / "p.ir"));
  std::string expected;
  std::string line;
  int null_slots = 0;
  while (std::getline(expected_in, line)) {
    if (line.find(" (null) ") != std::string::npos) {
      ++null_slots;
      continue;
    }
    expected += line + "\n";
  }
  CHECK(null_slots > 0);
  CHECK(written == expected);
}
