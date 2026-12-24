// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop side of the sign-off checklist (openspec/changes/
// m13-tapeout-signoff tasks.md 15.2, 16.2; design D8, D15, Q-TAPEOUT-324):
// the desktop's ExternalToolRunner (the CLI's POSIX runner compiled into
// the desktop target) through the same checks as the CLI's tests, an end-to
// -end deck run with a stub `klayout` script that writes a .lyrdb, Window >
// Sign-off, and `signoff panel` reaching the desktop host. No window is
// opened; KLayout never runs here (P-18).
//
// Owner: HOSTS and SHELL (m13-tapeout-signoff round 3).

#include <catch2/catch_test_macros.hpp>

#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/shell/menu_bar_model.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "signoff_menu.hpp"
#include "signoff_tool_runner.hpp"

namespace fs = std::filesystem;
namespace so = hefesto::tapeout::signoff;
using hefesto::shell::DesktopSignoffHost;

namespace {

constexpr const char* kRunnerTag = "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]";
constexpr const char* kPanelTag = "[cap:tapeout-signoff-checklist][req:Sign-off panel]";

struct ScratchDir {
  fs::path path;
  explicit ScratchDir(const std::string& name)
      : path(fs::temp_directory_path() / ("hefesto-shell-signoff-" + name + "-" + std::to_string(::getpid()))) {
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

void write_file(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

so::ToolRequest shell(const fs::path& dir, std::string script) {
  so::ToolRequest r;
  r.program = "/bin/sh";
  r.args = {"-c", std::move(script)};
  r.working_directory = dir;
  r.stdout_path = dir / "out.log";
  r.stderr_path = dir / "err.log";
  return r;
}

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

}  // namespace

TEST_CASE("the desktop runner reports exit codes, environment and working directory", kRunnerTag) {
  ScratchDir dir{"exit"};
  auto runner = hefesto::shell::make_desktop_tool_runner();
  REQUIRE(runner->supported());
  so::ToolRequest r = shell(dir.path, "echo \"$HEFESTO_X\" > env.txt; pwd > pwd.txt; exit 3");
  r.environment = {{"HEFESTO_X", "x-value"}};
  const std::atomic<bool> cancel{false};
  auto outcome = runner->run(r, cancel, std::chrono::seconds{30});
  REQUIRE(outcome.ok());
  CHECK(outcome.value().exit_code == 3);
  CHECK_FALSE(outcome.value().timed_out);
  CHECK(read_file(dir.path / "env.txt") == "x-value\n");
  CHECK(fs::equivalent(fs::path{read_file(dir.path / "pwd.txt").substr(0, read_file(dir.path / "pwd.txt").size() - 1)},
                       dir.path));
}

TEST_CASE("the desktop runner stops a deck on timeout and on cancel", kRunnerTag) {
  ScratchDir dir{"stop"};
  auto runner = hefesto::shell::make_desktop_tool_runner();
  const std::atomic<bool> never{false};
  auto timed = runner->run(shell(dir.path, "sleep 30"), never, std::chrono::seconds{1});
  REQUIRE(timed.ok());
  CHECK(timed.value().timed_out);
  std::atomic<bool> cancel{false};
  std::thread stopper([&cancel] {
    std::this_thread::sleep_for(std::chrono::milliseconds{300});
    cancel.store(true);
  });
  auto cancelled = runner->run(shell(dir.path, "sleep 30"), cancel, std::chrono::seconds{60});
  stopper.join();
  REQUIRE(cancelled.ok());
  CHECK(cancelled.value().cancelled);
}

TEST_CASE("a deck item runs end to end through the desktop host with a stub klayout", kRunnerTag) {
  ScratchDir dir{"deck"};
  write_file(dir.path / "top.gds", tiny_gds());
  write_file(dir.path / "pdk/sky130A/libs.tech/magic/sky130A.tech", "tech\nend\n");
  write_file(dir.path / "pdk/sky130A/libs.tech/klayout/drc/stub.drc", "# stub deck\n");
  write_file(dir.path / "deck.json",
             R"({"id": "deck", "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A"]},
                 "checks": [{"id": "top-cell"}, {"id": "klayout:stub", "deck": "libs.tech/klayout/drc/stub.drc"}]})");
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
  so::KlayoutSettings klayout;
  klayout.executable = (dir.path / "klayout").string();
  klayout.timeout = std::chrono::seconds{60};
  const DesktopSignoffHost host{klayout};
  REQUIRE(&so::signoff_host() == &host.host());
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {dir.path / "pdk"}, false, true}};
  so::SignoffArguments args;
  args.subcommand = "run";
  args.positional = {(dir.path / "top.gds").string()};
  args.profile = (dir.path / "deck.json").string();
  args.out = (dir.path / "out").string();
  auto outcome = so::run_with_arguments(args, services.view(), true);
  REQUIRE(outcome.ok());
  const auto it = std::find_if(outcome.value().run.items.begin(), outcome.value().run.items.end(),
                               [](const so::ItemResult& i) { return i.id == "klayout:stub"; });
  REQUIRE(it != outcome.value().run.items.end());
  CHECK(it->result == so::Result::fail);
  REQUIRE(it->markers.size() == 1);
  CHECK(it->markers[0].rule == "M2.b");
  CHECK(it->markers[0].geometry.points[1] == so::Point{500, 250});
  CHECK_FALSE(outcome.value().readiness.ready);
}

TEST_CASE("Window > Sign-off opens the panel through signoff panel", kPanelTag) {
  hefesto::editor::EditorState editor;
  const auto view = hefesto::shell::session_menu_bar(editor, false);
  const auto window = std::find_if(view.menus.begin(), view.menus.end(),
                                   [](const hefesto::shell::MenuBarMenu& m) { return m.title == "Window"; });
  REQUIRE(window != view.menus.end());
  REQUIRE_FALSE(window->items.empty());
  CHECK(window->items.back().label == "Sign-off");
  CHECK(window->items.back().script == "signoff panel");
  auto again = view;
  hefesto::shell::signoff::add_signoff_menu_item(again);
  CHECK(again == view);  // added once

  // The desktop host answers `signoff panel`.
  DesktopSignoffHost host{so::KlayoutSettings{}};
  int opened = 0;
  host.set_open_panel([&opened] { ++opened; });
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  REQUIRE(hefesto::cmd::register_all_commands(registry));
  hefesto::cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  hefesto::cmd::Invocation inv;
  inv.name = "signoff";
  inv.args = {"panel"};
  CHECK(dispatcher.execute(inv).ok());
  CHECK(opened == 1);
}
