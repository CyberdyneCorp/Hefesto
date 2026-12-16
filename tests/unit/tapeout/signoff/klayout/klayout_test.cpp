// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// KLayout deck items with a fake ExternalToolRunner, `.lyrdb` import,
// sidecars and attached reports (openspec/changes/m13-tapeout-signoff
// tasks.md 13.1-13.3; design D8, Q-TAPEOUT-61, -62, -63). KLayout never
// runs here (P-18): the fake runner writes the report a deck would.
//
// Owner: KLAYOUT.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

#include "../round2_fixture.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "hefesto/tapeout/signoff/klayout/evaluator.hpp"
#include "hefesto/tapeout/signoff/klayout/klayout.hpp"

using namespace signoff_test;

namespace {

const std::filesystem::path kGolden = std::filesystem::path(HEFESTO_SOURCE_DIR) / "tests/golden/TAPEOUT";

std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string lyrdb(std::string_view top, const std::vector<std::pair<std::string, std::string>>& items) {
  std::string text = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<report-database>\n <original-file>" +
                     std::string{top} + ".gds</original-file>\n <top-cell>" + std::string{top} +
                     "</top-cell>\n <categories>\n  <category><name>M2.b</name><categories>"
                     "<category><name>sub</name></category></categories></category>\n"
                     "  <category><name>info</name></category>\n </categories>\n <items>\n";
  for (const auto& [category, value] : items) {
    text += "  <item><category>" + category + "</category><cell>" + std::string{top} +
            "</cell><values><value>" + value + "</value></values></item>\n";
  }
  return text + " </items>\n</report-database>\n";
}

/// Writes `text` where the deck's `-rd report=` points.
void write_report(hefesto::platform::FileSystem& files, const so::ToolRequest& request, const std::string& text) {
  for (const auto& a : request.args) {
    if (a.starts_with("report=")) {
      (void)files.write_atomic(a.substr(7), text);
    }
  }
}

class FakeRunner final : public so::ExternalToolRunner {
 public:
  using Behaviour = std::function<hefesto::diag::Outcome<so::ToolOutcome>(const so::ToolRequest&)>;
  explicit FakeRunner(Behaviour deck) : deck_(std::move(deck)) {}

  [[nodiscard]] bool supported() const noexcept override { return true; }
  hefesto::diag::Outcome<so::ToolOutcome> run(const so::ToolRequest& request, const std::atomic<bool>& /*cancel*/,
                                              std::chrono::seconds timeout) override {
    requests.push_back(request);
    timeouts.push_back(timeout);
    if (request.args == std::vector<std::string>{"-v"}) {
      if (!version_ok) {
        return so::ToolOutcome{127, false, false, "", "not found"};
      }
      return so::ToolOutcome{0, false, false, "KLayout 0.30.8\n", ""};
    }
    return deck_(request);
  }

  std::vector<so::ToolRequest> requests;
  std::vector<std::chrono::seconds> timeouts;
  bool version_ok = true;

 private:
  Behaviour deck_;
};

so::ChecklistProfile deck_profile(std::vector<std::string> informational = {}) {
  auto p = profile_with("ihp-sg13g2", {"klayout:ihp-sg13g2"});
  p.checks.front().deck = so::DeckSpec{"libs.tech/klayout/tech/drc/ihp-sg13g2.drc", {{"run_mode", "deep"}},
                                       std::move(informational)};
  p.checks.front().category = so::Category::drc;
  return p;
}

so::RunResult attach_input(std::string top, std::uint64_t size, std::string sha) {
  so::RunResult run;
  run.run_id = "r";
  run.top = std::move(top);
  run.input_size = size;
  run.key.input_sha256 = std::move(sha);
  so::ItemResult item;
  item.id = "klayout:ihp-sg13g2";
  item.result = so::Result::not_run;
  run.items.push_back(item);
  return run;
}

}  // namespace

TEST_CASE("build_deck_invocation passes an argument vector with the reserved variables first",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  const so::DeckSpec deck{"libs.tech/klayout/drc/gf180mcu.drc", {{"feol", "true"}, {"metal_level", "5LM"}}, {}};
  const so::RunPaths paths{"/pdk", "gf180mcuD", "/p/top.gds", "/p/signoff/r/klayout/d/d.lyrdb", "/p/signoff/r/klayout/d"};
  auto request = so::build_deck_invocation(deck, paths, "chip_top");
  REQUIRE(request.ok());
  CHECK(request.value().args ==
        std::vector<std::string>{"-b", "-r", "/pdk/gf180mcuD/libs.tech/klayout/drc/gf180mcu.drc", "-rd",
                                 "input=/p/top.gds", "-rd", "report=/p/signoff/r/klayout/d/d.lyrdb", "-rd",
                                 "topcell=chip_top", "-rd", "feol=true", "-rd", "metal_level=5LM"});
  CHECK(request.value().environment ==
        std::vector<std::pair<std::string, std::string>>{{"PDK_ROOT", "/pdk"}, {"PDK", "gf180mcuD"}});
  CHECK(request.value().working_directory == "/p/signoff/r/klayout/d");
  CHECK(request.value().stdout_path == "/p/signoff/r/klayout/d/stdout.log");
}

TEST_CASE("Reserved variable in a profile", "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  const so::RunPaths paths{"/pdk", "v", "/i.gds", "/r.lyrdb", "/w"};
  auto reserved = so::build_deck_invocation(so::DeckSpec{"d.drc", {{"input", "other.gds"}}, {}}, paths, "top");
  REQUIRE_FALSE(reserved.ok());
  CHECK(reserved.error().code == "TAPEOUT-SIGNOFF-005");
  CHECK(reserved.error().text.find("input") != std::string::npos);
  CHECK(so::build_deck_invocation(so::DeckSpec{"d.drc", {{"bad name", "x"}}, {}}, paths, "top").error().code ==
        "TAPEOUT-SIGNOFF-006");
  CHECK(so::build_deck_invocation(so::DeckSpec{"d.drc", {{"x", "a\nb"}}, {}}, paths, "top").error().code ==
        "TAPEOUT-SIGNOFF-006");
  CHECK(so::build_deck_invocation(so::DeckSpec{"../evil.drc", {}, {}}, paths, "top").error().code == "TAPEOUT-SIGNOFF-303");
  CHECK(so::build_deck_invocation(so::DeckSpec{"/abs.drc", {}, {}}, paths, "top").error().code == "TAPEOUT-SIGNOFF-303");
}

TEST_CASE("read_lyrdb maps categories, cells and every value kind to database units",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  const std::string text = lyrdb("chip", {{"'M2.b'", "box: (1,2;0.5,0.0005)"},
                                          {"'M2.b'.'sub'", "polygon: (0,0;0,1;1,1)/(0.1,0.1;0.2,0.2;0.2,0.1)"},
                                          {"'info'", "edge: (0,0;-0.0005,1)"},
                                          {"M2.b", "edge-pair: (11.15,10;11.15,20)|(11,20;11,10)"},
                                          {"M2.b", "path: (0,0;1,0) w=0.1 bx=0 ex=0 r=false"},
                                          {"M2.b", "text: ('lbl',r0 1.5,2)"},
                                          {"M2.b", "float: 1.5"}});
  auto db = so::parse_lyrdb(text);
  REQUIRE(db.ok());
  CHECK(db.value().top_cell == "chip");
  CHECK(db.value().original_file == "chip.gds");
  CHECK(db.value().categories == std::vector<std::string>{"M2.b", "M2.b.sub", "info"});
  const auto& m = db.value().markers;
  REQUIRE(m.size() == 7);
  CHECK(m[0].rule == "M2.b");
  CHECK(m[0].cell == "chip");
  CHECK(m[0].geometry.kind == so::GeometryKind::box);
  CHECK(m[0].geometry.points == std::vector<so::Point>{{500, 1}, {1000, 2000}});  // 0.0005 um -> 1 (half away)
  CHECK(m[1].rule == "M2.b.sub");
  CHECK(m[1].geometry.points.size() == 3);  // the hull only
  CHECK(m[2].geometry.points[1] == so::Point{-1, 1000});
  CHECK(m[3].geometry.kind == so::GeometryKind::edge_pair);
  CHECK(m[3].geometry.points == std::vector<so::Point>{{11150, 10000}, {11150, 20000}, {11000, 20000}, {11000, 10000}});
  CHECK(m[4].geometry.width == 100);
  CHECK(m[5].geometry.text == "lbl");
  CHECK(m[5].geometry.points == std::vector<so::Point>{{1500, 2000}});
  CHECK(m[6].geometry.kind == so::GeometryKind::point);  // no geometric value: still a marker
  CHECK(so::classify(db.value(), {"info"}) == so::Result::fail);
  so::ReportDb only_info;
  only_info.markers = {m[2]};
  CHECK(so::classify(only_info, {"info"}) == so::Result::pass);
  only_info.markers = {m[1]};
  CHECK(so::classify(only_info, {"M2.b"}) == so::Result::pass);  // subcategories of an informational category
}

TEST_CASE(".lyrdb malformed values and caps are refused at and past each limit",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  CHECK(so::parse_lyrdb(lyrdb("t", {{"a", "box: (1,2;x,4)"}})).error().code == "TAPEOUT-SIGNOFF-310");
  CHECK(so::parse_lyrdb(lyrdb("t", {{"a", "box: (1e300,2;3,4)"}})).error().code == "TAPEOUT-SIGNOFF-310");
  CHECK(so::parse_lyrdb(lyrdb("t", {{"a", "box: (1,2;3)"}})).error().code == "TAPEOUT-SIGNOFF-310");
  const std::string two = lyrdb("t", {{"a", "box: (0,0;1,1)"}, {"a", "box: (0,0;1,1)"}});
  so::LyrdbLimits limits;
  CHECK(limits.max_bytes == std::size_t{512} << 20U);
  CHECK(limits.max_items == 2'000'000);
  CHECK(limits.max_categories == 100'000);
  limits.max_items = 2;
  CHECK(so::parse_lyrdb(two, limits).ok());
  limits.max_items = 1;
  CHECK(so::parse_lyrdb(two, limits).error().code == "TAPEOUT-SIGNOFF-312");
  limits = {};
  limits.max_categories = 3;
  CHECK(so::parse_lyrdb(two, limits).ok());
  limits.max_categories = 2;
  CHECK(so::parse_lyrdb(two, limits).error().code == "TAPEOUT-SIGNOFF-313");
  limits = {};
  limits.max_bytes = two.size();
  CHECK(so::parse_lyrdb(two, limits).ok());
  limits.max_bytes = two.size() - 1;
  CHECK(so::parse_lyrdb(two, limits).error().code == "TAPEOUT-SIGNOFF-311");
}

TEST_CASE("Imported deck report", "[cap:tapeout-signoff-checklist][req:Position on KLayout DRC decks]") {
  DefaultRun f{deck_profile()};
  FakeRunner runner{[&f](const so::ToolRequest& r) {
    write_report(f.files, r, lyrdb("top", {{"'M2.b'", "edge-pair: (1,0;1,1)|(0,1;0,0)"}, {"'M2.b'", "box: (2,2;3,3)"}}));
    return hefesto::diag::Outcome<so::ToolOutcome>{so::ToolOutcome{}};
  }};
  f.context.tool_runner = &runner;
  const auto run = f.run();
  const auto& item = DefaultRun::item(run, "klayout:ihp-sg13g2");
  CHECK(item.result == so::Result::fail);
  REQUIRE(item.markers.size() == 2);
  CHECK(item.markers[0].rule == "M2.b");
  CHECK(item.markers[1].rule == "M2.b");
  CHECK(item.fingerprint.get("klayout") == "KLayout 0.30.8");
  CHECK(item.fingerprint.get("deck") == "libs.tech/klayout/tech/drc/ihp-sg13g2.drc");
  CHECK(item.fingerprint.get("rd:run_mode") == "deep");
  const std::string folder = "/proj/signoff/" + run.run_id + "/klayout/ihp-sg13g2/";
  CHECK(f.files.exists(folder + "ihp-sg13g2.lyrdb.meta.json"));
  CHECK(std::find(item.evidence.begin(), item.evidence.end(), "klayout/ihp-sg13g2/ihp-sg13g2.lyrdb") != item.evidence.end());
  REQUIRE(runner.requests.size() == 2);
  CHECK(runner.requests[1].program == "klayout");
  CHECK(runner.requests[1].working_directory == folder.substr(0, folder.size() - 1));
  CHECK(runner.timeouts[1] == std::chrono::hours{4});
  auto sidecar = f.files.read(folder + "ihp-sg13g2.lyrdb.meta.json");
  REQUIRE(sidecar.ok());
  auto parsed = so::parse_sidecar(sidecar.value());
  REQUIRE(parsed.ok());
  CHECK(parsed.value().input_sha256 == run.key.input_sha256);
  CHECK(parsed.value().input_size == run.input_size);
}

TEST_CASE("gf180 on iPad", "[cap:tapeout-signoff-checklist][req:Position on KLayout DRC decks]") {
  auto profile = so::generic_profile("gf180mcu");
  REQUIRE(profile.has_value());
  DefaultRun f{*profile};
  f.request.pdk.variant = "gf180mcuD";
  so::UnsupportedToolRunner ipad;
  f.context.tool_runner = &ipad;
  const auto run = f.run();
  for (const char* id : {"klayout:gf180mcu-drc", "klayout:gf180mcu-antenna"}) {
    const auto& item = DefaultRun::item(run, id);
    CHECK(item.result == so::Result::not_run);
    CHECK(item.messages.front().code == "TAPEOUT-SIGNOFF-301");
    CHECK(has_message(item, "runs on desktop or in the program's CI"));
  }
  CHECK_FALSE(so::evaluate_ready(run, *profile, so::WaiverEvaluation{}).ready);
}

TEST_CASE("each deck outcome gives its item result", "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  struct Case {
    so::ToolOutcome tool;
    bool write;
    so::Result result;
    std::string code;
  };
  const std::vector<Case> cases = {
      {so::ToolOutcome{2, false, false, "", "deck error: bad layer"}, true, so::Result::fail, "TAPEOUT-SIGNOFF-306"},
      {so::ToolOutcome{0, false, false, "", "no report"}, false, so::Result::fail, "TAPEOUT-SIGNOFF-307"},
      {so::ToolOutcome{0, true, false, "", ""}, false, so::Result::not_run, "TAPEOUT-SIGNOFF-304"},
      {so::ToolOutcome{0, false, true, "", ""}, false, so::Result::not_run, "TAPEOUT-SIGNOFF-305"},
      {so::ToolOutcome{0, false, false, "", ""}, true, so::Result::pass, "TAPEOUT-SIGNOFF-308"},
  };
  for (const auto& c : cases) {
    DefaultRun f{deck_profile()};
    FakeRunner runner{[&f, &c](const so::ToolRequest& r) {
      if (c.write) {
        write_report(f.files, r, lyrdb("top", {}));
      }
      return hefesto::diag::Outcome<so::ToolOutcome>{c.tool};
    }};
    f.context.tool_runner = &runner;
    const auto run = f.run();
    const auto& item = DefaultRun::item(run, "klayout:ihp-sg13g2");
    INFO(c.code);
    CHECK(item.result == c.result);
    CHECK(item.messages.front().code == c.code);
    if (c.code == "TAPEOUT-SIGNOFF-306") {
      CHECK(has_message(item, "bad layer"));  // the log tail
    }
  }
}

TEST_CASE("a missing klayout makes deck items not-run", "[cap:tapeout-signoff-checklist][req:Position on KLayout DRC decks]") {
  DefaultRun f{deck_profile()};
  FakeRunner runner{[](const so::ToolRequest&) { return hefesto::diag::Outcome<so::ToolOutcome>{so::ToolOutcome{}}; }};
  runner.version_ok = false;
  f.context.tool_runner = &runner;
  const auto run = f.run();
  const auto& item = DefaultRun::item(run, "klayout:ihp-sg13g2");
  CHECK(item.result == so::Result::not_run);
  CHECK(item.messages.front().code == "TAPEOUT-SIGNOFF-301");
  CHECK(runner.requests.size() == 1);  // only `klayout -v`
}

TEST_CASE("sidecars round-trip and malformed sidecars are refused",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  hefesto::platform::MemoryFileSystem files;
  REQUIRE(so::write_sidecar(files, "/r.lyrdb.meta.json", so::Sidecar{"ab", 42}).ok());
  CHECK(so::parse_sidecar(files.read("/r.lyrdb.meta.json").value()).value() == so::Sidecar{"ab", 42});
  CHECK(so::sidecar_path("/x/r.lyrdb") == "/x/r.lyrdb.meta.json");
  CHECK(so::parse_sidecar("{\"schema\":2,\"input_sha256\":\"a\",\"input_size\":1}").error().code == "TAPEOUT-SIGNOFF-309");
  CHECK(so::parse_sidecar("{\"schema\":1,\"input_sha256\":\"a\",\"input_size\":-1}").error().code == "TAPEOUT-SIGNOFF-309");
  CHECK(so::parse_sidecar("[").error().code == "TAPEOUT-SIGNOFF-309");
}

TEST_CASE("a sidecar whose schema is not the integer 1 is refused, not converted",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  // Fuzz regressions (fuzz_signoff_lyrdb): an array schema threw out of the
  // reader and 1e96 was converted to int (undefined behaviour).
  for (const char* schema : {"[1]", "1e96", "-1", "1.0", "true", "\"1\"", "18446744073709551617"}) {
    INFO(schema);
    const std::string doc = std::string{"{\"schema\":"} + schema + ",\"input_sha256\":\"a\",\"input_size\":1}";
    auto parsed = so::parse_sidecar(doc);
    REQUIRE_FALSE(parsed.ok());
    CHECK(parsed.error().code == "TAPEOUT-SIGNOFF-309");
  }
  CHECK(so::parse_sidecar("{\"schema\": 1e96}").error().code == "TAPEOUT-SIGNOFF-309");
}

TEST_CASE("Foreign report with a different top cell", "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  const so::RunResult input = attach_input("chip_top", 2048, "aa");
  so::ReportDb report;
  report.top_cell = "chip_core";
  const auto refused = so::match_attached(report, std::nullopt, 2048, input);
  CHECK(refused.match == so::AttachMatch::refused);
  CHECK(refused.reason.find("chip_core") != std::string::npos);
  report.top_cell = "chip_top";
  CHECK(so::match_attached(report, so::Sidecar{"aa", 1}, std::nullopt, input).match == so::AttachMatch::by_hash);
  CHECK(so::match_attached(report, so::Sidecar{"bb", 2048}, std::nullopt, input).match == so::AttachMatch::by_top_and_size);
  CHECK(so::match_attached(report, so::Sidecar{"bb", 2047}, std::nullopt, input).match == so::AttachMatch::refused);
  CHECK(so::match_attached(report, std::nullopt, 2048, input).match == so::AttachMatch::by_top_and_size);
  CHECK(so::match_attached(report, std::nullopt, std::nullopt, input).match == so::AttachMatch::refused);
  CHECK(so::to_string(so::AttachMatch::by_top_and_size) == "matched by top cell and size");
}

TEST_CASE("TAPEOUT-SIGNOFF-11 replay: the captured .lyrdb imports two M2.b markers",
          "[cap:tapeout-signoff-checklist][req:Position on KLayout DRC decks]") {
  const auto path = kGolden / "TAPEOUT-SIGNOFF-11/expected/ihp_m2b.sg13g2_drc.lyrdb";
  if (!std::filesystem::exists(path)) {
    SKIP("TAPEOUT-SIGNOFF-11 not captured");
  }
  auto db = so::parse_lyrdb(read_file(path));
  REQUIRE(db.ok());
  CHECK(db.value().top_cell == "ihp_m2b");
  REQUIRE(db.value().markers.size() == 2);
  so::ItemResult item;
  so::apply_report(item, db.value(), {});
  CHECK(item.result == so::Result::fail);
  for (const auto& m : item.markers) {
    CHECK(m.rule == "M2.b");
    CHECK(m.geometry.kind == so::GeometryKind::edge_pair);
  }
  CHECK(item.markers[0].geometry.points.front() == so::Point{11150, 10000});
}

TEST_CASE("TAPEOUT-SIGNOFF-19 replay: sidecar hash, top cell and size, and a refusal",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  const auto dir = kGolden / "TAPEOUT-SIGNOFF-19";
  if (!std::filesystem::exists(dir / "expected/chip_top.lyrdb")) {
    SKIP("TAPEOUT-SIGNOFF-19 not captured");
  }
  hefesto::platform::MemoryFileSystem files;
  const std::string input = read_file(dir / "input/attach_top.gds");
  hefesto::pdk::Sha256 sha;
  sha.update(input);
  so::RunResult run = attach_input("chip_top", input.size(), sha.finish_hex());
  auto profile = deck_profile();
  for (const char* sub : {"sidecar_hash", "sidecar_size", "plain"}) {
    REQUIRE(files.create_directories(std::string{"/w/"} + sub).ok());
  }
  REQUIRE(files.write_atomic("/w/sidecar_hash/chip_top.lyrdb", read_file(dir / "expected/chip_top.lyrdb")).ok());
  REQUIRE(files.write_atomic("/w/sidecar_hash/chip_top.lyrdb.meta.json",
                             read_file(dir / "input/sidecar_hash/chip_top.lyrdb.meta.json")).ok());
  REQUIRE(files.write_atomic("/w/sidecar_size/chip_top.lyrdb", read_file(dir / "expected/chip_top.lyrdb")).ok());
  REQUIRE(files.write_atomic("/w/sidecar_size/chip_top.lyrdb.meta.json",
                             read_file(dir / "input/sidecar_size/chip_top.lyrdb.meta.json")).ok());
  REQUIRE(files.write_atomic("/w/plain/chip_core.lyrdb", read_file(dir / "expected/chip_core.lyrdb")).ok());
  auto hash = so::attach_report(files, run, profile, "klayout:ihp-sg13g2", "/w/sidecar_hash/chip_top.lyrdb");
  REQUIRE(hash.ok());
  CHECK(hash.value().match == so::AttachMatch::by_hash);
  auto size = so::attach_report(files, run, profile, "klayout:ihp-sg13g2", "/w/sidecar_size/chip_top.lyrdb");
  REQUIRE(size.ok());
  CHECK(size.value().match == so::AttachMatch::by_top_and_size);
  CHECK(has_message(run.items.front(), "matched by top cell and size"));
  so::RunResult fresh = attach_input("chip_top", input.size(), sha.finish_hex());
  auto refused = so::attach_report(files, fresh, profile, "klayout:ihp-sg13g2", "/w/plain/chip_core.lyrdb");
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "TAPEOUT-SIGNOFF-316");
  CHECK(refused.error().text.find("chip_core") != std::string::npos);
  CHECK(fresh.items.front().result == so::Result::not_run);  // the item stays not-run
}
