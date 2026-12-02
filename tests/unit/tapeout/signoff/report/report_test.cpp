// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run folders, run ids, atomic report files, latest.json, the three report
// writers and the results.json read-back (spec "Sign-off reports", "Run
// folders and report details", "Sign-off input safety and limits"; design
// D11, Q-TAPEOUT-55, -63, -66).
//
// Owner: REPORT.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"

namespace so = hefesto::tapeout::signoff;
namespace platform = hefesto::platform;
namespace diag = hefesto::diag;

namespace {

constexpr const char* kReports = "[cap:tapeout-signoff-checklist][req:Sign-off reports]";
constexpr const char* kDetails = "[cap:tapeout-signoff-checklist][req:Run folders and report details]";
constexpr const char* kLimits = "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]";

constexpr std::string_view kSha = "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789";

std::chrono::system_clock::time_point at(long long seconds) {
  return std::chrono::system_clock::time_point{std::chrono::seconds{seconds}};
}

so::RunKey key() {
  return so::RunKey{std::string{kSha}, std::nullopt, so::PdkPin{"sky130", "sky130A", "0fe599b2"},
                    so::ProfileRef{"generic-sky130", 1}};
}

so::ItemResult item(std::string id, so::Result result, so::Severity severity = so::Severity::blocking) {
  so::ItemResult i;
  i.title = "Title of " + id;
  i.id = std::move(id);
  i.result = result;
  i.severity = severity;
  i.category = so::Category::drc;
  i.timing.duration = std::chrono::milliseconds{12};
  return i;
}

so::RunResult sample_run() {
  so::RunResult run;
  run.run_id = "20261202T102030Z-abcdef012345";
  run.key = key();
  run.key.decompressed_sha256 = "ff";
  run.input_name = "top.gds.gz";
  run.input_size = 1234;
  run.top = "chip_top";
  run.hefesto_version = "0.0.1";
  run.state = so::RunState::complete;
  run.timing = so::RunTiming{"2026-12-02T10:20:30.000Z", "2026-12-02T10:21:00.000Z", std::chrono::seconds{30}, "mac"};
  run.items.push_back(item("top-cell", so::Result::pass));
  auto drc = item("magic-drc", so::Result::fail);
  drc.program_name = "magic_drc";
  drc.messages.push_back(so::Message{"DRC-X-001", "spacing <m1> & \"m2\"", so::MessageLocation{"chip_top", {10, -20}}});
  so::Marker marker;
  marker.rule = "m1.2";
  marker.cell = "chip_top";
  marker.layer = so::LayerPair{68, 20};
  marker.geometry = so::Geometry{so::GeometryKind::box, {{0, 0}, {10, 10}}, 0, ""};
  drc.markers.push_back(marker);
  drc.unlisted_markers = 3;
  drc.evidence = {"magic-drc/report.txt"};
  drc.fingerprint.set("deck", "none");
  run.items.push_back(drc);
  run.items.push_back(item("antenna", so::Result::fail, so::Severity::warning));
  run.items.push_back(item("density", so::Result::warning));
  run.items.push_back(item("klayout:feol", so::Result::not_run));
  run.items.push_back(item("pins", so::Result::not_applicable));
  run.items.push_back(item("klayout:beol", so::Result::external));
  run.items.push_back(item("lvs", so::Result::waived));
  return run;
}

std::string json_of(const so::RunResult& run, const so::WaiverEvaluation& waivers = {}) {
  std::ostringstream out;
  so::write_results_json(run, so::ChecklistProfile{}, waivers, out);
  return out.str();
}

std::string xml_of(const so::RunResult& run, const so::WaiverEvaluation& waivers = {}) {
  std::ostringstream out;
  so::write_results_xml(run, so::ChecklistProfile{}, waivers, out);
  return out.str();
}

std::string md_of(const so::RunResult& run) {
  std::ostringstream out;
  so::write_results_md(run, so::ChecklistProfile{}, so::WaiverEvaluation{}, out);
  return out.str();
}

// The testcase element of `classname`.
std::string testcase(const std::string& xml, const std::string& id) {
  const auto start = xml.find("classname=\"signoff." + id + "\"");
  REQUIRE(start != std::string::npos);
  return xml.substr(start, xml.find("</testcase>", start) - start);
}

nlohmann::json without_timing(nlohmann::json value) {
  if (value.is_object()) {
    value.erase("timing");
    for (auto& [k, v] : value.items()) {
      v = without_timing(v);
    }
  } else if (value.is_array()) {
    for (auto& v : value) {
      v = without_timing(v);
    }
  }
  return value;
}

/// A file system whose writes or renames fail on demand.
class FlakyFileSystem final : public platform::FileSystem {
 public:
  bool fail_write = false;
  bool fail_rename = false;
  platform::MemoryFileSystem inner;

  diag::Outcome<std::string> read(const platform::Path& p) override { return inner.read(p); }
  diag::Status write_atomic(const platform::Path& p, std::string_view d) override {
    if (fail_write) {
      (void)inner.write_atomic(p, d.substr(0, d.size() / 2));  // a partial temporary file
      return diag::make("PLATFORM-IO-002", "disk full");
    }
    return inner.write_atomic(p, d);
  }
  diag::Status append(const platform::Path& p, std::string_view d) override { return inner.append(p, d); }
  bool exists(const platform::Path& p) override { return inner.exists(p); }
  diag::Outcome<std::uint64_t> size(const platform::Path& p) override { return inner.size(p); }
  diag::Outcome<std::vector<platform::Path>> list(const platform::Path& d) override { return inner.list(d); }
  diag::Status create_directories(const platform::Path& d) override { return inner.create_directories(d); }
  diag::Status rename(const platform::Path& from, const platform::Path& to) override {
    if (fail_rename) {
      return diag::make("PLATFORM-IO-002", "interrupted");
    }
    return inner.rename(from, to);
  }
  diag::Status remove(const platform::Path& p) override { return inner.remove(p); }
};

}  // namespace

TEST_CASE("the run id is the UTC second and the first 12 hex digits of the input hash", kDetails) {
  CHECK(so::make_run_id(at(1'796'206'830), kSha) == "20261202T102030Z-abcdef012345");
  CHECK(so::make_run_id(at(0), kSha) == "19700101T000000Z-abcdef012345");
  CHECK(so::make_run_id(at(951'782'400), kSha) == "20000229T000000Z-abcdef012345");  // leap day
  CHECK(so::make_run_id(at(-1), kSha) == "19691231T235959Z-abcdef012345");
}

TEST_CASE("run ids are at most 64 characters of [0-9A-Za-z-], in both modes", kLimits) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    hefesto::compat::CompatSettings compat;
    compat.magic_compat = magic_compat;
    CHECK(so::is_valid_run_id(std::string(64, 'a')));
    CHECK_FALSE(so::is_valid_run_id(std::string(65, 'a')));
    CHECK_FALSE(so::is_valid_run_id(""));
    CHECK_FALSE(so::is_valid_run_id("a/b"));
    CHECK_FALSE(so::is_valid_run_id("../x"));
    CHECK_FALSE(so::is_valid_run_id("a_b"));
    CHECK(so::is_valid_run_id("20261202T102030Z-abcdef012345-2"));
  }
}

TEST_CASE("a clash appends -2, -3; past -999 there is no free id", kDetails) {
  platform::MemoryFileSystem files;
  platform::FixedClock clock{at(1'796'206'830)};
  const auto first = so::RunFolder::create(files, "/p/signoff", key(), clock);
  const auto second = so::RunFolder::create(files, "/p/signoff", key(), clock);
  const auto third = so::RunFolder::create(files, "/p/signoff", key(), clock);
  REQUIRE(first.ok());
  REQUIRE(second.ok());
  REQUIRE(third.ok());
  CHECK(first.value().id() == "20261202T102030Z-abcdef012345");
  CHECK(second.value().id() == "20261202T102030Z-abcdef012345-2");
  CHECK(third.value().id() == "20261202T102030Z-abcdef012345-3");
  CHECK(files.exists("/p/signoff/20261202T102030Z-abcdef012345-3"));
  for (int i = 4; i <= so::kMaxRunIdClash; ++i) {
    REQUIRE(files.create_directories("/p/signoff/20261202T102030Z-abcdef012345-" + std::to_string(i)).ok());
  }
  const auto none = so::RunFolder::create(files, "/p/signoff", key(), clock);
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "TAPEOUT-SIGNOFF-555");
}

TEST_CASE("report files are replaced atomically", kDetails) {
  platform::MemoryFileSystem files;
  platform::FixedClock clock{at(1'796'206'830)};
  const auto folder = so::RunFolder::create(files, "/p/signoff", key(), clock);
  REQUIRE(folder.ok());
  REQUIRE(folder.value().write_atomic("results.md", "old").ok());
  REQUIRE(folder.value().write_atomic("results.md", "new").ok());
  CHECK(files.read(folder.value().path() / "results.md").value() == "new");
  CHECK_FALSE(files.exists(folder.value().path() / "results.md.tmp"));
}

TEST_CASE("an interrupted write leaves no partial file and the old file unchanged", kDetails) {
  FlakyFileSystem files;
  REQUIRE(files.inner.create_directories("/p").ok());
  REQUIRE(files.inner.write_atomic("/p/results.json", "previous").ok());
  files.fail_rename = true;
  auto status = so::write_file_atomic(files, "/p/results.json", "next");
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "TAPEOUT-SIGNOFF-550");
  CHECK(files.inner.read("/p/results.json").value() == "previous");
  CHECK_FALSE(files.inner.exists("/p/results.json.tmp"));
  files.fail_rename = false;
  files.fail_write = true;
  status = so::write_file_atomic(files, "/p/latest.json", "{}");
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "TAPEOUT-SIGNOFF-550");
  CHECK_FALSE(files.inner.exists("/p/latest.json"));
  CHECK_FALSE(files.inner.exists("/p/latest.json.tmp"));
}

TEST_CASE("latest.json names the newest complete run only", kDetails) {
  platform::MemoryFileSystem files;
  REQUIRE(files.create_directories("/p/signoff").ok());
  auto none = so::read_latest(files, "/p/signoff");
  REQUIRE(none.ok());
  CHECK_FALSE(none.value().has_value());
  so::RunResult run = sample_run();
  run.state = so::RunState::incomplete;
  REQUIRE(so::write_latest(files, "/p/signoff", run).ok());
  CHECK_FALSE(files.exists("/p/signoff/latest.json"));
  run.state = so::RunState::complete;
  REQUIRE(so::write_latest(files, "/p/signoff", run).ok());
  const auto latest = so::read_latest(files, "/p/signoff");
  REQUIRE(latest.ok());
  REQUIRE(latest.value().has_value());
  CHECK(*latest.value() == so::LatestRecord{run.run_id, std::string{kSha}});
  CHECK(so::read_latest_json(R"({"schema": 2, "run_id": "a", "input_sha256": "b"})").error().code ==
        "TAPEOUT-SIGNOFF-554");
  CHECK(so::read_latest_json(R"({"schema": 1, "run_id": "../a", "input_sha256": "b"})").error().code ==
        "TAPEOUT-SIGNOFF-554");
  CHECK(so::read_latest_json("not json").error().code == "TAPEOUT-SIGNOFF-554");
}

TEST_CASE("results.json is schema 1 with a fixed key order and timing split out", kDetails) {
  const std::string json = json_of(sample_run());
  CHECK(json.starts_with("{\n  \"schema\": 1,\n  \"run_id\": \"20261202T102030Z-abcdef012345\",\n  \"input\": {"));
  const auto doc = nlohmann::ordered_json::parse(json);
  std::vector<std::string> keys;
  for (const auto& [k, v] : doc.items()) {
    keys.push_back(k);
  }
  CHECK(keys == std::vector<std::string>{"schema", "run_id", "input", "pdk", "profile", "hefesto_version", "top",
                                         "state", "incomplete_reason", "ready", "blocking", "items", "timing"});
  CHECK(doc["timing"]["host"] == "mac");
  CHECK(doc["items"][1]["timing"]["duration_ms"] == 12.0);
  CHECK(doc["items"][1].find("duration_ms") == doc["items"][1].end());
  CHECK(doc["input"]["decompressed_sha256"] == "ff");
  CHECK(doc["blocking"] ==
        nlohmann::ordered_json::array({"magic-drc", "density", "klayout:feol", "klayout:beol", "lvs"}));
  CHECK(doc["ready"] == false);
}

TEST_CASE("Deterministic reports", kDetails) {
  so::RunResult a = sample_run();
  so::RunResult b = sample_run();
  b.timing = so::RunTiming{"2026-12-03T01:00:00.000Z", "2026-12-03T01:05:00.000Z", std::chrono::minutes{5}, "ci"};
  for (auto& i : b.items) {
    i.timing.duration = std::chrono::milliseconds{999};
  }
  CHECK(json_of(a) != json_of(b));
  CHECK(without_timing(nlohmann::ordered_json::parse(json_of(a))).dump(2) ==
        without_timing(nlohmann::ordered_json::parse(json_of(b))).dump(2));
  CHECK(md_of(a) == md_of(b));
  const std::regex time{R"( time="[0-9.]+")"};
  CHECK(std::regex_replace(xml_of(a), time, "") == std::regex_replace(xml_of(b), time, ""));
}

TEST_CASE("results.json reads back what it wrote", kDetails) {
  const so::RunResult run = sample_run();
  const auto back = so::read_results_json(json_of(run));
  REQUIRE(back.ok());
  CHECK(back.value().run == run);
  CHECK_FALSE(back.value().ready);
  CHECK(back.value().blocking.size() == 5);
}

TEST_CASE("a malformed results.json is refused", kLimits) {
  const std::string good = json_of(sample_run());
  CHECK(so::read_results_json("{").error().code == "TAPEOUT-SIGNOFF-553");
  CHECK(so::read_results_json(std::string(100, '[') + std::string(100, ']')).error().code == "TAPEOUT-SIGNOFF-553");
  auto doc = nlohmann::ordered_json::parse(good);
  doc["schema"] = 2;
  CHECK(so::read_results_json(doc.dump()).error().code == "TAPEOUT-SIGNOFF-553");
  doc = nlohmann::ordered_json::parse(good);
  doc["items"][0]["result"] = "passed";
  CHECK(so::read_results_json(doc.dump()).error().code == "TAPEOUT-SIGNOFF-553");
  doc = nlohmann::ordered_json::parse(good);
  doc["items"][1]["markers"][0]["geometry"]["points"] = nlohmann::ordered_json::array({1});
  CHECK(so::read_results_json(doc.dump()).error().code == "TAPEOUT-SIGNOFF-553");
  doc = nlohmann::ordered_json::parse(good);
  doc["run_id"] = "../../etc";
  CHECK(so::read_results_json(doc.dump()).error().code == "TAPEOUT-SIGNOFF-553");
  doc = nlohmann::ordered_json::parse(good);
  doc.erase("items");
  CHECK(so::read_results_json(doc.dump()).error().code == "TAPEOUT-SIGNOFF-553");
}

TEST_CASE("results.json read back is capped at 256 MiB, at and one past the cap, in both modes", kLimits) {
  const std::size_t cap = so::ResultsLimits{}.max_bytes;
  REQUIRE(cap == std::size_t{256} << 20U);
  std::string at_cap = json_of(sample_run());
  at_cap.resize(cap, ' ');
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    hefesto::compat::CompatSettings compat;
    compat.magic_compat = magic_compat;
    CHECK(so::read_results_json(at_cap).ok());
    at_cap.push_back(' ');
    const auto over = so::read_results_json(at_cap);
    REQUIRE_FALSE(over.ok());
    CHECK(over.error().code == "TAPEOUT-SIGNOFF-552");
    at_cap.pop_back();
  }
  // The file reader never reads past the cap (a small cap stands in for 256 MiB).
  platform::MemoryFileSystem files;
  REQUIRE(files.write_atomic("/r.json", json_of(sample_run())).ok());
  const so::ResultsLimits small{64};
  CHECK(so::load_results_json(files, "/r.json", small).error().code == "TAPEOUT-SIGNOFF-552");
  CHECK(so::load_results_json(files, "/r.json").ok());
}

TEST_CASE("CI-friendly output", kReports) {
  const so::RunResult run = sample_run();
  const std::string xml = xml_of(run);
  CHECK(xml.starts_with("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<testsuites "));
  std::size_t cases = 0;
  for (auto at_pos = xml.find("<testcase "); at_pos != std::string::npos; at_pos = xml.find("<testcase ", at_pos + 1)) {
    ++cases;
  }
  CHECK(cases == run.items.size());  // one testcase per item
  CHECK(xml.find("<testsuite name=\"generic-sky130\"") != std::string::npos);
  CHECK(xml.find("<property name=\"ready\" value=\"false\"/>") != std::string::npos);
}

TEST_CASE("each result maps to its JUnit element", kDetails) {
  const std::string xml = xml_of(sample_run());
  // A blocking fail gives an error, named by the program check name.
  const std::string drc = testcase(xml, "magic-drc");
  CHECK(xml.find("<testcase name=\"magic_drc\" classname=\"signoff.magic-drc\"") != std::string::npos);
  CHECK(drc.find("<error type=\"blocking\" message=\"spacing &lt;m1&gt; &amp; &quot;m2&quot;\">") !=
        std::string::npos);
  // A fail of a warning item and a warning give system-out.
  CHECK(testcase(xml, "antenna").find("<system-out>") != std::string::npos);
  CHECK(testcase(xml, "antenna").find("<error") == std::string::npos);
  CHECK(testcase(xml, "density").find("<system-out>") != std::string::npos);
  // not-run, not-applicable and unresolved external are skipped.
  CHECK(testcase(xml, "klayout:feol").find("<skipped message=\"not-run\"/>") != std::string::npos);
  CHECK(testcase(xml, "pins").find("<skipped message=\"not-applicable\"/>") != std::string::npos);
  CHECK(testcase(xml, "klayout:beol").find("<skipped message=\"external\"/>") != std::string::npos);
  // waived passes with the property; pass has no child.
  CHECK(testcase(xml, "lvs").find("<property name=\"waived\" value=\"true\"/>") != std::string::npos);
  CHECK(testcase(xml, "lvs").find("<error") == std::string::npos);
  CHECK(testcase(xml, "top-cell").find("<error") == std::string::npos);
  CHECK(testcase(xml, "top-cell").find("<skipped") == std::string::npos);
  // errors equals the blocking failures.
  CHECK(xml.find("<testsuite name=\"generic-sky130\" tests=\"8\" failures=\"0\" errors=\"1\" skipped=\"3\"") !=
        std::string::npos);
  // A waiver covering the DRC failure turns its error into a waived pass.
  so::WaiverEvaluation waivers;
  waivers.covered = {"magic-drc"};
  const std::string waived = xml_of(sample_run(), waivers);
  CHECK(testcase(waived, "magic-drc").find("<property name=\"waived\" value=\"true\"/>") != std::string::npos);
  CHECK(testcase(waived, "magic-drc").find("<error") == std::string::npos);
  CHECK(waived.find("errors=\"0\"") != std::string::npos);
}

TEST_CASE("XML text is escaped and control characters become U+FFFD", kDetails) {
  CHECK(so::xml_escape("<a href=\"x\">'&'</a>") == "&lt;a href=&quot;x&quot;&gt;&apos;&amp;&apos;&lt;/a&gt;");
  CHECK(so::xml_escape("a\x01" "b\tc\nd") == "a\xEF\xBF\xBD" "b\tc\nd");
  CHECK(so::xml_escape("caf\xC3\xA9") == "caf\xC3\xA9");      // valid UTF-8 kept
  CHECK(so::xml_escape("x\xFFy") == "x\xEF\xBF\xBDy");        // invalid byte
  CHECK(so::xml_escape("\xC0\xAF") == "\xEF\xBF\xBD\xEF\xBF\xBD");  // overlong
  CHECK(so::xml_escape("\xED\xA0\x80") == "\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD");  // surrogate
}

TEST_CASE("results.md has the Check/Result table in run order and details of each non-pass", kReports) {
  so::RunResult run = sample_run();
  for (int i = 0; i < 60; ++i) {
    run.items[1].messages.push_back(so::Message{"DRC-X-001", "error " + std::to_string(i), std::nullopt});
  }
  const std::string md = md_of(run);
  CHECK(md.find("| Check | Result |\n|---|---|\n| Title of top-cell | pass |\n| Title of magic-drc | fail |\n") !=
        std::string::npos);
  CHECK(md.find("## Title of magic-drc (fail)") != std::string::npos);
  CHECK(md.find("## Title of top-cell") == std::string::npos);
  CHECK(md.find("- ... and 11 more") != std::string::npos);
  CHECK(md.find("error 48") != std::string::npos);
  CHECK(md.find("error 49") == std::string::npos);
  CHECK(md.find("1 markers listed, 3 more counted") != std::string::npos);
}

TEST_CASE("write_reports writes the three files of a run", kReports) {
  platform::MemoryFileSystem files;
  platform::FixedClock clock{at(1'796'206'830)};
  const auto folder = so::RunFolder::create(files, "/p/signoff", key(), clock);
  REQUIRE(folder.ok());
  REQUIRE(so::write_reports(folder.value(), sample_run(), so::ChecklistProfile{}, so::WaiverEvaluation{}).ok());
  for (const char* name : {"results.json", "results.md", "results.xml"}) {
    CHECK(files.exists(folder.value().path() / name));
  }
}

TEST_CASE("results.xml of the sample run is written for the JUnit schema check",
          "[junit-fixture][cap:tapeout-signoff-checklist][req:Sign-off reports]") {
  // junit_check.py validates this file (CTest signoff_results_xml_junit).
  const std::filesystem::path path{HEFESTO_SIGNOFF_XML_OUT};
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out{path, std::ios::binary};
  so::WaiverEvaluation waivers;
  waivers.covered = {"lvs"};
  so::write_results_xml(sample_run(), so::ChecklistProfile{}, waivers, out);
  CHECK(out.good());
}

TEST_CASE("results.json refuses a duration_ms whose nanoseconds do not fit in 64 bits", kLimits) {
  // Regression: 1e15 ms was accepted and converted to 1e21 ns, past INT64_MAX
  // (undefined behaviour, UBSan float-cast-overflow).
  const std::string good = json_of(sample_run());
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    hefesto::compat::CompatSettings compat;
    compat.magic_compat = magic_compat;
    auto doc = nlohmann::ordered_json::parse(good);
    doc["timing"]["duration_ms"] = 1e15;
    CHECK(so::read_results_json(doc.dump()).error().code == "TAPEOUT-SIGNOFF-553");
    doc = nlohmann::ordered_json::parse(good);
    doc["items"][0]["timing"]["duration_ms"] = 9.3e12;
    CHECK(so::read_results_json(doc.dump()).error().code == "TAPEOUT-SIGNOFF-553");
    doc = nlohmann::ordered_json::parse(good);
    doc["items"][0]["timing"]["duration_ms"] = 9.2e12;
    const auto at_cap = so::read_results_json(doc.dump());
    REQUIRE(at_cap.ok());
    CHECK(at_cap.value().run.items[0].timing.duration == std::chrono::nanoseconds{9'200'000'000'000'000'000});
  }
}

TEST_CASE("results.json refuses integers outside their field's range instead of wrapping them", kLimits) {
  // Regression: profile.version -1 or 2^40 wrapped into uint32 (another run
  // key), negative sizes into uint64, and layers past int32 were narrowed.
  using J = nlohmann::ordered_json;
  const std::string good = json_of(sample_run());
  const auto refused = [&](auto&& change) {
    auto doc = J::parse(good);
    change(doc);
    const auto read = so::read_results_json(doc.dump());
    return !read.ok() && read.error().code == "TAPEOUT-SIGNOFF-553";
  };
  CHECK(refused([](J& d) { d["profile"]["version"] = -1; }));
  CHECK(refused([](J& d) { d["profile"]["version"] = std::uint64_t{1} << 40U; }));
  CHECK(refused([](J& d) { d["input"]["size"] = -1; }));
  CHECK(refused([](J& d) { d["items"][1]["unlisted_markers"] = -3; }));
  CHECK(refused([](J& d) { d["items"][1]["markers"][0]["layer"] = J::array({std::int64_t{1} << 31U, 0}); }));
  CHECK(refused([](J& d) { d["items"][1]["markers"][0]["layer"] = J::array({0, -(std::int64_t{1} << 32U)}); }));
  CHECK(refused(
      [](J& d) { d["items"][1]["markers"][0]["geometry"]["points"][0] = J::array({std::uint64_t{1} << 63U, 0}); }));
  CHECK_FALSE(refused([](J& d) { d["profile"]["version"] = std::uint32_t{4'294'967'295U}; }));
  CHECK_FALSE(refused([](J& d) {
    d["items"][1]["markers"][0]["layer"] = J::array({std::int32_t{2'147'483'647}, std::int32_t{-2'147'483'647 - 1}});
  }));
}

namespace {

/// A file system on which another run creates the run folder between this
/// run's existence check and its create (the panel and the command in the
/// same second).
class RacingFileSystem final : public platform::FileSystem {
 public:
  platform::MemoryFileSystem inner;
  std::optional<platform::Path> race;

  diag::Outcome<std::string> read(const platform::Path& p) override { return inner.read(p); }
  diag::Status write_atomic(const platform::Path& p, std::string_view d) override { return inner.write_atomic(p, d); }
  diag::Status append(const platform::Path& p, std::string_view d) override { return inner.append(p, d); }
  bool exists(const platform::Path& p) override {
    const bool there = inner.exists(p);
    if (race && p == *race) {
      (void)inner.create_directories(p);  // the other run creates it now
      race.reset();
    }
    return there;
  }
  diag::Outcome<std::uint64_t> size(const platform::Path& p) override { return inner.size(p); }
  diag::Outcome<std::vector<platform::Path>> list(const platform::Path& d) override { return inner.list(d); }
  diag::Status create_directories(const platform::Path& d) override { return inner.create_directories(d); }
  diag::Outcome<bool> create_directory_new(const platform::Path& d) override {
    (void)exists(d);  // the window between a check and the create
    if (inner.exists(d)) {
      return false;  // an exclusive create sees the other run's folder
    }
    auto made = inner.create_directories(d);
    if (!made.ok()) {
      return made.error();
    }
    return true;
  }
  diag::Status rename(const platform::Path& from, const platform::Path& to) override { return inner.rename(from, to); }
  diag::Status remove(const platform::Path& p) override { return inner.remove(p); }
};

}  // namespace

TEST_CASE("a run folder another run creates in the same second takes the next suffix", kDetails) {
  // Regression: exists() then create_directories() let two runs share one
  // folder; the create is now exclusive and the run that loses moves to -2.
  RacingFileSystem files;
  files.race = platform::Path{"/p/signoff/20261202T102030Z-abcdef012345"};
  platform::FixedClock clock{at(1'796'206'830)};
  const auto folder = so::RunFolder::create(files, "/p/signoff", key(), clock);
  REQUIRE(folder.ok());
  CHECK(folder.value().id() == "20261202T102030Z-abcdef012345-2");
}

TEST_CASE("the local file system creates a run folder exclusively", kDetails) {
  const auto base = std::filesystem::temp_directory_path() /
                    ("hefesto-signoff-exclusive-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  platform::LocalFileSystem files;
  const auto first = files.create_directory_new(base / "a" / "run");
  REQUIRE(first.ok());
  CHECK(first.value());
  const auto second = files.create_directory_new(base / "a" / "run");
  REQUIRE(second.ok());
  CHECK_FALSE(second.value());
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
}
