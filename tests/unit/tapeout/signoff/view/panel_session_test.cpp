// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Sign-off panel's toolkit-free session (openspec/changes/
// m13-tapeout-signoff tasks.md 16.2; design D15): Run on a worker with
// progress and Cancel, the run history, loading a stored run with its
// waivers, and the waive and attach command lines the panel runs.
//
// Owner: SHELL (round 3).

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include "hefesto/platform/services.hpp"
#include "hefesto/tapeout/signoff/view/panel_session.hpp"

namespace so = hefesto::tapeout::signoff;
namespace fs = std::filesystem;

namespace {

constexpr const char* kTag = "[cap:tapeout-signoff-checklist][req:Sign-off panel]";

struct ScratchDir {
  fs::path path;
  explicit ScratchDir(const std::string& name)
      : path(fs::temp_directory_path() / ("hefesto-signoff-panel-" + name + "-" + std::to_string(::getpid()))) {
    fs::remove_all(path);
    fs::create_directories(path);
  }
  ~ScratchDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
  ScratchDir(const ScratchDir&) = delete;
  ScratchDir& operator=(const ScratchDir&) = delete;
};

// `top` with one 1 x 1 um rectangle on 68/20 (hand-written GDS records).
std::string tiny_gds() {
  std::string g;
  const auto rec = [&g](unsigned type, unsigned data, const std::string& body) {
    const auto n = body.size() + 4;
    g.push_back(static_cast<char>((n >> 8U) & 0xFFU));
    g.push_back(static_cast<char>(n & 0xFFU));
    g.push_back(static_cast<char>(type));
    g.push_back(static_cast<char>(data));
    g += body;
  };
  const auto i2 = [](int v) { return std::string{static_cast<char>((v >> 8) & 0xFF), static_cast<char>(v & 0xFF)}; };
  const auto i4 = [&i2](int v) { return i2((v >> 16) & 0xFFFF) + i2(v & 0xFFFF); };
  rec(0x00, 0x02, i2(600));
  rec(0x01, 0x02, std::string(24, '\0'));
  rec(0x02, 0x06, std::string{"lib", 4});
  rec(0x03, 0x05, std::string{"\x3e\x41\x89\x37\x4b\xc6\xa7\xef\x39\x44\xb8\x2f\xa0\x9b\x5a\x54", 16});
  rec(0x05, 0x02, std::string(24, '\0'));
  rec(0x06, 0x06, std::string{"top", 4});
  rec(0x08, 0x00, "");
  rec(0x0d, 0x02, i2(68));
  rec(0x0e, 0x02, i2(20));
  rec(0x10, 0x03, i4(0) + i4(0) + i4(1000) + i4(0) + i4(1000) + i4(1000) + i4(0) + i4(1000) + i4(0) + i4(0));
  rec(0x11, 0x00, "");
  rec(0x07, 0x00, "");
  rec(0x04, 0x00, "");
  return g;
}

/// The results.json of the run the panel shows.
nlohmann::json load_results(const so::SignoffPanelSession& s) {
  std::ifstream in(fs::path{s.report_folder()} / "results.json");
  return nlohmann::json::parse(in);
}

void write_file(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

so::FinishedRun finish(so::SignoffPanelSession& s) {
  s.wait();
  auto finished = s.poll();
  REQUIRE(finished.has_value());
  return *finished;
}

}  // namespace

TEST_CASE("tcl_word quotes free text for the console", kTag) {
  CHECK(so::tcl_word("plain") == "plain");
  CHECK(so::tcl_word("two words") == "{two words}");
  CHECK(so::tcl_word("a } b") == "\"a } b\"");
  CHECK(so::tcl_word("$x [y]") == "{$x [y]}");
  CHECK(so::tcl_word("") == "{}");
}

TEST_CASE("the panel runs sign-off on a worker, then loads the run and its history", kTag) {
  ScratchDir dir{"run"};
  write_file(dir.path / "top.gds", tiny_gds());
  write_file(dir.path / "structural.json", R"({"id": "structural", "version": 1,
      "pdk": {"family": "sky130", "variants": ["sky130A"]}, "checks": [{"id": "top-cell"}, {"id": "density"}]})");
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, false, true}};
  so::SignoffPanelSession s{services.view(), true};
  s.settings().out = (dir.path / "signoff").string();
  CHECK_FALSE(s.start_run());  // no file to check
  s.settings().input = (dir.path / "top.gds").string();
  s.settings().profile = (dir.path / "structural.json").string();
  REQUIRE(s.start_run());
  CHECK(s.model().progress().has_value());  // running state until the worker ends
  const so::FinishedRun finished = finish(s);
  CHECK(finished.ok);
  CHECK(finished.command.starts_with("signoff run -profile "));
  CHECK(finished.result.ends_with(": not ready"));  // density is not available here
  CHECK_FALSE(s.busy());
  CHECK_FALSE(s.model().progress().has_value());
  CHECK_FALSE(s.run_id().empty());
  CHECK(s.history() == std::vector<std::string>{s.run_id()});
  CHECK(fs::exists(s.report_folder() / "results.json"));
  CHECK_FALSE(s.model().rows().empty());
  CHECK_FALSE(s.poll().has_value());  // reported once

  // The dialogs' command lines for the selected item.
  CHECK_FALSE(s.waive_command("why", std::nullopt).has_value());  // nothing selected
  s.model().select("density");
  const auto waive = s.waive_command("not in this build", std::nullopt);
  REQUIRE(waive.has_value());
  CHECK(*waive == "signoff waive density -reason {not in this build} -out " + so::tcl_word(s.settings().out) +
                      " -run " + s.run_id());
  CHECK(s.waive_command("x", 2)->find(" -marker 2 ") != std::string::npos);
  CHECK_FALSE(s.waive_command("", std::nullopt).has_value());
  const auto attach = s.attach_command("/tmp/r.lyrdb");
  REQUIRE(attach.has_value());
  CHECK(attach->starts_with("signoff attach density /tmp/r.lyrdb -out "));
  CHECK_FALSE(s.attach_command("").has_value());

  // A second run: the history lists both, newest first, and loads either.
  REQUIRE(s.start_run());
  (void)finish(s);
  const auto runs = s.history();
  REQUIRE(runs.size() == 2);
  CHECK(runs.front() == s.run_id());
  REQUIRE(s.load(runs.back()).ok());
  CHECK(s.run_id() == runs.back());
  CHECK_FALSE(s.load(std::string{"no-such-run"}).ok());
  CHECK(s.run_id().empty());
}

TEST_CASE("the panel takes the session's providers on the caller's thread and registers them for the run", kTag) {
  struct Provider final : so::ReliabilityProvider {
    so::ProviderOutcome run(const so::ProviderInput& input) override {
      so::ProviderOutcome out;
      out.result = input.top == "top" ? so::Result::pass : so::Result::not_run;
      return out;
    }
  };
  ScratchDir dir{"providers"};
  write_file(dir.path / "top.gds", tiny_gds());
  write_file(dir.path / "em.json", R"({"id": "em", "version": 1,
      "pdk": {"family": "sky130", "variants": ["sky130A"]}, "checks": [{"id": "em-ir", "severity": "blocking"}]})");
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, false, true}};
  so::SignoffPanelSession s{services.view(), true};
  s.settings().out = (dir.path / "signoff").string();
  s.settings().input = (dir.path / "top.gds").string();
  s.settings().profile = (dir.path / "em.json").string();
  REQUIRE(s.start_run());
  CHECK(finish(s).ok);
  const auto em_ir = [&] {
    const nlohmann::json results = load_results(s);
    for (const auto& item : results.at("items")) {
      if (item.at("id") == "em-ir") {
        return item.at("result").get<std::string>();
      }
    }
    return std::string{"no item"};
  };
  CHECK(em_ir() == "not-run");  // the item is not available without them
  int captures = 0;
  std::thread::id captured_on;
  s.set_session_providers([&] {
    ++captures;
    captured_on = std::this_thread::get_id();
    return [](so::ProviderRegistry& registry) { registry.set_reliability(std::make_shared<Provider>()); };
  });
  REQUIRE(s.start_run());
  CHECK(captures == 1);
  CHECK(captured_on == std::this_thread::get_id());
  CHECK(finish(s).ok);
  CHECK(em_ir() == "pass");
}

TEST_CASE("Cancel stops the panel's run and leaves it incomplete", kTag) {
  const fs::path root = fs::path{HEFESTO_SOURCE_DIR} /
                        ".cache/pdks/ciel/sky130/versions/5740c4a81c42f9fe4af5ef2ee258a99151053d28";
  const fs::path input = fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/TAPEOUT/TAPEOUT-SIGNOFF-09/input/tt_um_drc_errors.gds";
  if (!fs::exists(root / "sky130A/libs.tech/magic/sky130A.tech") || !fs::exists(input)) {
    SKIP("pinned sky130A or TAPEOUT-SIGNOFF-09 not available");
  }
  ScratchDir dir{"cancel"};
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {root}, false, true}};
  so::SignoffPanelSession s{services.view(), true};
  s.settings().out = (dir.path / "signoff").string();
  s.settings().input = input.string();
  REQUIRE(s.start_run());
  s.cancel();  // long before the technology is loaded and the DRC runs
  const so::FinishedRun finished = finish(s);
  CHECK(finished.ok);
  CHECK(finished.result.find("incomplete (cancelled)") != std::string::npos);
}
