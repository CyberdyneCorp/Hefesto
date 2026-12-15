// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// platform_posix::PosixFlowProcessHost with /bin/sh scripts and the
// scripted fake librelane (openspec/changes/m10-digital-flow tasks 9.4, 9.10;
// Q-DIGITAL-23, -26). Linux and macOS only.
//
// Owner: RUN.

#include <catch2/catch_test_macros.hpp>

#ifdef HEFESTO_DIGITAL_HAS_POSIX_HOST

#include <unistd.h>

#include <chrono>
#include <csignal>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

#include "hefesto/diag/sink.hpp"
#include "hefesto/digital/run/cli.hpp"
#include "hefesto/digital/run/status.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform_posix/flow_process_host.hpp"
#include "run/run_fixture.hpp"

namespace digital = hefesto::digital;
namespace run = hefesto::digital::run;
namespace install = hefesto::digital::install;
namespace fs = std::filesystem;
using hefesto::digital::test::read_file;
using hefesto::digital::test::Scratch;
using hefesto::digital::test::write_file;
using hefesto::platform_posix::PosixFlowProcessHost;

namespace {

run::FlowLaunch sh(const fs::path& dir, const std::string& script) {
  run::FlowLaunch l;
  l.argv = {"/bin/sh", "-c", script};
  l.working_directory = dir;
  l.environment = {{"PATH", "/usr/bin:/bin"}};
  l.stdout_path = dir / "out.log";
  return l;
}

/// Polls until the process ends (real time, at most `limit`).
run::ProcessState wait_end(PosixFlowProcessHost& host, const run::ProcessHandle& h,
                           std::chrono::seconds limit = std::chrono::seconds{20}) {
  const auto deadline = std::chrono::steady_clock::now() + limit;
  run::ProcessState s = host.poll(h);
  while (s.running && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
    s = host.poll(h);
  }
  return s;
}

void wait_for_file(const fs::path& path) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{20};
  while (!fs::exists(path) && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
  }
}

}  // namespace


TEST_CASE("POSIX host: output to a file, /dev/null input, exit status", "[cap:digital-flow-run][req:Progress reporting][posix]") {
  Scratch s;
  PosixFlowProcessHost host;
  auto h = host.start(sh(s.dir, "echo out; echo err >&2; read x || echo eof; pwd; echo \"$PDK\"; exit 3"));
  REQUIRE(h.ok());
  CHECK(h.value().child);
  CHECK(h.value().record.pgid == h.value().record.pid);
  CHECK_FALSE(h.value().record.start_time.empty());
  const run::ProcessState end = wait_end(host, h.value());
  CHECK_FALSE(end.running);
  CHECK(end.exit_status == 3);
  CHECK(host.poll(h.value()).exit_status == 3);  // remembered after reaping
  const std::string out = read_file(s.dir / "out.log");
  CHECK(out.find("out\nerr\neof\n") == 0);
  CHECK(out.find(fs::canonical(s.dir).string()) != std::string::npos);
}

TEST_CASE("POSIX host: program looked up on the launch PATH", "[cap:digital-flow-run][req:Launch][posix]") {
  Scratch s;
  PosixFlowProcessHost host;
  write_file(s.dir / "bin" / "fakell", "#!/bin/sh\necho \"$@\"\n");
  fs::permissions(s.dir / "bin" / "fakell", fs::perms::owner_all);
  run::FlowLaunch l = sh(s.dir, "");
  l.argv = {"fakell", "--bare-version"};
  l.environment = {{"PATH", (s.dir / "bin").string() + ":/usr/bin:/bin"}};
  auto h = host.start(l);
  REQUIRE(h.ok());
  CHECK(wait_end(host, h.value()).exit_status == 0);
  CHECK(read_file(s.dir / "out.log") == "--bare-version\n");
  l.argv = {"no-such-librelane"};
  CHECK(host.start(l).error().code == "DIGITAL-RUN-002");
}

TEST_CASE("POSIX host: signals reach the whole process group", "[cap:digital-flow-run][req:Cancellation][posix]") {
  Scratch s;
  PosixFlowProcessHost host;
  // The shell ignores INT; its child (sleep in the background) is in the same group.
  auto h = host.start(sh(s.dir, "trap '' INT; sleep 30 & echo $! > child.pid; wait"));
  REQUIRE(h.ok());
  wait_for_file(s.dir / "child.pid");
  std::this_thread::sleep_for(std::chrono::milliseconds{100});
  const pid_t child = std::stoi(read_file(s.dir / "child.pid"));
  REQUIRE(::getpgid(child) == static_cast<pid_t>(h.value().record.pgid));
  REQUIRE(host.signal(h.value(), run::Signal::kill).ok());
  CHECK(wait_end(host, h.value()).exit_status == 128 + SIGKILL);
  for (int i = 0; i < 100 && ::kill(child, 0) == 0; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
  }
  CHECK(::kill(child, 0) != 0);  // the grandchild was killed too
}

TEST_CASE("POSIX host: the cancellation sequence on a real group", "[cap:digital-flow-run][req:Cancellation][posix]") {
  Scratch s;
  PosixFlowProcessHost host;
  auto h = host.start(sh(s.dir, "trap 'echo int >> sig.log' INT; trap 'echo term >> sig.log; exit 143' TERM; "
                                "echo ready > ready; while :; do sleep 0.05; done"));
  REQUIRE(h.ok());
  wait_for_file(s.dir / "ready");
  run::SystemPacer pacer;
  const run::CancelResult r = run::cancel_sequence(host, h.value(), pacer, std::chrono::milliseconds{1500});
  REQUIRE(r.sent.size() == 2);
  CHECK(r.sent[0].signal == run::Signal::interrupt);
  CHECK(r.sent[1].signal == run::Signal::terminate);
  CHECK(r.sent[1].at >= std::chrono::milliseconds{1500});
  CHECK(r.ended);
  CHECK(r.exit_status == 143);
  CHECK(read_file(s.dir / "sig.log") == "int\nterm\n");
}

TEST_CASE("POSIX host: re-attach by PID and start time, PID-reuse guard", "[cap:digital-flow-run][req:Cancellation][posix]") {
  Scratch s;
  PosixFlowProcessHost host;
  auto h = host.start(sh(s.dir, "sleep 30"));
  REQUIRE(h.ok());
  const run::ProcessRecord rec = h.value().record;
  PosixFlowProcessHost restarted;  // another app session
  const auto again = restarted.reattach(rec);
  REQUIRE(again.has_value());
  CHECK_FALSE(again->child);
  CHECK(restarted.poll(*again).running);
  run::ProcessRecord reused = rec;
  reused.start_time = "0.000001";  // the PID now belongs to a process started at another time
  CHECK_FALSE(restarted.reattach(reused).has_value());
  CHECK(restarted.signal(run::ProcessHandle{reused, false}, run::Signal::kill).ok());  // not sent
  CHECK(host.poll(h.value()).running);
  REQUIRE(restarted.signal(*again, run::Signal::kill).ok());
  CHECK(wait_end(host, h.value()).exit_status == 128 + SIGKILL);
  CHECK_FALSE(restarted.reattach(rec).has_value());  // ended
  CHECK_FALSE(restarted.signal(run::ProcessHandle{run::ProcessRecord{1, 1, "x", ""}, false}, run::Signal::kill).ok());
}

TEST_CASE("POSIX host: a re-attached record naming another group is not signalled",
          "[cap:digital-flow-run][req:Cancellation][posix]") {
  Scratch s;
  PosixFlowProcessHost host;
  auto named = host.start(sh(s.dir, "sleep 30"));
  auto victim = host.start(sh(s.dir, "sleep 30"));
  REQUIRE(named.ok());
  REQUIRE(victim.ok());
  // A crafted process.json: a live PID with its real start time, paired with
  // the process group of another process of the same user.
  run::ProcessRecord crafted = named.value().record;
  crafted.pgid = victim.value().record.pgid;
  PosixFlowProcessHost restarted;
  CHECK_FALSE(restarted.reattach(crafted).has_value());
  CHECK(restarted.signal(run::ProcessHandle{crafted, false}, run::Signal::kill).ok());  // nothing sent
  std::this_thread::sleep_for(std::chrono::milliseconds{100});
  CHECK(host.poll(victim.value()).running);
  CHECK(host.poll(named.value()).running);
  REQUIRE(host.signal(named.value(), run::Signal::kill).ok());
  REQUIRE(host.signal(victim.value(), run::Signal::kill).ok());
  CHECK(wait_end(host, victim.value()).exit_status == 128 + SIGKILL);
  CHECK(wait_end(host, named.value()).exit_status == 128 + SIGKILL);
}

TEST_CASE("POSIX host: refuses to start as root", "[cap:digital-flow-run][req:Consent and isolation][posix]") {
  Scratch s;
  PosixFlowProcessHost host;
  host.set_elevated_for_test(true);
  CHECK(host.start(sh(s.dir, "true")).error().code == "DIGITAL-RUN-008");
  CHECK_FALSE(fs::exists(s.dir / "out.log"));
  CHECK(PosixFlowProcessHost{}.own_environment().count("PATH") == 1);
}

#ifdef HEFESTO_SOURCE_DIR
TEST_CASE("hefesto-cli --flow-run against the fake librelane", "[cap:digital-flow-run][req:Flow commands][posix]") {
  Scratch s;
  const fs::path fake = fs::path{HEFESTO_SOURCE_DIR} / "tools" / "golden" / "fake_librelane" / "fake_librelane.py";
  REQUIRE(fs::exists(fake));
  const fs::path design = s.dir / "spm";
  write_file(design / "config.yaml", "DESIGN_NAME: spm\nVERILOG_FILES: dir::src/*.v\n");
  write_file(design / "src" / "spm.v", "module spm; endmodule\n");
  const fs::path scenario = s.dir / "scenario.json";
  write_file(scenario, "{\"steps\": 5, \"step_delay\": 0.01}");
  const fs::path pdks = s.dir / "pdks";
  const std::string hash = "8afc8346a57fe1ab7934ba5a6056ea8b43078e71";
  write_file(pdks / "ciel" / "sky130" / "current", hash + "\n");
  const fs::path variant = pdks / "ciel" / "sky130" / "versions" / hash / "sky130A";
  write_file(variant / "libs.tech" / "magic" / "sky130A.tech", "tech\n");
  fs::create_directory_symlink(variant, pdks / "sky130A");

  run::FlowRuntime& rt = run::flow_runtime();
  auto host = std::make_shared<PosixFlowProcessHost>();
  rt.set_host(host);
  rt.set_pacer(nullptr);
  rt.platform = digital::HostPlatform::desktop;
  rt.preferences = s.dir / "preferences.json";
  rt.scratch = s.dir / "scratch";
  rt.set_login_environment(host->own_environment());
  hefesto::editor::EditorState editor;
  install::Installation inst{"fake", install::LaunchMode::native, fake.string(),
                             {{"FAKE_LIBRELANE_SCENARIO", scenario.string()}}, "", ""};
  install::write_installations(editor.settings, {inst});
  editor.settings.set(hefesto::app::SettingLayer::user, "pdk-root", pdks.string());
  hefesto::platform::LocalFileSystem files;
  hefesto::platform::SystemClock clock;
  run::CliFlowRunOptions options{design.string(), true, {}};
  options.options.tag = "RUN_cli";
  hefesto::diag::CollectingSink sink;
  const int status = run::run_cli_flow_run(options, editor, files, clock, sink);
  std::string printed;
  for (const auto& d : sink.take()) {
    printed += d.code + ": " + d.text + "\n";
  }
  INFO(printed);
  CHECK(status == 0);
  CHECK(fs::exists(design / "runs" / "RUN_cli" / "5-yosys-jsonheader" / "state_out.json"));
  CHECK(printed.find("run RUN_cli succeeded") != std::string::npos);
  const auto record = run::read_record(files, design, "RUN_cli");
  REQUIRE(record.ok());
  CHECK(record.value().status == "succeeded");
  CHECK(record.value().exit_status == 0);
  CHECK(record.value().inputs.files.contains("src/spm.v"));
  CHECK(fs::exists(design / ".hefesto" / "runs" / "RUN_cli" / "process.json"));
  CHECK(fs::exists(design / ".hefesto" / "runs" / "RUN_cli" / "hefesto-stdout.log"));
  const std::string argv = read_file(design / "runs" / "RUN_cli" / "fake-argv.json");
  CHECK(argv.find("\"PDK\": \"sky130A\"") != std::string::npos);

  write_file(scenario, "{\"steps\": 3, \"step_delay\": 0.01, \"fail_at\": 2}");
  options.options.tag = "RUN_fail";
  CHECK(run::run_cli_flow_run(options, editor, files, clock, sink) == 10);
  CHECK(run::read_record(files, design, "RUN_fail").value().status == "failed");
  rt.set_host(nullptr);
  rt.preferences.clear();
  rt.scratch.clear();
}
#endif

#endif  // HEFESTO_DIGITAL_HAS_POSIX_HOST
