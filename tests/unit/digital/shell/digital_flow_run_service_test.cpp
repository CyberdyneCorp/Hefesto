// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The RUN adapter CoreFlowRunService (openspec/changes/m10-digital-flow task
// 10.4) through the launch and progress view models, against the scripted
// stand-in tools/golden/fake_librelane/fake_librelane.py driven by
// FAKE_LIBRELANE_SCENARIO (an installation environment override) and the
// desktop's POSIX flow host. No real LibreLane runs. The flow starts only
// after consent; a run is watched to its end; Cancel ends a run that hangs.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "digital_fixture.hpp"
#include "hefesto/app/settings_layers.hpp"
#include "hefesto/digital/install/install.hpp"
#include "hefesto/digital/run/records.hpp"
#include "hefesto/digital/run/session.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/shell/digital_flow_launch_model.hpp"
#include "hefesto/shell/digital_flow_progress_model.hpp"
#include "hefesto/shell/digital_flow_run_service.hpp"

#if defined(HEFESTO_SOURCE_DIR) && !defined(_WIN32)

namespace fs = std::filesystem;
namespace run = hefesto::digital::run;
namespace inst = hefesto::digital::install;
namespace dt = hefesto::digital::test;
using namespace hefesto::shell::digital;

#define LAUNCH_REQ "[cap:digital-flow-run][req:Consent and isolation]"
#define PROGRESS_REQ "[cap:digital-flow-run][req:Progress reporting]"
#define CANCEL_REQ "[cap:digital-flow-run][req:Cancellation]"

namespace {

/// Counts the flow launches (`--run-tag`) it forwards to the desktop host.
class CountingHost final : public run::FlowProcessHost {
 public:
  explicit CountingHost(std::shared_ptr<run::FlowProcessHost> inner) : inner_(std::move(inner)) {}
  [[nodiscard]] bool supported() const noexcept override { return inner_->supported(); }
  [[nodiscard]] bool elevated() const noexcept override { return inner_->elevated(); }
  [[nodiscard]] run::Environment own_environment() const override { return inner_->own_environment(); }
  [[nodiscard]] hefesto::diag::Outcome<run::ProcessHandle> start(const run::FlowLaunch& launch) override {
    for (const std::string& word : launch.argv) {
      if (word == "--run-tag") ++flow_starts;
    }
    return inner_->start(launch);
  }
  [[nodiscard]] run::ProcessState poll(const run::ProcessHandle& h) override { return inner_->poll(h); }
  [[nodiscard]] hefesto::diag::Status signal(const run::ProcessHandle& h, run::Signal s) override {
    return inner_->signal(h, s);
  }
  [[nodiscard]] std::optional<run::ProcessHandle> reattach(const run::ProcessRecord& r) override {
    return inner_->reattach(r);
  }
  int flow_starts = 0;

 private:
  std::shared_ptr<run::FlowProcessHost> inner_;
};

/// A design folder, a PDK store with sky130A, the fake registered as
/// installation `fake` (version 3.0.17 recorded), the runtime on the
/// desktop's POSIX host behind a counting wrapper.
struct FakeWorld {
  dt::Scratch scratch;
  hefesto::platform::LocalFileSystem files;
  hefesto::platform::SystemClock clock;
  hefesto::editor::EditorState editor;
  fs::path design;
  fs::path scenario;
  std::shared_ptr<CountingHost> host;

  FakeWorld() {
    const fs::path fake = fs::path{HEFESTO_SOURCE_DIR} / "tools" / "golden" / "fake_librelane" / "fake_librelane.py";
    REQUIRE(fs::exists(fake));
    design = scratch.dir / "spm";
    dt::write_file(design / "config.yaml", "DESIGN_NAME: spm\nVERILOG_FILES: dir::src/*.v\n");
    dt::write_file(design / "src" / "spm.v", "module spm; endmodule\n");
    scenario = scratch.dir / "scenario.json";
    dt::write_file(scenario, "{\"steps\": 5, \"step_delay\": 0.01}");
    const fs::path pdks = scratch.dir / "pdks";
    const std::string hash = "8afc8346a57fe1ab7934ba5a6056ea8b43078e71";
    dt::write_file(pdks / "ciel" / "sky130" / "current", hash + "\n");
    const fs::path variant = pdks / "ciel" / "sky130" / "versions" / hash / "sky130A";
    dt::write_file(variant / "libs.tech" / "magic" / "sky130A.tech", "tech\n");
    fs::create_directory_symlink(variant, pdks / "sky130A");

    install_desktop_flow_host();
    run::FlowRuntime& rt = run::flow_runtime();
    host = std::make_shared<CountingHost>(rt.shared_host());
    rt.set_host(host);
    rt.set_pacer(nullptr);
    rt.platform = hefesto::digital::HostPlatform::desktop;
    rt.preferences = scratch.dir / "preferences.json";
    rt.scratch = scratch.dir / "flow-scratch";
    rt.set_login_environment(host->own_environment());
    inst::Installation fake_install{"fake", inst::LaunchMode::native, fake.string(),
                                    {{"FAKE_LIBRELANE_SCENARIO", scenario.string()}}, "", "3.0.17"};
    inst::write_installations(editor.settings, {fake_install});
    editor.settings.set(hefesto::app::SettingLayer::user, hefesto::app::kPdkRoot, pdks.string());
  }
  ~FakeWorld() {
    run::FlowRuntime& rt = run::flow_runtime();
    rt.remove_active(design);
    rt.set_host(nullptr);
    rt.preferences.clear();
    rt.scratch.clear();
  }
  FakeWorld(const FakeWorld&) = delete;
  FakeWorld& operator=(const FakeWorld&) = delete;
};

/// Polls the service until the run has ended (at most 30 s).
RunSnapshot wait_end(CoreFlowRunService& service, const RunHandle& handle) {
  RunSnapshot snap;
  for (int i = 0; i < 600; ++i) {
    snap = service.poll(handle);
    if (snap.state != RunState::running) break;
    std::this_thread::sleep_for(std::chrono::milliseconds{50});
  }
  return snap;
}

}  // namespace

TEST_CASE("Run adapter: the preview starts nothing and the flow starts only after consent", LAUNCH_REQ) {
  FakeWorld w;
  CoreFlowRunService service{w.editor, w.files, w.clock};
  const auto installs = service.installations();
  REQUIRE(installs.size() == 1);
  CHECK(installs[0].tested);
  CHECK(installs[0].version == "3.0.17");
  CHECK_FALSE(service.steps("fake").empty());  // the bundled 3.0.17 Classic step list
  REQUIRE_FALSE(service.pdks().empty());
  CHECK(service.pdks()[0].pdk == "sky130A");

  DigitalFlowLaunchModel model{service};
  model.open(w.design.string(), "config.yaml");
  INFO((model.finding_lines().empty() ? std::string{} : model.finding_lines().front()));
  REQUIRE(model.can_run());
  CHECK(model.argv_text().find("--run-tag") != std::string::npos);
  CHECK(model.argv_text().find("--pdk sky130A") != std::string::npos);
  CHECK(model.run() == LaunchPhase::consent);
  REQUIRE(model.consent_dialog().has_value());
  CHECK(model.consent_dialog()->facts[1] == "Version: 3.0.17");
  model.decline();
  CHECK(w.host->flow_starts == 0);
  CHECK_FALSE(fs::exists(w.design / "runs"));

  CHECK(model.run() == LaunchPhase::consent);
  CHECK(w.host->flow_starts == 0);
  INFO((model.finding_lines().empty() ? std::string{} : model.finding_lines().back()));
  REQUIRE(model.accept_consent() == LaunchPhase::started);
  CHECK(w.host->flow_starts == 1);
  const RunHandle handle = *model.started();
  CHECK(service.has_consent(model.request()));  // recorded for this version and design

  const RunSnapshot end = wait_end(service, handle);
  CHECK(end.state == RunState::succeeded);
  CHECK(end.exit_status == 0);
  CHECK(fs::exists(w.design / "runs" / handle.tag / "5-yosys-jsonheader" / "state_out.json"));
  const auto record = run::read_record(w.files, w.design, handle.tag);
  REQUIRE(record.ok());
  CHECK(record.value().status == "succeeded");

  // The second run asks no consent: it starts at once.
  DigitalFlowLaunchModel again{service};
  again.open(w.design.string(), "config.yaml");
  CHECK(again.run() == LaunchPhase::started);
  CHECK(w.host->flow_starts == 2);
  CHECK(wait_end(service, *again.started()).state == RunState::succeeded);
}

TEST_CASE("Run adapter: the progress view watches a run to its end on the job host", PROGRESS_REQ) {
  FakeWorld w;
  CoreFlowRunService service{w.editor, w.files, w.clock};
  LaunchRequest r;
  r.design_dir = w.design.string();
  r.config_file = "config.yaml";
  r.installation = "fake";
  r.pdk = "sky130A";
  service.record_consent(r);
  DigitalJobHost jobs;
  DigitalFlowLaunchModel launch{service, jobs};
  launch.open(w.design.string(), "config.yaml");
  CHECK(launch.run() == LaunchPhase::starting);  // start() runs on the job host
  jobs.wait();
  REQUIRE(launch.phase() == LaunchPhase::started);

  DigitalFlowWatcher watcher{std::chrono::milliseconds{20}};
  DigitalFlowProgressModel progress{service, watcher};
  progress.attach(*launch.started());
  for (int i = 0; i < 1500 && (progress.active() || !progress.run()); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
    progress.pump();
  }
  CHECK_FALSE(progress.active());
  CHECK(progress.state() == RunState::succeeded);
  CHECK(progress.status_line().rfind("● succeeded", 0) == 0);
  CHECK(progress.fraction().has_value());  // tested version: a determinate bar
}

TEST_CASE("Run adapter: Cancel interrupts a hanging run and it ends cancelled", CANCEL_REQ) {
  FakeWorld w;
  dt::write_file(w.scenario, "{\"steps\": 20, \"step_delay\": 0.01, \"hang_at\": 2}");
  CoreFlowRunService service{w.editor, w.files, w.clock};
  LaunchRequest r;
  r.design_dir = w.design.string();
  r.config_file = "config.yaml";
  r.installation = "fake";
  r.pdk = "sky130A";
  service.record_consent(r);
  DigitalFlowLaunchModel launch{service};
  launch.open(w.design.string(), "config.yaml");
  REQUIRE(launch.run() == LaunchPhase::started);
  const RunHandle handle = *launch.started();

  // Re-attach at design open finds the live run.
  const auto live = service.reattach(w.design.string());
  REQUIRE(live.has_value());
  CHECK(live->tag == handle.tag);

  DigitalFlowWatcher watcher{std::chrono::milliseconds{20}};
  DigitalFlowProgressModel progress{service, watcher};
  progress.attach(handle);
  for (int i = 0; i < 500 && progress.log_tail().empty() && progress.step_line().find("Step 2") == std::string::npos;
       ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
    progress.pump();
  }
  REQUIRE(progress.active());
  REQUIRE(progress.cancel());
  for (int i = 0; i < 1500 && progress.active(); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
    progress.pump();
  }
  CHECK_FALSE(progress.active());
  CHECK(progress.state() == RunState::cancelled);
  const auto record = run::read_record(w.files, w.design, handle.tag);
  REQUIRE(record.ok());
  CHECK(record.value().status == "cancelled");
  CHECK(fs::exists(w.design / "runs" / handle.tag));  // the run folder is kept
  CHECK_FALSE(service.reattach(w.design.string()).has_value());
}

#endif
