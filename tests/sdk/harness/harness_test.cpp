// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Unit tests of hefesto-plugin-test (m13-plugins tasks 16.1, 16.2): options,
// the layout and diagnostics comparisons, record judging, JUnit output and
// the plugin folder. The end-to-end runs are CTests (tests.cmake).
// Owner: HARNESS.

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "compare.hpp"
#include "junit.hpp"
#include "options.hpp"
#include "plugin_dir.hpp"
#include "results.hpp"
#include "runner.hpp"
#include "tcl_scripts.hpp"

namespace {

namespace fs = std::filesystem;
using namespace hefesto::plugin_test;

std::variant<Options, UsageError> parse(std::vector<std::string_view> args) { return parse_options(args); }

fs::path scratch(const std::string& name) {
  const fs::path dir = fs::temp_directory_path() / ("hefesto-plugin-test-unit-" + name);
  fs::remove_all(dir);
  fs::create_directories(dir);
  return dir;
}

void write(const fs::path& path, std::string_view text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

}  // namespace

TEST_CASE("Harness options: test files, fuzzing and usage errors", "[cap:plugin-sdk][req:Test harness]") {
  const auto ok = parse({"--plugin", "p/org.a.b.c/1.0.0", "--tech=min.tech", "--junit", "out.xml", "t1.tcl", "dir"});
  REQUIRE(std::holds_alternative<Options>(ok));
  const auto& o = std::get<Options>(ok);
  CHECK(o.plugin == fs::path{"p/org.a.b.c/1.0.0"});
  CHECK(o.tech == fs::path{"min.tech"});
  CHECK(o.junit == fs::path{"out.xml"});
  CHECK(o.tests == std::vector<fs::path>{"t1.tcl", "dir"});
  CHECK_FALSE(o.fuzz);

  const auto fuzz = parse({"--plugin", "p", "--fuzz-importer", "example.rect-csv", "--seconds", "600", "--seed", "7"});
  REQUIRE(std::holds_alternative<Options>(fuzz));
  CHECK(std::get<Options>(fuzz).fuzz->format == "example.rect-csv");
  CHECK(std::get<Options>(fuzz).fuzz->seconds == 600);
  CHECK(std::get<Options>(fuzz).fuzz->seed == 7);

  CHECK(std::holds_alternative<UsageError>(parse({"t.tcl"})));                              // no --plugin
  CHECK(std::holds_alternative<UsageError>(parse({"--plugin", "p"})));                       // no test
  CHECK(std::holds_alternative<UsageError>(parse({"--plugin", "p", "--seconds", "5", "t.tcl"})));  // no format
  CHECK(std::holds_alternative<UsageError>(parse({"--plugin", "p", "--fuzz-importer", "f", "t.tcl"})));
  CHECK(std::holds_alternative<UsageError>(parse({"--plugin", "p", "--seconds", "x", "--fuzz-importer", "f"})));
  CHECK(std::holds_alternative<UsageError>(parse({"--plugin", "p", "--bogus", "t.tcl"})));
  CHECK(std::holds_alternative<UsageError>(parse({"--plugin"})));
  CHECK(std::holds_alternative<UsageError>(parse({"--plugin", "p", "--conformance", "t.tcl"})));  // R3
  const auto help = parse({"--help"});
  REQUIRE(std::holds_alternative<UsageError>(help));
  CHECK(std::get<UsageError>(help).message.empty());
}

TEST_CASE("Harness expands a test folder to its Tcl files in name order", "[cap:plugin-sdk][req:Test harness]") {
  const fs::path dir = scratch("expand");
  write(dir / "b.tcl", "");
  write(dir / "a.tcl", "");
  write(dir / "golden.mag", "");
  write(dir / "sub" / "c.tcl", "");
  CHECK(expand_tests({dir}) == std::vector<fs::path>{dir / "a.tcl", dir / "b.tcl"});
  CHECK(expand_tests({dir / "x.tcl"}) == std::vector<fs::path>{dir / "x.tcl"});
}

TEST_CASE("Golden layout test: the first differing line is reported", "[cap:plugin-sdk][req:Test harness sessions]") {
  const std::string golden = "magic\ntech min\ntimestamp 100\n<< metal1 >>\nrect 0 0 4 4\n<< end >>\n";
  CHECK_FALSE(first_layout_difference(golden, golden));
  // The timestamp line is the save time: it never counts (Q-PLUGIN-66).
  CHECK_FALSE(first_layout_difference(golden, "magic\ntech min\ntimestamp 999\n<< metal1 >>\nrect 0 0 4 4\n<< end >>\n"));
  const auto d = first_layout_difference(golden, "magic\ntech min\ntimestamp 1\n<< metal1 >>\nrect 0 0 4 5\n<< end >>\n");
  REQUIRE(d);
  CHECK(d->line == 5);
  CHECK(describe(*d) == "line 5: expected `rect 0 0 4 4`, got `rect 0 0 4 5`");
  const auto shorter = first_layout_difference(golden, "magic\ntech min\n");
  REQUIRE(shorter);
  CHECK(shorter->line == 3);
  CHECK(shorter->actual == "<end of file>");
  CHECK(first_layout_difference("a\n", "a"));  // a missing final newline is a difference
}

TEST_CASE("Expected diagnostics compare the members the golden line names", "[cap:plugin-sdk][req:Test harness sessions]") {
  const std::string emitted =
      "{\"severity\":\"error\",\"code\":\"EXAMPLE-CSV-004\",\"text\":\"line 2: bad\",\"location\":null,"
      "\"related\":null}\nnot json\n{\"severity\":\"warning\",\"code\":\"PLUGIN-DIAG-001\",\"text\":\"x\"}\n";
  CHECK_FALSE(diagnostics_mismatch("{\"code\":\"EXAMPLE-CSV-004\"}\n{\"severity\":\"warning\"}\n", emitted));
  const auto wrong = diagnostics_mismatch("{\"code\":\"EXAMPLE-CSV-005\"}\n{\"severity\":\"warning\"}\n", emitted);
  REQUIRE(wrong);
  CHECK(wrong->find("diagnostic 1: expected code \"EXAMPLE-CSV-005\"") != std::string::npos);
  const auto count = diagnostics_mismatch("{\"code\":\"EXAMPLE-CSV-004\"}\n", emitted);
  REQUIRE(count);
  CHECK(count->find("expected 1 diagnostics, got 2") != std::string::npos);
  CHECK(diagnostics_mismatch("oops\n", emitted)->find("golden line 1") != std::string::npos);
  // Regression (review of PR #198): an indented golden line was accepted,
  // then skipped by the comparison, which reported a confusing count.
  const auto indented = diagnostics_mismatch("{\"code\":\"EXAMPLE-CSV-004\"}\n  {\"severity\":\"warning\"}\n", emitted);
  REQUIRE(indented);
  CHECK(indented->find("golden line 2 must start with '{'") != std::string::npos);
  CHECK_FALSE(diagnostics_mismatch("", ""));
  CHECK(emitted_code(emitted, "PLUGIN-DIAG-001"));
  CHECK_FALSE(emitted_code(emitted, "PLUGIN-DIAG-002"));
}

TEST_CASE("Assertion records are judged after the session", "[cap:plugin-sdk][req:Test harness sessions]") {
  const fs::path work = scratch("records");
  write(work / "golden.mag", "magic\ntimestamp 1\nrect 0 0 1 1\n");
  write(work / ".hftest/layout/3/top.mag", "magic\ntimestamp 2\nrect 0 0 1 2\n");
  write(work / "golden.jsonl", "{\"code\":\"EXAMPLE-CSV-004\"}\n");
  const std::string diagnostics = "{\"severity\":\"error\",\"code\":\"EXAMPLE-CSV-004\"}\n";
  const std::string records =
      "pass\t1\tline 2\texpect_ok\n"
      "fail\t2\tline 3\texpect_result\texpected the result `a`, got `b\\tc`\n"
      "layout\t3\tline 4\t.hftest/layout/3/top.mag\tgolden.mag\n"
      "error\t4\tline 5\tEXAMPLE-CSV-004\t0\t" + std::to_string(diagnostics.size()) + "\t0\t\n"
      "error\t5\t\tEXAMPLE-CSV-009\t0\t0\t1\tsomething else\n"
      "diagnostics\t6\tline 7\tgolden.jsonl\t0\t" + std::to_string(diagnostics.size()) + "\n"
      "end\n";
  FileResult result;
  judge_records(records, work, diagnostics, result);
  CHECK(result.completed);
  CHECK(result.assertions == 6);
  REQUIRE(result.failures.size() == 3);
  CHECK(result.failures[0].where == "line 3 expect_result");
  CHECK(result.failures[0].message == "expected the result `a`, got `b\tc`");
  CHECK(result.failures[1].where == "line 4 expect_layout_equal");
  CHECK(result.failures[1].message == "layout differs from golden.mag at line 3: expected `rect 0 0 1 1`, got `rect 0 0 1 2`");
  CHECK(result.failures[2].where == "assertion 5 expect_error");
  CHECK(result.failures[2].message == "expected an error with EXAMPLE-CSV-009, got the error: something else");
  CHECK_FALSE(result.passed());

  FileResult unfinished;
  judge_records("pass\t1\t\texpect_ok\n", work, "", unfinished);
  CHECK_FALSE(unfinished.completed);
  CHECK_FALSE(unfinished.passed());
}

TEST_CASE("Record fields are unescaped", "[cap:plugin-sdk][req:Test harness]") {
  CHECK(record_fields("a\\\\b\tc\\nd\te\\rf") == std::vector<std::string>{"a\\b", "c\nd", "e\rf"});
  CHECK(record_fields("") == std::vector<std::string>{""});
}

TEST_CASE("JUnit output: one testcase per file, failures and session errors", "[cap:plugin-sdk][req:Test harness]") {
  FileResult pass;
  pass.file = "dir/ok.tcl";
  pass.completed = true;
  pass.assertions = 3;
  FileResult fail;
  fail.file = "dir/bad.tcl";
  fail.completed = false;
  fail.failures.push_back({"line 2 expect_result", "expected `<a>` & got \"b\"\x01"});
  fail.console = "out";
  const std::string xml = junit_xml({"org.a.b.c@1.0.0", "org.a.b.c", "2026-12-15T10:00:00", "host"}, {pass, fail});
  CHECK(xml.starts_with("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<testsuites name=\"hefesto-plugin-test\" tests=\"2\" "
                        "failures=\"1\" errors=\"1\""));
  CHECK(xml.find("<testcase classname=\"org.a.b.c\" name=\"ok.tcl\" time=\"0.000\" assertions=\"3\"/>") !=
        std::string::npos);
  CHECK(xml.find("expected `&lt;a&gt;` &amp; got &quot;b&quot;\xEF\xBF\xBD") != std::string::npos);
  CHECK(xml.find("<error message=\"the test file did not run to its end") != std::string::npos);
  CHECK(xml.find("<system-out>out</system-out>") != std::string::npos);
}

TEST_CASE("The prelude defines every assertion command of the spec", "[cap:plugin-sdk][req:Test harness]") {
  const std::string prelude = prelude_script("/work/t-1");
  CHECK(prelude.starts_with("cd {/work/t-1}\n"));
  for (const std::string_view command :
       {"proc expect_ok {script}", "proc expect_error {code script}", "proc expect_result {value script}",
        "proc expect_layout_equal {cell golden}", "proc expect_diagnostics {golden}"}) {
    CHECK(prelude.find(command) != std::string::npos);
  }
  CHECK(epilogue_script().find("::hftest::record end") != std::string::npos);
  const std::string fuzz = fuzz_script({"example.rect-csv", 3, 100, 64, 8});
  CHECK(fuzz.find("::hffuzz::run {example.rect-csv} 3 100 64 8") != std::string::npos);
  CHECK(fuzz.find("import -format $::hffuzz::format") != std::string::npos);
}

TEST_CASE("The plugin under test must be in installed form", "[cap:plugin-sdk][req:Test harness sessions]") {
  const fs::path root = scratch("plugin");
  const std::string manifest = R"({"schema": 1, "id": "org.example.viafix", "name": "Via", "version": "1.2.0",
    "prefix": "viafix", "kind": "native", "api": {"major": 1, "minorMin": 0}, "platforms": ["macos-arm64"],
    "entry": {"macos-arm64": "bin/macos-arm64/libviafix.dylib"}, "provides": ["command"],
    "permissions": ["layout.read"], "dependencies": [{"id": "org.example.geomkit", "version": "^2.0.0"}],
    "license": "Apache-2.0"})";
  const std::string dep = R"({"schema": 1, "id": "org.example.geomkit", "name": "Geo", "version": "2.3.1",
    "prefix": "geomkit", "kind": "native", "api": {"major": 1, "minorMin": 0}, "platforms": ["macos-arm64"],
    "entry": {"macos-arm64": "bin/macos-arm64/libgeom.dylib"}, "provides": ["command"],
    "permissions": ["layout.write", "layout.read"], "license": "Apache-2.0"})";
  write(root / "a" / "org.example.viafix" / "1.2.0" / "plugin.json", manifest);
  write(root / "b" / "org.example.geomkit" / "2.3.1" / "plugin.json", dep);
  write(root / "flat" / "plugin.json", manifest);

  const auto located = locate_plugin(root / "a" / "org.example.viafix" / "1.2.0", {root / "b"});
  REQUIRE(std::holds_alternative<PluginUnderTest>(located));
  const auto& plugin = std::get<PluginUnderTest>(located);
  CHECK(plugin.id == "org.example.viafix");
  CHECK(plugin.permissions == std::vector<std::string>{"layout.read", "layout.write"});  // with the dependency's
  const auto args = plugin_arguments(plugin, nullptr);
  CHECK(args.front() == "--developer-mode");
  CHECK(args.back() == "layout.read,layout.write");
  const std::string only = "layout.read";
  CHECK(plugin_arguments(plugin, &only).back() == "layout.read");

  const auto flat = locate_plugin(root / "flat", {});
  REQUIRE(std::holds_alternative<PluginError>(flat));
  CHECK(std::get<PluginError>(flat).message.find("not in installed form") != std::string::npos);
  CHECK(std::holds_alternative<PluginError>(locate_plugin(root / "missing", {})));
}

// Regression (review of PR #198): the harness's sessions wrote the user's
// app state, so a hung or crashed test session left an open breadcrumb that
// the user's next real session reported as a plugin crash.
TEST_CASE("Harness sessions use a private app state folder", "[cap:plugin-sdk][req:Test harness sessions]") {
  const char* before = std::getenv("HEFESTO_STATE_DIR");  // NOLINT(concurrency-mt-unsafe)
  const std::string previous = before != nullptr ? before : "";
  fs::path used;
  {
    const PrivateStateDir state;
    used = state.path();
    const char* now = std::getenv("HEFESTO_STATE_DIR");  // NOLINT(concurrency-mt-unsafe)
    REQUIRE(now != nullptr);
    CHECK(fs::path{now} == used);
    CHECK(fs::is_directory(used));
    CHECK(used != fs::path{previous});
  }
  CHECK_FALSE(fs::exists(used));
  const char* after = std::getenv("HEFESTO_STATE_DIR");  // NOLINT(concurrency-mt-unsafe)
  CHECK((after != nullptr ? std::string{after} : std::string{}) == previous);
  CHECK((after == nullptr) == (before == nullptr));
}
