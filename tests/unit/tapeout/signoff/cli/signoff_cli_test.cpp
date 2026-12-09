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

#include "external_tool_runner_posix.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/services.hpp"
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
