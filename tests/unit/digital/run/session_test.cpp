// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The launch gate, consent and isolation, platform refusals and the `flow`
// commands (openspec/changes/m10-digital-flow tasks 9.9, 9.10;
// Q-DIGITAL-1, -11, -22, -65, -68).
//
// Owner: RUN.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <span>
#include <string>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/cmd/prompt.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/digital/run/cli.hpp"
#include "hefesto/digital/run/consent.hpp"
#include "hefesto/ui/line.hpp"
#include "run/run_fixture.hpp"

#ifdef HEFESTO_DIGITAL_HAS_CLI
#include "cli/options.hpp"
#endif

namespace digital = hefesto::digital;
namespace run = hefesto::digital::run;
namespace install = hefesto::digital::install;
namespace fs = std::filesystem;
using hefesto::digital::test::first_error_code;
using hefesto::digital::test::RunWorld;
using hefesto::digital::test::Session;
using hefesto::digital::test::write_file;

namespace {

/// Answers every question with `answer` and keeps the questions.
class ScriptedPrompt final : public hefesto::cmd::PromptHost {
 public:
  explicit ScriptedPrompt(std::size_t answer) : answer_(answer) {}
  std::size_t ask(std::string_view question, std::span<const std::string>, std::size_t) override {
    questions.emplace_back(question);
    return answer_;
  }
  std::vector<std::string> questions;

 private:
  std::size_t answer_;
};

/// A command session over RunWorld's runtime, settings and design.
struct CommandWorld {
  RunWorld world;
  Session session;
  ScriptedPrompt yes{1};

  CommandWorld() {
    session.editor.settings = world.settings;
    session.editor.settings.set(hefesto::app::SettingLayer::user, "pdk-root", (world.scratch.dir / "pdks").string());
    session.editor.prompt = &yes;
  }

  hefesto::cmd::CommandResult run(std::string_view line, hefesto::cmd::Origin origin = hefesto::cmd::Origin::cli) {
    hefesto::cmd::CommandResult last = hefesto::cmd::CommandResult::success();
    for (auto& r : hefesto::ui::run_command_line(*session.dispatcher, line, origin)) {
      last = std::move(r);
    }
    return last;
  }
};

/// sky130A enabled in a ciel layout under `root` (what the PDK manager reads).
void ciel_store(const fs::path& root) {
  const std::string hash = "8afc8346a57fe1ab7934ba5a6056ea8b43078e71";
  write_file(root / "ciel" / "sky130" / "current", hash + "\n");
  const fs::path variant = root / "ciel" / "sky130" / "versions" / hash / "sky130A";
  write_file(variant / "libs.tech" / "magic" / "sky130A.tech", "tech\n");
  write_file(variant / "libs.ref" / "sky130_fd_sc_hd" / "lef" / "x.lef", "");
  fs::create_directory_symlink(variant, root / "sky130A");
}

}  // namespace

TEST_CASE("First run asks for consent", "[cap:digital-flow-run][req:Consent and isolation]") {
  RunWorld w;
  std::string dialog;
  w.answer = false;
  auto refused = w.prepare();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-007");
  dialog = refused.error().text;
  CHECK(dialog.find("/opt/ll/bin/librelane") != std::string::npos);  // executable
  CHECK(dialog.find("3.0.17") != std::string::npos);                 // version
  CHECK(dialog.find("--run-tag RUN_2026-11-06_14-03-09") != std::string::npos);  // argument vector
  CHECK(dialog.find(w.design.string()) != std::string::npos);        // design directory
  CHECK(dialog.find("your permissions") != std::string::npos);
  CHECK(dialog.find("network") != std::string::npos);
  CHECK(w.host->flow_starts() == 0);
  CHECK_FALSE(fs::exists(w.design / "runs"));
  w.answer = true;
  REQUIRE(w.launch().ok());
  CHECK(w.host->flow_starts() == 1);
  CHECK(run::has_consent(w.settings, "3.0.17", w.design));
  run::flow_runtime().remove_active(w.design);
  w.asked.clear();
  REQUIRE(w.launch().ok());  // not asked again for the same version and design
  CHECK(std::count(w.asked.begin(), w.asked.end(), "DIGITAL-RUN-007") == 0);
  CHECK_FALSE(run::has_consent(w.settings, "3.0.18", w.design));  // asked again when the version changes
  CHECK_FALSE(run::has_consent(w.settings, "3.0.17", w.scratch.dir));
}

TEST_CASE("Consent not taken from a project", "[cap:digital-flow-run][req:Hefesto data of a design]") {
  RunWorld w;
  write_file(w.design / ".hefesto" / "digital.json", "{\"consent\": {\"3.0.17\": true}}\n");
  w.settings.set(hefesto::app::SettingLayer::project, install::kConsentSetting,
                 "{\"" + run::canonical_design(w.design) + "\": [\"3.0.17\"]}");
  w.answer = false;
  auto refused = w.prepare();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-007");  // the dialog was shown
}

TEST_CASE("Run requested on iPad", "[cap:digital-flow-run][req:Platform availability]") {
  CommandWorld c;
  run::flow_runtime().platform = hefesto::digital::HostPlatform::ipados;
  const auto result = c.run("flow run " + c.world.design.string());
  CHECK(first_error_code(result) == "DIGITAL-RUN-001");
  CHECK(result.diagnostics.front().text.find("desktop app") != std::string::npos);
  CHECK_FALSE(fs::exists(c.world.design / "runs"));
  CHECK_FALSE(fs::exists(c.world.design / ".hefesto"));
  CHECK(c.world.host->starts.empty());
  CHECK(first_error_code(c.run("flow label " + (c.world.design / "runs" / "RUN_1").string() + " x")) ==
        "DIGITAL-RUN-001");
  run::flow_runtime().platform = hefesto::digital::HostPlatform::desktop;
  c.world.host->supported_ = false;  // a host without process execution
  CHECK(first_error_code(c.run("flow run " + c.world.design.string())) == "DIGITAL-RUN-001");
}

TEST_CASE("Running as root is refused", "[cap:digital-flow-run][req:Consent and isolation]") {
  RunWorld w;
  w.host->elevated_ = true;
  auto refused = w.prepare();
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "DIGITAL-RUN-008");
  CHECK(w.host->starts.empty());
}

TEST_CASE("Agent starts a run", "[cap:digital-flow-run][req:Consent and isolation]") {
  CommandWorld c;
  hefesto::cmd::AgentPromptScope agent{c.session.editor.prompt};  // the agent's prompt declines
  const auto refused = c.run("flow run " + c.world.design.string(), hefesto::cmd::Origin::agent);
  CHECK(first_error_code(refused) == "DIGITAL-RUN-007");
  CHECK(refused.diagnostics.front().text.find("approval") != std::string::npos);
  CHECK(c.world.host->flow_starts() == 0);
  CHECK(c.world.host->starts.empty());  // not even the version query
}

TEST_CASE("Scripts start runs only with the user's approval each time", "[cap:digital-flow-run][req:Consent and isolation]") {
  // Q-DIGITAL-65: a script's `flow run` passes the same gate plus a per-invocation approval.
  CommandWorld c;
  ciel_store(c.world.scratch.dir / "pdks");
  const auto ran = c.run("flow run " + c.world.design.string(), hefesto::cmd::Origin::script);
  REQUIRE(ran.ok());
  CHECK(c.yes.questions.front().find("script asks to run the digital flow") != std::string::npos);
  CHECK(c.world.host->flow_starts() == 1);
  c.session.editor.prompt = nullptr;  // headless: nobody to approve
  run::flow_runtime().remove_active(c.world.design);
  CHECK(first_error_code(c.run("flow run " + c.world.design.string(), hefesto::cmd::Origin::script)) ==
        "DIGITAL-RUN-007");
  CHECK(c.world.host->flow_starts() == 1);
}

TEST_CASE("flow install add, list, check and remove", "[cap:digital-flow-run][req:Flow commands]") {
  CommandWorld c;
  c.world.host->answer("3.1.0\n");
  const auto added = c.run("flow install add fake native /opt/fake/librelane -env A=1 -pdk-hashes /x.yaml");
  REQUIRE(added.ok());
  CHECK(added.value.to_string() == "3.1.0");
  CHECK(std::any_of(added.diagnostics.begin(), added.diagnostics.end(),
                    [](const auto& d) { return d.code == "DIGITAL-RUN-003"; }));
  const std::string listed = c.run("flow install list").value.to_string();
  CHECK(listed.find("name fake mode native target /opt/fake/librelane version 3.1.0 tested 0") != std::string::npos);
  CHECK(listed.find("name ll") != std::string::npos);
  c.world.host->answer("3.0.17\n");
  CHECK(c.run("flow install check fake").value.to_string() == "{fake 3.0.17}");
  CHECK(c.run("flow install remove fake").ok());
  CHECK(c.run("flow install list").value.to_string().find("fake") == std::string::npos);
  hefesto::app::SettingsStack prefs;  // persisted to the preferences file
  REQUIRE(hefesto::app::load_preferences(c.world.fs, run::flow_runtime().preferences_path(), prefs).ok());
  CHECK(install::read_installations(prefs).value().size() == 1);
  CHECK(first_error_code(c.run("flow install add x sideways /a")) == "CMD-USAGE-001");
  hefesto::cmd::AgentPromptScope agent{c.session.editor.prompt};
  CHECK(first_error_code(c.run("flow install add fake native /opt/f", hefesto::cmd::Origin::agent)) ==
        "DIGITAL-RUN-007");
}

TEST_CASE("flow run, status, runs, label, keep, delete and cleanup", "[cap:digital-flow-run][req:Flow commands]") {
  CommandWorld c;
  ciel_store(c.world.scratch.dir / "pdks");
  const auto started = c.run("flow run " + c.world.design.string() + " -tag T1 -j 2 -skip Magic.DRC");
  REQUIRE(started.ok());
  CHECK(started.value.to_string() == "T1");
  const auto& argv = c.world.host->starts.back().argv;
  CHECK(std::find(argv.begin(), argv.end(), "--skip") != argv.end());
  const std::string run_dir = (c.world.design / "runs" / "T1").string();
  const std::string status = c.run("flow status " + run_dir).value.to_string();
  CHECK(status.starts_with("status failed"));  // the scripted process ended with exit 0 and no final/
  CHECK(status.find("exit 0") != std::string::npos);
  CHECK(c.run("flow label " + run_dir + " baseline").ok());
  CHECK(c.run("flow keep " + run_dir).ok());
  const std::string runs = c.run("flow runs " + c.world.design.string()).value.to_string();
  CHECK(runs.find("tag T1 status failed") != std::string::npos);
  CHECK(runs.find("label baseline kept 1") != std::string::npos);
  CHECK(c.run("flow cleanup " + c.world.design.string() + " 0").value.to_string() ==
        "deleted {} proposed {}");  // kept runs are never proposed
  // Q-DIGITAL-74: the age is a whole number of at most 36,500 days.
  CHECK(first_error_code(c.run("flow cleanup " + c.world.design.string() + " 999999 -yes")) == "DIGITAL-RUN-018");
  CHECK(first_error_code(c.run("flow cleanup " + c.world.design.string() + " 5abc")) == "CMD-USAGE-001");
  CHECK(fs::exists(run_dir));
  CHECK(c.run("flow keep " + run_dir + " -off").ok());
  c.session.editor.prompt = nullptr;
  CHECK(first_error_code(c.run("flow delete " + run_dir)) == "CMD-USAGE-001");  // not confirmed
  CHECK(fs::exists(run_dir));
  CHECK(c.run("flow delete " + run_dir + " -yes").ok());
  CHECK_FALSE(fs::exists(run_dir));
  CHECK(first_error_code(c.run("flow status " + run_dir)) == "CMD-USAGE-001");
  CHECK(first_error_code(c.run("flow status /tmp/notarun")) == "CMD-USAGE-001");
  CHECK(first_error_code(c.run("flow run " + c.world.design.string() + " -j zero")) == "CMD-USAGE-001");
  CHECK(first_error_code(c.run("flow cancel " + run_dir)) == "CMD-USAGE-001");
}

TEST_CASE("Headless run without the option", "[cap:digital-flow-run][req:Flow commands]") {
  RunWorld w;
  hefesto::diag::CollectingSink sink;
  hefesto::editor::EditorState editor;
  run::CliFlowRunOptions options;
  options.design = w.design.string();
  CHECK(run::run_cli_flow_run(options, editor, w.fs, w.clock, sink) == 1);
  const auto got = sink.take();
  REQUIRE(got.size() == 1);
  CHECK(got[0].code == "DIGITAL-RUN-009");
  CHECK(got[0].text.find("--allow-external-flow") != std::string::npos);
  CHECK(w.host->starts.empty());
  CHECK_FALSE(fs::exists(w.design / "runs"));
}

TEST_CASE("Headless run with the option: exit statuses", "[cap:digital-flow-run][req:Flow commands]") {
  RunWorld w;
  ciel_store(w.scratch.dir / "pdks");
  hefesto::editor::EditorState editor;
  editor.settings = w.settings;
  editor.settings.set(hefesto::app::SettingLayer::user, "pdk-root", (w.scratch.dir / "pdks").string());
  w.host->on_start = [](const run::FlowLaunch& l) {
    if (l.argv.back() == "--bare-version") {
      write_file(l.stdout_path, "3.1.0\n");  // untested: printed, not asked (Q-DIGITAL-68)
      return;
    }
    write_file(l.working_directory / "runs" / l.argv[l.argv.size() - 2] / "final" / "metrics.json", "{}");
  };
  run::CliFlowRunOptions options;
  options.design = w.design.string();
  options.allow_external_flow = true;
  hefesto::diag::CollectingSink sink;
  CHECK(run::run_cli_flow_run(options, editor, w.fs, w.clock, sink) == 0);
  const auto got = sink.take();
  CHECK(std::any_of(got.begin(), got.end(), [](const auto& d) {
    return d.code == "DIGITAL-RUN-012" && d.text.find("confirmed by --allow-external-flow") != std::string::npos &&
           d.severity == hefesto::diag::Severity::warning;  // Q-DIGITAL-68: printed as a warning
  }));
  CHECK_FALSE(run::has_consent(editor.settings, "3.1.0", w.design));  // the option is not recorded consent
  w.host->exit_status = 1;  // failed
  const int failed = run::run_cli_flow_run(options, editor, w.fs, w.clock, sink);
  std::string printed;
  for (const auto& d : sink.take()) {
    printed += d.code + ": " + d.text + "\n";
  }
  INFO(printed);
  CHECK(failed == 10);
  options.design = (w.scratch.dir / "nothing").string();
  CHECK(run::run_cli_flow_run(options, editor, w.fs, w.clock, sink) == 1);
}

#ifdef HEFESTO_DIGITAL_HAS_CLI
TEST_CASE("hefesto-cli --flow-run options", "[cap:digital-flow-run][req:Flow commands]") {
  const std::vector<std::string_view> args{"--flow-run", "spm", "--allow-external-flow", "-tag", "T", "-skip", "A",
                                           "-skip",      "B",   "-j",                    "3",    "-pdk", "sky130A"};
  const auto parsed = hefesto::cli::parse_args(args);
  REQUIRE_FALSE(parsed.error.has_value());
  REQUIRE(parsed.options.flow_run.has_value());
  const auto& o = *parsed.options.flow_run;
  CHECK(o.design == "spm");
  CHECK(o.allow_external_flow);
  CHECK(o.options.tag == "T");
  CHECK(o.options.steps.skip == std::vector<std::string>{"A", "B"});
  CHECK(o.options.jobs == 3U);
  CHECK(o.options.pdk == "sky130A");
  const std::vector<std::string_view> without{"--flow-run", "spm"};
  CHECK_FALSE(hefesto::cli::parse_args(without).options.flow_run->allow_external_flow);
  const std::vector<std::string_view> stray{"--allow-external-flow"};
  CHECK(hefesto::cli::parse_args(stray).error.has_value());
  const std::vector<std::string_view> bad{"--flow-run", "spm", "-j", "x"};
  CHECK(hefesto::cli::parse_args(bad).error.has_value());
}
#endif

// Regression (round 2 integration): the launch looked at config.tcl only when
// no JSON or YAML file was present, so a design with config.json and
// config.tcl launched config.json instead of asking (Q-DIGITAL-61).
TEST_CASE("A config.tcl next to config.json makes the launch ask which one",
          "[cap:digital-flow-run][req:Design directory and configuration file]") {
  hefesto::digital::test::Scratch scratch;
  hefesto::platform::LocalFileSystem files;
  const fs::path design = scratch.dir / "spm";
  write_file(design / "config.json", "{\"DESIGN_NAME\": \"spm\"}\n");
  const auto one = run::find_config(files, design);
  REQUIRE(one.ok());
  CHECK(one.value() == design / "config.json");
  write_file(design / "config.tcl", "set ::env(DESIGN_NAME) spm\n");
  const auto two = run::find_config(files, design);
  REQUIRE_FALSE(two.ok());
  CHECK(two.error().code == "DIGITAL-CONFIG-002");
  const auto named = run::find_config(files, design / "config.tcl");
  REQUIRE(named.ok());
  CHECK(named.value() == design / "config.tcl");
  fs::create_directories(scratch.dir / "empty");
  CHECK(run::find_config(files, scratch.dir / "empty").error().code == "DIGITAL-CONFIG-001");  // as documented
}
