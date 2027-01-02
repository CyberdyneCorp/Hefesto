// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --signoff` and the POSIX tool runner (openspec/changes/
// m13-tapeout-signoff tasks.md 14.2, 15.1; design D3 CMD, D8,
// Q-TAPEOUT-61, -67). The runner is driven with /bin/sh scripts that
// sleep, fork a child, write large output and exit with chosen codes;
// KLayout itself never runs here (P-18).
//
// Owner: CMD and HOSTS (m13-tapeout-signoff).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <signal.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#include "external_tool_runner_posix.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "options.hpp"
#include "signoff_mode.hpp"

namespace fs = std::filesystem;
namespace so = hefesto::tapeout::signoff;
using hefesto::cli::PosixExternalToolRunner;

namespace {

const fs::path kGolden = fs::path(HEFESTO_SOURCE_DIR) / "tests/golden/TAPEOUT";

struct ScratchDir {
  fs::path path;
  explicit ScratchDir(std::string_view name)
      : path(fs::temp_directory_path() / ("hefesto-signoff-cli-" + std::string{name} + "-" + std::to_string(::getpid()))) {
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

struct CollectSink final : hefesto::diag::DiagnosticSink {
  void emit(const hefesto::diag::Diagnostic& d) override { codes.push_back(d.code); }
  std::vector<std::string> codes;
};

so::ToolRequest shell(const fs::path& dir, std::string script) {
  so::ToolRequest r;
  r.program = "/bin/sh";
  r.args = {"-c", std::move(script)};
  r.working_directory = dir;
  r.stdout_path = dir / "out.log";
  r.stderr_path = dir / "err.log";
  return r;
}

std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write_file(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

struct GdsRect {
  int layer;
  int datatype;
  int x0, y0, x1, y1;
};

// One `top` cell with `rects` (hand-written GDS records, 0.001 um units).
std::string rects_gds(const std::string& top, const std::vector<GdsRect>& rects) {
  std::string g;
  const auto rec = [&g](std::uint8_t type, std::uint8_t data, const std::string& body) {
    const auto n = static_cast<std::uint16_t>(body.size() + 4);
    g.push_back(static_cast<char>(n >> 8U));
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
  std::string name = top;
  if (name.size() % 2 != 0) name.push_back('\0');
  rec(0x06, 0x06, name);
  for (const GdsRect& r : rects) {
    rec(0x08, 0x00, "");
    rec(0x0d, 0x02, i2(r.layer));
    rec(0x0e, 0x02, i2(r.datatype));
    rec(0x10, 0x03, i4(r.x0) + i4(r.y0) + i4(r.x1) + i4(r.y0) + i4(r.x1) + i4(r.y1) + i4(r.x0) + i4(r.y1) + i4(r.x0) +
                        i4(r.y0));
    rec(0x11, 0x00, "");
  }
  rec(0x07, 0x00, "");
  rec(0x04, 0x00, "");
  return g;
}

// One `top` cell with a 1 x 1 um rectangle on 68/20 (hand-written GDS records).
std::string tiny_gds() {
  std::string g;
  const auto rec = [&g](std::uint8_t type, std::uint8_t data, const std::string& body) {
    const auto n = static_cast<std::uint16_t>(body.size() + 4);
    g.push_back(static_cast<char>(n >> 8U));
    g.push_back(static_cast<char>(n & 0xFFU));
    g.push_back(static_cast<char>(type));
    g.push_back(static_cast<char>(data));
    g += body;
  };
  const auto i2 = [](int v) { return std::string{static_cast<char>((v >> 8) & 0xFF), static_cast<char>(v & 0xFF)}; };
  const auto i4 = [&i2](int v) { return i2((v >> 16) & 0xFFFF) + i2(v & 0xFFFF); };
  rec(0x00, 0x02, i2(600));
  rec(0x01, 0x02, std::string(24, '\0'));
  rec(0x02, 0x06, "lib\0");
  // UNITS 1e-3, 1e-9 as GDS reals.
  rec(0x03, 0x05, std::string{"\x3e\x41\x89\x37\x4b\xc6\xa7\xef\x39\x44\xb8\x2f\xa0\x9b\x5a\x54", 16});
  rec(0x05, 0x02, std::string(24, '\0'));
  rec(0x06, 0x06, "top\0");
  rec(0x08, 0x00, "");
  rec(0x0d, 0x02, i2(68));
  rec(0x0e, 0x02, i2(20));
  rec(0x10, 0x03, i4(0) + i4(0) + i4(1000) + i4(0) + i4(1000) + i4(1000) + i4(0) + i4(1000) + i4(0) + i4(0));
  rec(0x11, 0x00, "");
  rec(0x07, 0x00, "");
  rec(0x04, 0x00, "");
  return g;
}

int headless(const hefesto::cli::SignoffModeOptions& options, std::vector<fs::path> pdk_roots, CollectSink& sink,
             std::string* printed = nullptr) {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, std::move(pdk_roots), false, true}};
  std::ostringstream out;
  const int status = hefesto::cli::run_signoff_mode(options, services.view(), true, so::KlayoutSettings{}, sink, out);
  if (printed != nullptr) {
    *printed = out.str();
  }
  return status;
}

}  // namespace

TEST_CASE("the POSIX runner reports exit codes, environment and working directory",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  ScratchDir dir{"exit"};
  PosixExternalToolRunner runner;
  const std::atomic<bool> cancel{false};
  auto request = shell(dir.path, "echo \"$PDK:$(pwd)\"; echo oops >&2; exit 3");
  request.environment = {{"PDK", "sky130A"}};
  auto ran = runner.run(request, cancel, std::chrono::seconds{30});
  REQUIRE(ran.ok());
  CHECK(ran.value().exit_code == 3);
  CHECK_FALSE(ran.value().timed_out);
  CHECK(ran.value().stdout_tail == "sky130A:" + fs::canonical(dir.path).string() + "\n");
  CHECK(ran.value().stderr_tail == "oops\n");
  CHECK(read_file(dir.path / "err.log") == "oops\n");
  so::ToolRequest missing = request;
  missing.program = "/no/such/klayout";
  auto failed = runner.run(missing, cancel, std::chrono::seconds{30});
  REQUIRE_FALSE(failed.ok());
  CHECK(failed.error().code == "TAPEOUT-SIGNOFF-314");
}

TEST_CASE("the POSIX runner keeps the last 1 MiB of each log", "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  ScratchDir dir{"tail"};
  PosixExternalToolRunner runner;
  const std::atomic<bool> cancel{false};
  auto ran = runner.run(shell(dir.path, "head -c 3000000 /dev/zero | tr '\\0' 'x'; printf END"), cancel,
                        std::chrono::seconds{60});
  REQUIRE(ran.ok());
  CHECK(fs::file_size(dir.path / "out.log") == 3000003);
  CHECK(ran.value().stdout_tail.size() == so::kToolLogTail);
  CHECK(ran.value().stdout_tail.ends_with("xEND"));
}

TEST_CASE("the POSIX runner stops a deck and its children on timeout and on cancel",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  for (const bool cancel_it : {false, true}) {
    ScratchDir dir{cancel_it ? "cancel" : "timeout"};
    PosixExternalToolRunner runner{std::chrono::milliseconds{500}};
    std::atomic<bool> cancel{false};
    std::thread canceller;
    if (cancel_it) {
      canceller = std::thread{[&cancel] {
        std::this_thread::sleep_for(std::chrono::milliseconds{700});
        cancel = true;
      }};
    }
    const auto started = std::chrono::steady_clock::now();
    auto ran = runner.run(shell(dir.path, "sleep 60 & echo $! > child.pid; trap '' TERM; wait"), cancel,
                          std::chrono::seconds{cancel_it ? 60 : 1});
    if (canceller.joinable()) {
      canceller.join();
    }
    REQUIRE(ran.ok());
    CHECK(ran.value().cancelled == cancel_it);
    CHECK(ran.value().timed_out == !cancel_it);
    CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds{10});
    const pid_t child = std::stoi(read_file(dir.path / "child.pid"));
    bool gone = false;
    for (int i = 0; i < 100 && !gone; ++i) {
      gone = ::kill(child, 0) != 0 && errno == ESRCH;
      std::this_thread::sleep_for(std::chrono::milliseconds{20});
    }
    CHECK(gone);  // no child left
  }
}

TEST_CASE("the POSIX runner reports a tool it cannot wait for instead of spinning to the timeout",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  // Under SIGCHLD = SIG_IGN (a host may set it) the child is reaped by the
  // kernel, so waiting fails with ECHILD: an error at once, never exit 0.
  ScratchDir dir{"echild"};
  PosixExternalToolRunner runner{std::chrono::milliseconds{200}};
  const std::atomic<bool> cancel{false};
  struct sigaction ignore{};
  struct sigaction saved{};
  ignore.sa_handler = SIG_IGN;
  sigemptyset(&ignore.sa_mask);
  REQUIRE(::sigaction(SIGCHLD, &ignore, &saved) == 0);
  const auto started = std::chrono::steady_clock::now();
  auto ran = runner.run(shell(dir.path, "exit 0"), cancel, std::chrono::seconds{5});
  const auto took = std::chrono::steady_clock::now() - started;
  REQUIRE(::sigaction(SIGCHLD, &saved, nullptr) == 0);
  REQUIRE_FALSE(ran.ok());
  CHECK(ran.error().code == "TAPEOUT-SIGNOFF-314");
  CHECK(took < std::chrono::seconds{4});
}

TEST_CASE("the POSIX runner kills a child the tool leaves behind when it exits",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  ScratchDir dir{"orphan"};
  PosixExternalToolRunner runner;
  const std::atomic<bool> cancel{false};
  auto ran = runner.run(shell(dir.path, "sleep 60 & echo $! > child.pid; exit 0"), cancel, std::chrono::seconds{30});
  REQUIRE(ran.ok());
  CHECK(ran.value().exit_code == 0);
  const pid_t child = std::stoi(read_file(dir.path / "child.pid"));
  bool gone = false;
  for (int i = 0; i < 100 && !gone; ++i) {
    gone = ::kill(child, 0) != 0 && errno == ESRCH;
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
  }
  CHECK(gone);
}

TEST_CASE("hefesto-cli --signoff parses with --profile and --out and refuses other modes",
          "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  const std::vector<std::string_view> args = {"--signoff", "top.gds", "--profile", "generic-sky130", "--out=o"};
  const auto parsed = hefesto::cli::parse_args(args);
  REQUIRE_FALSE(parsed.error.has_value());
  REQUIRE(parsed.options.signoff.has_value());
  CHECK(parsed.options.signoff->input == "top.gds");
  CHECK(parsed.options.signoff->profile == "generic-sky130");
  CHECK(parsed.options.signoff->out == fs::path{"o"});
  const std::vector<std::string_view> bad = {"--signoff", "top.gds", "script.tcl"};
  CHECK(hefesto::cli::parse_args(bad).error.has_value());
  const std::vector<std::string_view> orphan = {"--profile", "x"};
  CHECK(hefesto::cli::parse_args(orphan).error.has_value());
  CHECK(hefesto::cli::klayout_settings({{"signoff.klayout_path", "/opt/kl"}, {"signoff.klayout_timeout_s", "60"}}).timeout ==
        std::chrono::seconds{60});
  CHECK(hefesto::cli::klayout_settings({{"signoff.klayout_timeout_s", "-5"}}).timeout == std::chrono::hours{4});
}

TEST_CASE("Unknown profile", "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  ScratchDir dir{"unknown"};
  write_file(dir.path / "top.gds", tiny_gds());
  CollectSink sink;
  const int status = headless({dir.path / "top.gds", "no-such-profile", dir.path / "signoff"}, {}, sink);
  CHECK(status == 2);
  CHECK(sink.codes == std::vector<std::string>{"TAPEOUT-SIGNOFF-001"});
  CHECK_FALSE(fs::exists(dir.path / "signoff"));
  CHECK(headless({dir.path / "missing.gds", "generic-sky130", dir.path / "signoff"}, {}, sink) == 2);
}

TEST_CASE("hefesto-cli --signoff exits 0 when ready, 1 when not ready and 3 when the run cannot complete",
          "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  ScratchDir dir{"exits"};
  write_file(dir.path / "top.gds", tiny_gds());
  // A PDK root with the technology the PDK store finds and a .lyp listing 68/20.
  write_file(dir.path / "pdk/sky130A/libs.tech/magic/sky130A.tech", "tech\nend\n");
  write_file(dir.path / "pdk/sky130A/libs.tech/klayout/tech/sky130A.lyp",
             "<layer-properties><properties><source>68/20@1</source></properties></layer-properties>");
  write_file(dir.path / "structural.json",
             R"({"id": "structural", "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A"]},
                 "checks": [{"id": "top-cell"}]})");
  CollectSink sink;
  std::string printed;
  CHECK(headless({dir.path / "top.gds", (dir.path / "structural.json").string(), dir.path / "a"}, {dir.path / "pdk"}, sink,
                 &printed) == 0);
  CHECK(printed.find(": ready") != std::string::npos);
  CHECK(headless({dir.path / "top.gds", "generic-sky130", dir.path / "b"}, {dir.path / "pdk"}, sink) == 1);
  write_file(dir.path / "not-a-folder", "x");
  CHECK(headless({dir.path / "top.gds", "generic-sky130", dir.path / "not-a-folder"}, {dir.path / "pdk"}, sink) == 3);
}

TEST_CASE("hefesto-cli --signoff looks for stored EM and IR runs of the top cell",
          "[cap:reliability-em-check][req:Sign-off checklist item]") {
  ScratchDir dir{"em-ir"};
  write_file(dir.path / "top.gds", tiny_gds());
  write_file(dir.path / "em.json", R"({"id": "em", "version": 1,
      "pdk": {"family": "sky130", "variants": ["sky130A"]}, "checks": [{"id": "em-ir", "severity": "blocking"}]})");
  const hefesto::editor::EditorState editor;
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, false, true}};
  const hefesto::cli::SignoffModeOptions options{dir.path / "top.gds", (dir.path / "em.json").string(), dir.path / "out", {}};
  CollectSink sink;
  std::ostringstream out;
  CHECK(hefesto::cli::run_signoff_mode(options, services.view(), true, so::KlayoutSettings{}, sink, out, &editor) == 1);
  std::string results;
  for (const auto& entry : fs::recursive_directory_iterator(dir.path / "out")) {
    if (entry.path().filename() == "results.json") {
      results = read_file(entry.path());
    }
  }
  CHECK(results.find("not run: no EM run of top is stored") != std::string::npos);
  CHECK(results.find("not available in this build") == std::string::npos);
}

TEST_CASE("Default PDK variant", "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  // Q-TAPEOUT-345: the first installed variant of the profile, else its
  // first one; --pdk names one.
  ScratchDir dir{"variant"};
  write_file(dir.path / "top.gds", tiny_gds());
  write_file(dir.path / "pdk/sky130B/libs.tech/magic/sky130B.tech", "tech\nend\n");
  write_file(dir.path / "two.json",
             R"({"id": "two", "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A", "sky130B"]},
                 "checks": [{"id": "top-cell"}]})");
  hefesto::cli::SignoffModeOptions options{dir.path / "top.gds", (dir.path / "two.json").string(), dir.path / "out", {}};
  CollectSink sink;
  std::string printed;
  (void)headless(options, {dir.path / "pdk"}, sink, &printed);
  CHECK(printed.find("  pdk: sky130B\n") != std::string::npos);
  (void)headless(options, {}, sink, &printed);  // none installed
  CHECK(printed.find("  pdk: sky130A\n") != std::string::npos);
  options.pdk = "sky130A";
  (void)headless(options, {dir.path / "pdk"}, sink, &printed);
  CHECK(printed.find("  pdk: sky130A\n") != std::string::npos);
}

TEST_CASE("TAPEOUT-SIGNOFF-16 replay: headless reports and exit codes",
          "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  const fs::path root = fs::path{HEFESTO_SOURCE_DIR} / ".cache/pdks/ciel/sky130/versions/5740c4a81c42f9fe4af5ef2ee258a99151053d28";
  const fs::path input = kGolden / "TAPEOUT-SIGNOFF-16/input/headless_top.gds";
  if (!fs::exists(root / "sky130A/libs.tech/magic/sky130A.tech") || !fs::exists(input)) {
    SKIP("pinned sky130A or TAPEOUT-SIGNOFF-16 not available");
  }
  ScratchDir dir{"replay16"};
  CollectSink sink;
  CHECK(headless({input, "generic-sky130", dir.path / "out"}, {root}, sink) == 1);
  const auto latest = so::read_latest(*std::make_unique<hefesto::platform::LocalFileSystem>(), dir.path / "out");
  REQUIRE(latest.ok());
  REQUIRE(latest.value().has_value());
  const fs::path folder = dir.path / "out" / latest.value()->run_id;
  for (const char* name : {"results.json", "results.md", "results.xml"}) {
    CHECK(fs::exists(folder / name));
  }
  hefesto::platform::LocalFileSystem files;
  auto results = so::load_results_json(files, folder / "results.json");
  REQUIRE(results.ok());
  CHECK_FALSE(results.value().ready);
  for (const auto& item : results.value().run.items) {
    if (item.id == "magic-drc") {
      CHECK(item.result == so::Result::pass);
    }
  }
  CHECK(headless({input, "no-such-profile", dir.path / "bad"}, {root}, sink) == 2);
  CHECK_FALSE(fs::exists(dir.path / "bad"));
}

namespace {

const fs::path kPinnedRoots = fs::path{HEFESTO_SOURCE_DIR} / ".cache/pdks/ciel";
constexpr const char* kPin = "5740c4a81c42f9fe4af5ef2ee258a99151053d28";

fs::path pinned_root(const char* family) { return kPinnedRoots / family / "versions" / kPin; }

// The latest run's results.json under `out`.
nlohmann::json latest_results(const fs::path& out) {
  hefesto::platform::LocalFileSystem files;
  const auto latest = so::read_latest(files, out);
  REQUIRE(latest.ok());
  REQUIRE(latest.value().has_value());
  return nlohmann::json::parse(read_file(out / latest.value()->run_id / "results.json"));
}

const nlohmann::json* result_item(const nlohmann::json& doc, std::string_view id) {
  for (const auto& item : doc["items"]) {
    if (item["id"] == id) {
      return &item;
    }
  }
  return nullptr;
}

bool any_message_has(const nlohmann::json& item, std::string_view fragment) {
  for (const auto& m : item["messages"]) {
    if (m["text"].get<std::string>().find(fragment) != std::string::npos) {
      return true;
    }
  }
  return false;
}

// A `signoff` console on the local file system with the pinned PDK roots.
struct LocalConsole {
  hefesto::platform::PortableServices services;
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher;

  explicit LocalConsole(std::vector<fs::path> roots)
      : services{hefesto::platform::PortableOptions{{}, std::move(roots), false, true}} {
    REQUIRE(hefesto::cmd::register_all_commands(registry));
    dispatcher = std::make_unique<hefesto::cmd::Dispatcher>(registry, services.view(), project, script);
  }

  hefesto::cmd::CommandResult signoff(std::vector<std::string> args) {
    hefesto::cmd::Invocation inv;
    inv.name = "signoff";
    inv.args = std::move(args);
    return dispatcher->execute(inv);
  }
};

}  // namespace

// Round 3 (tasks.md 8.3, 18.1): the program profile ids resolve through the
// shuttle change's built-in program profiles (Q-TAPEOUT-320), so the case's
// two runs replay with their own profiles. The layer item needs the pinned
// PDK's .lyp files (KLayout technology folders), which CI's PDK cache has.
TEST_CASE("TAPEOUT-SIGNOFF-04 replay: layer-map sanity with the program profiles",
          "[cap:tapeout-signoff-checklist][req:Layer-map sanity]") {
  const fs::path sky = pinned_root("sky130");
  const fs::path gf = pinned_root("gf180mcu");
  const fs::path tt_input = kGolden / "TAPEOUT-SIGNOFF-04/input/tt_um_layers.gds";
  const fs::path ws_input = kGolden / "TAPEOUT-SIGNOFF-04/input/ws_metaltop.gds";
  if (!fs::exists(sky / "sky130A/libs.tech/klayout/tech/sky130A.lyp") ||
      !fs::exists(gf / "gf180mcuD/libs.tech/klayout/tech/gf180mcu.lyp") || !fs::exists(tt_input)) {
    SKIP("pinned sky130A/gf180mcuD .lyp files or TAPEOUT-SIGNOFF-04 not available");
  }
  ScratchDir dir{"replay04"};
  CollectSink sink;
  CHECK(headless({tt_input, "tinytapeout-sky130A", dir.path / "tt"}, {sky}, sink) == 1);
  const auto tt = latest_results(dir.path / "tt");
  CHECK(tt["profile"]["id"] == "tinytapeout-sky130A");
  const auto* layers = result_item(tt, "layers");
  REQUIRE(layers != nullptr);
  CHECK((*layers)["result"] == "fail");
  CHECK(any_message_has(*layers, "(68, 99)"));
  CHECK(any_message_has(*layers, "met5"));

  CHECK(headless({ws_input, "waferspace-gf180mcu", dir.path / "ws"}, {gf}, sink) == 1);
  const auto ws = latest_results(dir.path / "ws");
  const auto* ws_layers = result_item(ws, "layers");
  REQUIRE(ws_layers != nullptr);
  CHECK((*ws_layers)["result"] == "fail");
  CHECK(any_message_has(*ws_layers, "53, 0"));
}

// Round 3 (tasks.md 12.2, 18.1): the waiver lapse and the Tiny Tapeout
// refusal. The case's `first` and `moved` runs share one project (one
// waiver store), so both write under the same output folder here.
//
// The case's hand oracle expects a Magic DRC marker on its 0.10 um met1
// strap at x = 20 um, but Magic does not flag a strap at that place: the
// captured Magic report of TAPEOUT-SIGNOFF-09 (the same tile with straps at
// x = 20, 30 and 40 um) lists only the straps at 30 and 40 um, and
// Hefesto's Magic DRC, which replays that report byte for byte, finds none
// on the case's file either. The waiver steps therefore run on
// TAPEOUT-SIGNOFF-09's tile (straps at 20, 30 and 40 um; all moved by 5 nm
// for `moved`); the case's own input is still checked for the refusal and
// the DRC verdict. Both markers are waived, so the item reads `waived` as
// the case's single marker would.
// GOLDEN moves the strap in signoff_cases.py (open item of round 3).
TEST_CASE("TAPEOUT-SIGNOFF-15 replay: a waiver lapses and a Tiny Tapeout boundary waiver is refused",
          "[cap:tapeout-signoff-checklist][req:Waivers]") {
  const fs::path sky = pinned_root("sky130");
  const fs::path case_first = kGolden / "TAPEOUT-SIGNOFF-15/input/waive_a/tt_um_waive.gds";
  if (!fs::exists(sky / "sky130A/libs.tech/magic/sky130A.tech") || !fs::exists(case_first)) {
    SKIP("pinned sky130A or TAPEOUT-SIGNOFF-15 not available");
  }
  ScratchDir dir{"replay15"};
  const auto tile = [](int shift) {
    std::vector<GdsRect> rects{GdsRect{235, 4, 0, 0, 161000, 111520}, GdsRect{68, 20, 10000, 10000, 11000, 11000}};
    for (int k = 0; k < 3; ++k) {  // TAPEOUT-SIGNOFF-09's straps: Magic flags the last two
      rects.push_back(GdsRect{68, 20, 20000 + 10000 * k + shift, 20000, 20100 + 10000 * k + shift, 22000});
    }
    return rects_gds("tt_um_waive", rects);
  };
  write_file(dir.path / "a/tt_um_waive.gds", tile(0));
  write_file(dir.path / "b/tt_um_waive.gds", tile(5));
  const fs::path first = dir.path / "a/tt_um_waive.gds";
  const fs::path moved = dir.path / "b/tt_um_waive.gds";
  LocalConsole c{{sky}};
  const std::string out = (dir.path / "out").string();
  REQUIRE(c.signoff({"run", "-profile", "generic-sky130", "-out", (dir.path / "case").string(), case_first.string()}).ok());
  CHECK((*result_item(latest_results(dir.path / "case"), "magic-drc"))["result"] == "pass");  // as Magic (see above)

  REQUIRE(c.signoff({"run", "-profile", "generic-sky130", "-out", out, first.string()}).ok());
  const auto before = latest_results(dir.path / "out");
  REQUIRE(result_item(before, "magic-drc") != nullptr);
  REQUIRE((*result_item(before, "magic-drc"))["result"] == "fail");
  REQUIRE(c.signoff({"waive", "magic-drc", "-marker", "1", "-reason", "accepted narrow strap", "-out", out}).ok());
  // One of the two markers waived: the item still fails.
  CHECK((*result_item(latest_results(dir.path / "out"), "magic-drc"))["result"] == "fail");
  REQUIRE(c.signoff({"waive", "magic-drc", "-marker", "2", "-reason", "accepted narrow strap", "-out", out}).ok());
  const auto waived = latest_results(dir.path / "out");
  CHECK((*result_item(waived, "magic-drc"))["result"] == "waived");  // oracle run `first`

  REQUIRE(c.signoff({"run", "-profile", "generic-sky130", "-out", out, moved.string()}).ok());
  const auto lapsed = latest_results(dir.path / "out");
  const auto* drc = result_item(lapsed, "magic-drc");
  REQUIRE(drc != nullptr);
  CHECK((*drc)["result"] == "fail");  // oracle run `moved`
  REQUIRE((*drc)["waivers"].size() == 2);  // both marker waivers, now lapsed
  CHECK((*drc)["waivers"][0]["state"] == "lapsed");
  CHECK((*drc)["waivers"][1]["state"] == "lapsed");
  CHECK_FALSE(lapsed["ready"].get<bool>());

  const std::string tt_out = (dir.path / "tt").string();
  REQUIRE(c.signoff({"run", "-profile", "tinytapeout-sky130A", "-out", tt_out, case_first.string()}).ok());
  const auto refused = c.signoff({"waive", "boundary", "-reason", "boundary checked by hand", "-out", tt_out});
  REQUIRE_FALSE(refused.ok());
  REQUIRE_FALSE(refused.diagnostics.empty());
  CHECK(refused.diagnostics.front().code == "TAPEOUT-SIGNOFF-505");
  CHECK(refused.diagnostics.front().text.find("precheck") != std::string::npos);  // oracle run `tt`
}

// Round 3 (tasks.md 15.2): a deck item end to end through the POSIX runner,
// with a stub `klayout` script that answers -v and writes the .lyrdb the
// deck invocation names (`-rd report=...`); KLayout itself never runs here
// (P-18). The desktop target runs the same test through its runner
// (tests/unit/shell/signoff_shell_test.cpp).
TEST_CASE("a deck item runs end to end with a stub klayout that writes a .lyrdb",
          "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]") {
  ScratchDir dir{"deck"};
  write_file(dir.path / "top.gds", tiny_gds());
  write_file(dir.path / "pdk/sky130A/libs.tech/magic/sky130A.tech", "tech\nend\n");
  write_file(dir.path / "pdk/sky130A/libs.tech/klayout/drc/stub.drc", "# stub deck\n");
  write_file(dir.path / "deck.json",
             R"({"id": "deck", "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A"]},
                 "checks": [{"id": "top-cell"}, {"id": "klayout:stub", "deck": "libs.tech/klayout/drc/stub.drc",
                             "variables": {"feol": "true"}}]})");
  write_file(dir.path / "klayout",
             "#!/bin/sh\n"
             "if [ \"$1\" = \"-v\" ]; then echo 'KLayout 0.30.0'; exit 0; fi\n"
             "report=''\n"
             "for a in \"$@\"; do case \"$a\" in report=*) report=\"${a#report=}\";; esac; done\n"
             "cat > \"$report\" <<'EOF'\n"
             "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
             "<report-database><top-cell>top</top-cell><categories><category><name>M2.b</name></category>"
             "</categories><cells><cell><name>top</name></cell></cells><items><item><category>'M2.b'</category>"
             "<cell>top</cell><values><value>box: (0,0;0.5,0.25)</value></values></item></items></report-database>\n"
             "EOF\n");
  fs::permissions(dir.path / "klayout", fs::perms::owner_all);
  hefesto::platform::PortableServices services{
      hefesto::platform::PortableOptions{{}, {dir.path / "pdk"}, false, true}};
  CollectSink sink;
  std::ostringstream printed;
  so::KlayoutSettings klayout;
  klayout.executable = (dir.path / "klayout").string();
  klayout.timeout = std::chrono::seconds{60};
  const int status = hefesto::cli::run_signoff_mode({dir.path / "top.gds", (dir.path / "deck.json").string(),
                                                     dir.path / "out"},
                                                    services.view(), true, klayout, sink, printed);
  CHECK(status == 1);  // the deck reported a violation
  const auto doc = latest_results(dir.path / "out");
  const auto* deck = result_item(doc, "klayout:stub");
  REQUIRE(deck != nullptr);
  CHECK((*deck)["result"] == "fail");
  REQUIRE((*deck)["markers"].size() == 1);
  CHECK((*deck)["markers"][0]["rule"] == "M2.b");
  CHECK((*deck)["markers"][0]["geometry"]["points"][1][0] == 500);  // 0.5 um in nm
  CHECK((*deck)["fingerprint"].contains("klayout"));                // `klayout -v` recorded
  so::set_signoff_host(nullptr);
}

namespace {

// The items of one oracle.json run: each listed item, and the result of
// every item whose id starts with a `match` prefix ("klayout:*").
void compare_oracle_run(const nlohmann::json& want, const nlohmann::json& got) {
  CHECK(got["ready"] == want["ready"]);
  for (const auto& item : want["items"]) {
    INFO(item["id"].get<std::string>());
    const auto* found = result_item(got, item["id"].get<std::string>());
    REQUIRE(found != nullptr);
    for (const char* key : {"result", "severity"}) {
      if (item.contains(key)) {
        CHECK((*found)[key] == item[key]);
      }
    }
  }
  for (const auto& [pattern, expected] : want["match"].items()) {
    const std::string prefix = pattern.substr(0, pattern.find('*'));
    for (const auto& item : got["items"]) {
      if (item["id"].get<std::string>().starts_with(prefix)) {
        INFO(item["id"].get<std::string>());
        CHECK(item["result"] == expected["result"]);
      }
    }
  }
}

// The run called `name` of a case file.
nlohmann::json named_run(const fs::path& file, const std::string& name) {
  const nlohmann::json doc = nlohmann::json::parse(read_file(file));
  for (const auto& run : doc["runs"]) {
    if (run["name"] == name) {
      return run;
    }
  }
  FAIL("no run " << name << " in " << file.string());
  return {};
}

}  // namespace

// Round 4 (tasks.md 18.1): the generic profiles with the registered seal
// ring and density providers. One difference from the case as written: its
// oracle expects `density` not-run because "no density provider" is its
// premise; with the provider the item has the density check's verdict
// (scenario "Density by the density check"), checked here by itself. The run
// names no variant: gf180mcuD, the only one installed, is found
// (Q-TAPEOUT-345).
TEST_CASE("TAPEOUT-SIGNOFF-22 replay: the generic profiles with the registered providers",
          "[cap:tapeout-signoff-checklist][req:Checklist profiles][req:Results from other capabilities]") {
  struct Run {
    std::string name;
    std::string variant;
    fs::path root;
    std::string density;
  };
  const Run run = GENERATE(
      Run{"sky130", "sky130A", pinned_root("sky130"), "not-run"},  // under 700 um: TAPEOUT-DENSITY-001
      Run{"gf180mcu", "gf180mcuD", pinned_root("gf180mcu"), "fail"},
      Run{"ihp-sg13g2", "ihp-sg13g2", kPinnedRoots / "ihp-sg13/versions/5e6d592e4002946a4616f798c357f0f3c06cf3b6", "fail"});
  const fs::path folder = kGolden / "TAPEOUT-SIGNOFF-22";
  if (!fs::exists(run.root) || !fs::exists(folder / "oracle.json")) {
    SKIP("the pinned PDK of " << run.name << " or TAPEOUT-SIGNOFF-22 is not available");
  }
  INFO(run.name);
  const nlohmann::json command = named_run(folder / "cmd.json", run.name);
  nlohmann::json want = named_run(folder / "oracle.json", run.name);
  std::erase_if(want["items"].get_ref<nlohmann::json::array_t&>(),
                [](const nlohmann::json& item) { return item["id"] == "density"; });
  ScratchDir dir{"replay22-" + run.name};
  LocalConsole console{{run.root}};
  CHECK(console
            .signoff({"run", "-profile", command["profile"].get<std::string>(), "-out",
                      (dir.path / "out").string(), (folder / command["input"].get<std::string>()).string()})
            .ok());
  const auto got = latest_results(dir.path / "out");
  compare_oracle_run(want, got);
  CHECK(got["pdk"]["variant"] == run.variant);
  const auto* density = result_item(got, "density");
  REQUIRE(density != nullptr);
  CHECK((*density)["result"] == run.density);
}
