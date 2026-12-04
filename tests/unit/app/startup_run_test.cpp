// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// app-startup: the startup sequence (run_startup). `tech` and `load` are
// replaced by recording commands, so these tests check what startup asks
// for, independent of the TECH and CELL implementations.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/app/diag_codes.hpp"
#include "hefesto/app/project_file.hpp"
#include "hefesto/app/recent_projects.hpp"
#include "hefesto/app/startup.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/script/pdk/consent.hpp"
#include "hefesto/script/project.hpp"
#include "hefesto/script/tcl/sandbox.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/undo/undo_log.hpp"
#include "temp_dir.hpp"

namespace app = hefesto::app;
namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
using hefesto::test::TempDir;
using hefesto::test::write_file;

namespace {

constexpr const char* kHashA = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
constexpr const char* kHashB = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";

// An undo event standing for the edit-cell change a real `load` records.
class NoteEvent final : public hefesto::undo::Event {
 public:
  void undo(hefesto::editor::EditorState& /*editor*/) override {}
  void redo(hefesto::editor::EditorState& /*editor*/) override {}
  [[nodiscard]] std::string describe() const override { return "note"; }
};

// A session whose `tech`, `load` and `lef` commands only record their
// arguments (and, except `tech`, an undo event as the real commands do).
class Session {
 public:
  explicit Session(bool with_crash = false)
      : services_(hefesto::platform::PortableOptions{.storage_root = "/storage", .pdk_roots = {}, .in_memory = true,
                                                     .inline_tasks = true}),
        dispatcher_(registry_, services_.view(), project_, script_session_) {
    std::vector<const char*> names{"tech", "load", "lef"};
    if (with_crash) {
      names.push_back("crash");
    }
    for (const char* name : names) {
      (void)registry_.add(cmd::CommandSpec{name, name, "recording fake", [this, name](cmd::CommandContext&, const cmd::Invocation& inv) {
                                             if (std::string_view{name} == "tech" && editor.technology_override) {
                                               return cmd::CommandResult::success();  // the real `tech load`'s -T no-op
                                             }
                                             std::string line = name;
                                             for (const auto& a : inv.args) {
                                               line += " " + a;
                                             }
                                             calls.push_back(line);
                                             if (std::string_view{name} == "tech" && tech_to_load != nullptr) {
                                               editor.technology = tech_to_load;  // as a real load would
                                             }
                                             if (std::string_view{name} != "tech") {
                                               editor.undo.record(std::make_unique<NoteEvent>());
                                             }
                                             if (line.find("fail") != std::string::npos) {
                                               return cmd::CommandResult::failure(diag::make("CMD-USAGE-001", "fake failure"));
                                             }
                                             return cmd::CommandResult::success();
                                           }});
    }
    dispatcher_.set_editor(&editor);
    env.home = dir.path() / "home";
    env.working_directory = dir.path() / "work";
    std::filesystem::create_directories(env.home);
    std::filesystem::create_directories(env.working_directory);
  }

  diag::Outcome<app::StartupResult> start(const app::StartupOptions& options) {
    return app::run_startup(dispatcher_, project_, fs, options, env, sink);
  }

  [[nodiscard]] bool reported(std::string_view code, std::string_view text = {}) {
    for (const auto& d : sink.snapshot()) {
      if (d.code == code && d.text.find(text) != std::string::npos) {
        return true;
      }
    }
    return false;
  }

  // A ciel install of sky130A version `hash` under `root` with a tech and startup file.
  static void install(const std::filesystem::path& root, const std::string& hash) {
    const auto magic = root / "ciel/sky130/versions" / hash / "sky130A/libs.tech/magic";
    write_file(magic / "sky130A.tech", "tech\n  sky130A\nend\n");
    write_file(magic / "sky130A.magicrc", "set VDD VPWR\nset GND VGND\n");
  }

  TempDir dir;
  hefesto::platform::LocalFileSystem fs;
  app::StartupEnvironment env;
  diag::CollectingSink sink;
  hefesto::editor::EditorState editor;
  hefesto::settings::ProjectSettings project_;
  std::vector<std::string> calls;
  std::shared_ptr<const hefesto::tech::Technology> tech_to_load;  // what the fake `tech` installs, if set

 private:
  hefesto::platform::PortableServices services_;
  cmd::ScriptSession script_session_{project_};
  cmd::CommandRegistry registry_;
  cmd::Dispatcher dispatcher_;
};

// The built-in minimum technology renamed `beta` with a two-word version.
std::shared_ptr<const hefesto::tech::Technology> beta_technology() {
  std::string text{hefesto::tech::builtin_technology_text()};
  const auto name = text.find("    minimum\n");
  text.replace(name, 12, "    beta\n");
  const auto version = text.find("version 0.0");
  text.replace(version, 11, "version 1.2 beta");
  hefesto::platform::MemoryFileSystem fs;
  diag::NullSink sink;
  auto loaded = hefesto::tech::load_technology_text(text, "/t/beta.tech", fs, hefesto::tech::LoadOptions{}, sink);
  REQUIRE(loaded.ok());
  return loaded.value();
}

app::StartupOptions with_files(std::vector<std::string> names) {
  app::StartupOptions options;
  for (const auto& name : names) {
    options.files.push_back(app::classify_file_argument(name));
  }
  return options;
}

}  // namespace

TEST_CASE("nothing specified keeps the minimum technology", "[cap:app-startup][req:Default technology selection]") {
  Session s;
  const auto r = s.start({});
  REQUIRE(r.ok());
  CHECK(r.value().technology == "minimum");
  CHECK(s.calls.empty());
}

TEST_CASE("startup opens the layout window unless -nowindow", "[cap:app-startup][req:Startup file order]") {
  Session s;
  REQUIRE(s.start({}).ok());
  REQUIRE(s.editor.windows.current() != nullptr);  // a null-display frame, before any file is loaded
  // Regression (CMDEDIT-HIER-09, MODEL-G-050): like Magic's startup window it
  // shows "(UNNAMED)", which is the edit cell, and there is no box yet.
  REQUIRE(s.editor.windows.current()->root() != nullptr);
  CHECK(s.editor.windows.current()->root()->name() == "(UNNAMED)");
  CHECK(s.editor.edit_cell == s.editor.windows.current()->root());
  CHECK(s.editor.edit_root == s.editor.edit_cell);
  CHECK_FALSE(s.editor.box.has_value());
  CHECK(s.editor.undo.step_count() == 0);  // not recorded
  CHECK_FALSE(s.editor.styles.has_value());  // the minimum technology names no styletype files here
  Session headless;
  app::StartupOptions options;
  options.no_window = true;
  REQUIRE(headless.start(options).ok());
  CHECK(headless.editor.windows.current() == nullptr);
}

TEST_CASE("the technology of the first file is loaded before the file",
          "[cap:app-startup][req:Default technology selection]") {
  Session s;
  write_file(s.env.working_directory / "inv.mag", "magic\ntech sky130A\nmagscale 1 2\n");
  REQUIRE(s.start(with_files({"inv.mag"})).ok());
  CHECK(s.calls == std::vector<std::string>{"tech load sky130A", "load inv"});
  CHECK(s.reported(app::codes::kFileLoading, "Loading \"inv\" from command line."));
}

// Regression (LEFDEF-STARTUP-lef): the line was printed right after the -T
// load, before the startup files and command-line files, and without the
// version; Magic's Tcl startup prints it once, after the files
// (tcltk/magic.tcl.in:446).
TEST_CASE("the technology line follows the command-line files and names the version",
          "[cap:scripting-pdk-integration][req:Script-host startup sequence]") {
  Session s;
  write_file(s.env.working_directory / "inv.mag", "magic\ntech sky130A\n");
  app::StartupOptions options = with_files({"inv.mag"});
  options.technology = "gf180mcuD";
  REQUIRE(s.start(options).ok());
  std::vector<std::string> codes;
  for (const auto& d : s.sink.snapshot()) {
    if (d.code == app::codes::kTechUsing || d.code == app::codes::kFileLoading) {
      codes.push_back(d.code);
    }
  }
  CHECK(codes == std::vector<std::string>{std::string{app::codes::kFileLoading}, std::string{app::codes::kTechUsing}});
  CHECK(s.reported(app::codes::kTechUsing, "Using technology \"minimum\", version 0.0"));  // the fake `tech` loads nothing
}

// Regression: the line was printed only when startup's own -T or file
// technology load ran, so a PDK whose .magicrc runs `tech load` (as
// sky130A.magicrc does) and a start with the built-in minimum printed none;
// Magic's Tcl startup prints it every time (SCRIPT-API-14).
TEST_CASE("the technology line is printed when a startup file or nothing supplies the technology",
          "[cap:scripting-pdk-integration][req:Script-host startup sequence]") {
  Session minimum;
  REQUIRE(minimum.start({}).ok());
  CHECK(minimum.reported(app::codes::kTechUsing, "Using technology \"minimum\", version 0.0"));

  Session rc;
  rc.tech_to_load = beta_technology();
  write_file(rc.env.working_directory / ".magicrc", "tech load beta\n");
  REQUIRE(rc.start({}).ok());
  CHECK(rc.calls == std::vector<std::string>{"tech load beta"});
  CHECK(rc.reported(app::codes::kTechUsing, "Using technology \"beta\", version 1.2"));
}

// Regression: with magic-compat OFF a multi-word version (stored with its
// words LF-joined) broke the line in two. ON prints `lindex [tech version] 0`,
// the first word; OFF prints the whole version on one line.
TEST_CASE("the technology line's version: first word with magic-compat ON, whole version OFF",
          "[cap:scripting-pdk-integration][req:Script-host startup sequence]") {
  const auto using_line = [](const char* compat) {
    Session s;
    s.tech_to_load = beta_technology();
    app::StartupOptions options;
    options.technology = "beta";
    options.session_settings = {{"magic-compat", compat}};
    REQUIRE(s.start(options).ok());
    std::vector<std::string> lines;
    for (const auto& d : s.sink.snapshot()) {
      if (d.code == app::codes::kTechUsing) {
        lines.push_back(d.text);
      }
    }
    return lines;
  };
  CHECK(using_line("on") == std::vector<std::string>{"Using technology \"beta\", version 1.2"});
  CHECK(using_line("off") == std::vector<std::string>{"Using technology \"beta\", version 1.2 beta"});
}

TEST_CASE("option T overrides the file's technology; a failed -T is retried, not the file",
          "[cap:app-startup][req:Startup file order]") {
  Session s;
  write_file(s.env.working_directory / "inv.mag", "magic\ntech sky130A\n");
  app::StartupOptions options = with_files({"inv.mag"});
  options.technology = "gf180mcuD";
  REQUIRE(s.start(options).ok());
  CHECK(s.calls == std::vector<std::string>{"tech load gf180mcuD", "load inv"});

  Session f;
  write_file(f.env.working_directory / "inv.mag", "magic\ntech sky130A\n");
  options.technology = "failtech";
  const auto r = f.start(options);
  REQUIRE(r.ok());
  CHECK(f.calls == std::vector<std::string>{"tech load failtech", "tech load failtech", "load inv"});
  CHECK(f.reported(app::codes::kTechFailed, "Failed to load technology \"failtech\""));
  CHECK(r.value().technology == "minimum");
}

TEST_CASE("files load in command-line order and the window ends on the first",
          "[cap:app-startup][req:Command-line file arguments]") {
  Session s;
  REQUIRE(s.start(with_files({"a.mag", "b"})).ok());
  CHECK(s.calls == std::vector<std::string>{"load a", "load b", "load a"});
}

TEST_CASE("startup flushes the undo history after the command-line files",
          "[cap:app-startup][req:Command-line file arguments][cap:layout-undo]") {
  // Regression (M2 review): `undo` right after launch reverted the
  // command-line load, leaving the window on a cell with no edit cell.
  Session s;
  REQUIRE(s.start(with_files({"a.mag", "b"})).ok());
  REQUIRE(s.calls.size() == 3);
  CHECK(s.editor.undo.step_count() == 0);
  Session r{true};
  app::StartupOptions options = with_files({"a.mag"});
  options.recover = true;
  REQUIRE(r.start(options).ok());
  CHECK(r.editor.undo.step_count() == 0);
}

TEST_CASE("LEF files are read; unsupported types are reported and skipped",
          "[cap:app-startup][req:Command-line file arguments]") {
  Session s;
  const auto r = s.start(with_files({"cells.lef", "top.gds"}));
  REQUIRE(r.ok());
  CHECK(s.calls == std::vector<std::string>{"lef read cells.lef"});
  CHECK(s.reported(app::codes::kFileUnsupported, "GDS file \"top.gds\""));
  CHECK(r.value().loaded_files == std::vector<std::string>{"cells.lef"});
}

TEST_CASE("a .tcl argument is evaluated as a command script", "[cap:app-startup][req:Command-line file arguments]") {
  Session s;
  const auto script = s.dir.path() / "init.tcl";
  write_file(script, "load fromscript\n");
  REQUIRE(s.start(with_files({script.string()})).ok());
  CHECK(s.calls == std::vector<std::string>{"load fromscript"});
}

TEST_CASE("option r runs crash recovery instead of loading the files", "[cap:app-startup][req:Crash recovery at startup]") {
  Session s{/*with_crash=*/true};
  app::StartupOptions options = with_files({"a"});
  options.recover = true;
  REQUIRE(s.start(options).ok());
  CHECK(s.calls == std::vector<std::string>{"crash recover"});
  CHECK_FALSE(s.reported(app::codes::kRecoverUnavailable));
}

TEST_CASE("option r without a crash command reports that recovery is unavailable",
          "[cap:app-startup][req:Crash recovery at startup]") {
  Session s;
  app::StartupOptions options = with_files({"a"});
  options.recover = true;
  REQUIRE(s.start(options).ok());
  CHECK(s.calls.empty());  // recovery replaces loading the command-line files
  CHECK(s.reported(app::codes::kRecoverUnavailable));
}

TEST_CASE("startup without an editor session fails", "[cap:app-startup][req:Startup sequence]") {
  hefesto::platform::PortableServices services{
      hefesto::platform::PortableOptions{.storage_root = "/s", .pdk_roots = {}, .in_memory = true, .inline_tasks = true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession session{project};
  cmd::CommandRegistry registry;
  cmd::Dispatcher dispatcher{registry, services.view(), project, session};
  diag::NullSink sink;
  const auto r = app::run_startup(dispatcher, project, services.files(), {}, {}, sink);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == diag::codes::kCmdSession);
}

TEST_CASE("settings layers: user preferences, project, session; compat handed to the project settings",
          "[cap:hefesto-settings][req:Layered settings resolution]") {
  Session s;
  write_file(s.dir.path() / "prefs.json", R"({"units":"lambda","magic-compat":"off"})");
  s.env.user_preferences = s.dir.path() / "prefs.json";
  app::ProjectFile project;
  project.extra_settings["units"] = "microns";
  project.settings.compat.magic_compat = true;
  const auto folder = s.dir.path() / "proj";
  std::filesystem::create_directories(folder);
  REQUIRE(app::save_project(s.fs, folder, project).ok());
  s.env.project_folder = folder;
  app::StartupOptions options;
  options.session_settings = {{"snap", "internal"}, {"script-strict", "on"}};
  const auto r = s.start(options);
  REQUIRE(r.ok());
  REQUIRE(r.value().project.has_value());
  CHECK(s.editor.settings.effective("units")->value == "microns");
  CHECK(s.editor.settings.effective("units")->layer == app::SettingLayer::project);
  CHECK(s.editor.settings.effective("snap")->layer == app::SettingLayer::session);
  CHECK(s.project_.compat.magic_compat);  // project beats the user preference
  CHECK(s.project_.script_strict);        // session
}

TEST_CASE("the old units setting is read once into the units state", "[cap:cmd-coordinates-and-units][req:Units command]") {
  Session s;
  app::StartupOptions options;
  options.session_settings = {{"units", "microns"}};
  REQUIRE(s.start(options).ok());
  CHECK(s.editor.units.unit == hefesto::cmd::InputUnit::microns);
}

TEST_CASE("the undo-history-limit setting sets the history limit", "[cap:layout-undo][req:History limit]") {
  Session s;
  app::StartupOptions options;
  options.session_settings = {{"undo-history-limit", "2000"}};
  REQUIRE(s.start(options).ok());
  CHECK(s.editor.undo.limit() == 2000);

  Session low;
  app::StartupOptions rejected;
  rejected.session_settings = {{"undo-history-limit", "500"}};
  REQUIRE(low.start(rejected).ok());
  CHECK(low.editor.undo.limit() == 1000);  // below Magic's 1000: rejected, the default stays
}

TEST_CASE("the gds-time-zone setting pins the zone of GDS and CIF dates",
          "[cap:gds-read][req:Host mechanisms used by the reader]") {
  Session s;
  app::StartupOptions options;
  options.session_settings = {{"gds-time-zone", "UTC0"}};
  REQUIRE(s.start(options).ok());
  CHECK(s.editor.mask.time_zone == "UTC0");

  Session host;
  REQUIRE(host.start({}).ok());
  CHECK(host.editor.mask.time_zone.empty());  // unset: the host local zone
}

// M4 (scripting-pdk-integration "Startup files are scripts"): startup files
// are evaluated as Tcl; an error stops that file with Magic's text and the
// variables it set before the error land in its setting layer.
TEST_CASE("startup files are located and run as scripts", "[cap:hefesto-settings][req:Magic startup-file compatibility]") {
  Session s;
  write_file(s.env.home / ".magicrc", "set GND VSS\nfrobnicate \"box\"\nset VDD notreached\n");
  write_file(s.env.working_directory / ".magic", "set SUB VSUBS\n");
  const auto r = s.start({});
  REQUIRE(r.ok());
  REQUIRE(r.value().startup_files.size() == 2);
  CHECK(s.editor.settings.effective("gnd")->value == "VSS");
  CHECK(s.editor.settings.effective("gnd")->layer == app::SettingLayer::user);
  CHECK(s.editor.settings.effective("vdd")->value == "vdd!");
  CHECK(s.editor.settings.effective("sub")->value == "VSUBS");
  CHECK(s.reported("SCRIPT-PDK-001", R"(Error parsing user ".magicrc": invalid command name "frobnicate")"));
  CHECK(s.reported(app::codes::kStartupNote,
                   R"(Note:  Use of the file name ".magic" is deprecated.  Please change this to ".magicrc".)"));
}

TEST_CASE("a project opens with its pinned version, not the enabled one",
          "[cap:hefesto-pdk-manager][req:Per-project version pinning]") {
  Session s;
  const auto root = s.dir.path() / "pdks";
  Session::install(root, kHashA);
  Session::install(root, kHashB);
  write_file(root / "ciel/sky130/current", std::string{kHashB} + "\n");
  app::ProjectFile project;
  project.pdk = app::PdkPin{"sky130", "sky130A", kHashA, {}};
  const auto folder = s.dir.path() / "proj";
  std::filesystem::create_directories(folder);
  REQUIRE(app::save_project(s.fs, folder, project).ok());
  s.env.project_folder = folder;
  s.env.pdk_root = root;
  // M4: the PDK's rc file is a script and runs after consent (hefesto-security).
  hefesto::script::TestConsentHost consent{hefesto::script::ConsentDecision::run_once};
  s.editor.script.pdk_trust.set_consent_host(&consent);
  const auto r = s.start({});
  REQUIRE(r.ok());
  REQUIRE(s.calls.size() == 1);
  CHECK(s.calls[0] == "tech load " + (root / "ciel/sky130/versions" / kHashA / "sky130A/libs.tech/magic/sky130A.tech").string());
  // The pinned version's startup file seeds the PDK layer.
  CHECK(s.editor.settings.effective("vdd")->value == "VPWR");
  CHECK(s.editor.settings.effective("vdd")->layer == app::SettingLayer::pdk);
}

// Regression (macOS sign-off 2026-12-04): the desktop relaunched in the
// folder where "Pin to project" wrote `hefesto.project` started on the
// minimum technology without the pinned PDK's rc file.
TEST_CASE("a session started in a project folder opens its pinned version and asks before its rc file",
          "[cap:hefesto-pdk-manager][req:Per-project version pinning]") {
  Session s;
  const auto root = s.dir.path() / "pdks";
  Session::install(root, kHashA);
  app::ProjectFile project;
  project.pdk = app::PdkPin{"sky130", "sky130A", kHashA, {}};
  REQUIRE(app::save_project(s.fs, s.env.working_directory, project).ok());
  s.env.pdk_root = root;  // no project_folder: the front end names none
  hefesto::script::TestConsentHost consent{hefesto::script::ConsentDecision::run_once};
  s.editor.script.pdk_trust.set_consent_host(&consent);
  const auto r = s.start({});
  REQUIRE(r.ok());
  REQUIRE(r.value().project.has_value());
  REQUIRE(consent.requests().size() == 1);
  CHECK(consent.requests().front().pdk == hefesto::script::PdkIdentity{"sky130", "sky130A", kHashA});
  REQUIRE(s.calls.size() == 1);
  CHECK(s.calls[0] == "tech load " + (root / "ciel/sky130/versions" / kHashA / "sky130A/libs.tech/magic/sky130A.tech").string());
  CHECK(s.editor.settings.effective("vdd")->value == "VPWR");
}

// Regression (macOS sign-off 2026-12-04): a project `.magicrc` that sources
// the store's rc file ran the untrusted PDK's scripts without the prompt.
TEST_CASE("a store rc file sourced from a project .magicrc asks for consent",
          "[cap:hefesto-security][req:Consent before implicit script execution]") {
  Session s;
  const auto root = s.dir.path() / "pdks";
  Session::install(root, kHashA);
  const auto magic = root / "ciel/sky130/versions" / kHashA / "sky130A/libs.tech/magic";
  write_file(magic / "sky130A.magicrc", "set VDD VPWR\nsource [file join [file dirname [info script]] sky130A.tcl]\n");
  write_file(magic / "sky130A.tcl", "set GND VGND\n");
  write_file(s.env.working_directory / ".magicrc", "source " + (magic / "sky130A.magicrc").string() + "\n");
  s.env.pdk_root = root;
  s.env.grant_working_directory = true;

  SECTION("declined: nothing of the PDK runs") {
    hefesto::script::TestConsentHost consent;  // declines
    s.editor.script.pdk_trust.set_consent_host(&consent);
    REQUIRE(s.start({}).ok());
    REQUIRE(consent.requests().size() == 1);
    CHECK(consent.requests().front().pdk == hefesto::script::PdkIdentity{"sky130", "sky130A", kHashA});
    CHECK(s.editor.settings.effective("vdd")->value == "vdd!");
    CHECK(s.reported("SCRIPT-PDK-001", "was not run (no consent)"));
  }
  SECTION("run once: asked once, the files the rc sources run too") {
    hefesto::script::TestConsentHost consent{hefesto::script::ConsentDecision::run_once};
    s.editor.script.pdk_trust.set_consent_host(&consent);
    REQUIRE(s.start({}).ok());
    CHECK(consent.requests().size() == 1);
    CHECK(s.editor.settings.effective("vdd")->value == "VPWR");
    CHECK(s.editor.settings.effective("gnd")->value == "VGND");
  }
}

TEST_CASE("a missing pinned version is reported and the minimum technology is kept",
          "[cap:hefesto-pdk-manager][req:Per-project version pinning]") {
  Session s;
  const auto root = s.dir.path() / "pdks";
  Session::install(root, kHashB);  // another version is installed and enabled
  write_file(root / "ciel/sky130/current", std::string{kHashB} + "\n");
  app::ProjectFile project;
  project.pdk = app::PdkPin{"sky130", "sky130A", kHashA, {}};
  const auto folder = s.dir.path() / "proj";
  std::filesystem::create_directories(folder);
  REQUIRE(app::save_project(s.fs, folder, project).ok());
  write_file(s.env.working_directory / "inv.mag", "magic\ntech sky130A\n");
  s.env.project_folder = folder;
  s.env.pdk_root = root;
  app::StartupOptions options = with_files({"inv"});
  const auto r = s.start(options);
  REQUIRE(r.ok());
  CHECK(s.reported(app::codes::kPinMissing, std::string{"pdk install sky130A "} + kHashA));
  CHECK(s.calls == std::vector<std::string>{"load inv"});  // no substitute version, no file technology
  CHECK(r.value().technology == "minimum");
}

TEST_CASE("a technology name resolves through the PDK root", "[cap:hefesto-files-and-pdks][req:PDK store]") {
  Session s;
  const auto root = s.dir.path() / "pdks";
  Session::install(root, kHashB);
  write_file(root / "ciel/sky130/current", std::string{kHashB} + "\n");
  s.env.pdk_root = root;
  app::StartupOptions options;
  options.technology = "sky130A";
  REQUIRE(s.start(options).ok());
  REQUIRE(s.calls.size() == 1);
  CHECK(s.calls[0] == "tech load " + (root / "ciel/sky130/versions" / kHashB / "sky130A/libs.tech/magic/sky130A.tech").string());
}

TEST_CASE("an explicit PDK root becomes the session pdk-root setting",
          "[cap:hefesto-pdk-manager][req:Install layout compatible with ciel]") {
  Session s;
  s.env.pdk_root = s.dir.path() / "pdks";
  REQUIRE(s.start({}).ok());
  const auto root = s.editor.settings.effective("pdk-root");
  REQUIRE(root.has_value());
  CHECK(root->value == (s.dir.path() / "pdks").string());
  CHECK(root->layer == app::SettingLayer::session);
}

// Regression: the path-variable lookup captured the temporary startup object,
// so a `load` after startup crashed the desktop app (use after scope).
TEST_CASE("path variables still resolve after startup returns", "[cap:app-startup][req:Startup file order]") {
  Session s;
  s.env.install_root = s.dir.path() / "cad";
  REQUIRE(s.start({}).ok());
  const auto cad_root = s.editor.path_variables.get("CAD_ROOT");
  REQUIRE(cad_root.has_value());
  CHECK(*cad_root == (s.dir.path() / "cad").string());
  CHECK_FALSE(s.editor.path_variables.get("HEFESTO_UNSET_VARIABLE").has_value());
}

// Loading a cell by name after `-T <open_pdks>/libs.tech/magic/X.tech` failed
// in the desktop app: the PDK's .magicrc `addpath` lines cannot run before the
// Tcl binding, so startup applies Magic's open_pdks discovery instead.
TEST_CASE("an open_pdks technology adds the PDK's standard-cell libraries to the library path",
          "[cap:cell-library-resolution][req:Standard-cell library path discovery]") {
  Session s;
  const auto pdk = s.dir.path() / "sky130A";
  write_file(pdk / "libs.tech/magic/sky130A.tech", "tech\n  sky130A\nend\n");
  write_file(pdk / "libs.ref/sky130_fd_sc_hd/mag/sky130_fd_sc_hd__inv_1.mag", "magic\ntech sky130A\n");
  write_file(pdk / "libs.ref/sky130_fd_sc_hd/lef/sky130_fd_sc_hd.lef", "");
  app::StartupOptions options;
  options.technology = (pdk / "libs.tech/magic/sky130A.tech").string();
  REQUIRE(s.start(options).ok());
  const auto& library = s.editor.search_paths.library;
  CHECK(std::find(library.begin(), library.end(), (pdk / "libs.ref/sky130_fd_sc_hd/mag").string()) != library.end());
  CHECK(s.reported(app::codes::kLibraryPath, "Cell path is now"));
}

TEST_CASE("a technology outside an open_pdks tree leaves the library path alone",
          "[cap:cell-library-resolution][req:Standard-cell library path discovery]") {
  Session s;
  write_file(s.dir.path() / "tech/scmos.tech", "tech\n  scmos\nend\n");
  write_file(s.dir.path() / "tech/cells/a.mag", "magic\n");
  app::StartupOptions options;
  options.technology = (s.dir.path() / "tech/scmos.tech").string();
  REQUIRE(s.start(options).ok());
  CHECK_FALSE(s.reported(app::codes::kLibraryPath));
}

TEST_CASE("startup records the opened project in the recent-projects list",
          "[cap:hefesto-pdk-manager][req:Uninstall and cleanup]") {
  Session s;
  const auto folder = s.dir.path() / "proj";
  std::filesystem::create_directories(folder);
  REQUIRE(app::save_project(s.fs, folder, app::ProjectFile{}).ok());
  s.env.project_folder = folder;
  s.env.recent_projects = s.dir.path() / "state/recent-projects.json";
  REQUIRE(s.start({}).ok());
  CHECK(s.editor.settings.effective("recent-projects-file")->value == s.env.recent_projects->string());
  const auto list = app::load_recent_projects(s.fs, *s.env.recent_projects);
  REQUIRE(list.ok());
  CHECK(list.value() == std::vector<std::filesystem::path>{folder});
  CHECK(s.editor.settings.effective("pdk-update-check")->value == "on");  // built-in default
}

TEST_CASE("startup technology: the command line wins over a startup script",
          "[cap:tech-loading-and-scaling][req:Startup technology selection]") {
  Session s;
  write_file(s.env.working_directory / ".magicrc", "tech load gf180mcuD\n");
  app::StartupOptions options;
  options.technology = "sky130A";
  REQUIRE(s.start(options).ok());
  // The startup script's `tech load` is not run (ignored while -T holds).
  CHECK(s.calls == std::vector<std::string>{"tech load sky130A"});
}

TEST_CASE("startup technology: taken from the layout argument, else the minimum fallback",
          "[cap:tech-loading-and-scaling][req:Startup technology selection]") {
  Session s;
  write_file(s.env.working_directory / "inv.mag", "magic\ntech tiny\ntimestamp 0\n<< end >>\n");
  REQUIRE(s.start(with_files({"inv.mag"})).ok());
  CHECK(s.calls == std::vector<std::string>{"tech load tiny", "load inv"});

  // A failed default keeps (re-loads) the bootstrap technology `minimum`.
  Session f;
  write_file(f.env.working_directory / "inv.mag", "magic\ntech failtech\n<< end >>\n");
  const auto r = f.start(with_files({"inv.mag"}));
  REQUIRE(r.ok());
  CHECK(f.calls == std::vector<std::string>{"tech load failtech", "load inv"});
  CHECK(r.value().technology == "minimum");
}

// The iPadOS front end has no command line, environment or startup files:
// it hands run_startup the settings-chosen technology (the -T equivalent),
// user startup files disabled (-norcfile) and the file opened from another
// app. The shared startup keeps the precedence order for those inputs.
TEST_CASE("platform startup surface: a default PDK technology loads before an opened file",
          "[cap:app-startup][req:Platform startup surface]") {
  Session s;
  s.env.host = nullptr;  // no environment on iPadOS
  write_file(s.env.home / ".magicrc", "tech load gf180mcuD\n");
  write_file(s.env.working_directory / "inv.mag", "magic\ntech gf180mcuD\n<< end >>\n");
  app::StartupOptions options = with_files({"inv.mag"});
  options.technology = "sky130A";  // the PDK selected as default in settings
  options.no_rc = true;
  const auto r = s.start(options);
  REQUIRE(r.ok());
  CHECK(r.value().startup_files.empty());
  CHECK(s.calls == std::vector<std::string>{"tech load sky130A", "load inv"});
  REQUIRE(s.editor.windows.current() != nullptr);  // the opened cell is shown in the startup window
}

// ---- the script sandbox's granted roots (security finding S-11, S-03) -----------------------

namespace {

bool has_root(const std::vector<std::filesystem::path>& roots, const std::filesystem::path& root) {
  return std::find(roots.begin(), roots.end(), root) != roots.end();
}

}  // namespace

TEST_CASE("the working directory is granted only when asked for and not / or the home folder",
          "[cap:hefesto-security][req:Script sandbox enforcement]") {
  {
    Session s;  // the desktop: no working directory
    REQUIRE(s.start({}).ok());
    REQUIRE(s.editor.script.interp != nullptr);
    CHECK_FALSE(has_root(s.editor.script.sandbox.granted_roots, s.env.working_directory));
  }
  {
    Session s;  // the command line
    s.env.grant_working_directory = true;
    REQUIRE(s.start({}).ok());
    CHECK(has_root(s.editor.script.sandbox.granted_roots, s.env.working_directory));
  }
  for (const char* which : {"root", "home", "above home"}) {
    INFO(which);
    Session s;
    s.env.grant_working_directory = true;
    const std::string_view name{which};
    s.env.working_directory = name == "root" ? std::filesystem::path{"/"}
                              : name == "home" ? s.env.home
                                               : s.env.home.parent_path();
    REQUIRE(s.start({}).ok());
    CHECK_FALSE(has_root(s.editor.script.sandbox.granted_roots, s.env.working_directory));
  }
}

TEST_CASE("the install root and the PDK store are read-only roots of the script sandbox",
          "[cap:hefesto-security][req:Script sandbox enforcement]") {
  Session s;
  s.env.install_root = s.dir.path() / "install";
  s.env.pdk_root = s.dir.path() / "pdks";
  std::filesystem::create_directories(*s.env.pdk_root);
  REQUIRE(s.start({}).ok());
  const auto& policy = s.editor.script.sandbox;
  CHECK(has_root(policy.read_only_roots, s.env.install_root / "assets"));
  CHECK(has_root(policy.read_only_roots, s.env.install_root / "magic"));
  CHECK_FALSE(has_root(policy.granted_roots, s.env.install_root));
  CHECK_FALSE(has_root(policy.granted_roots, *s.env.pdk_root));
}

// Regression (review of PR #101): since M8-D10 the install root defaults to
// the install prefix (/usr/local, /opt/homebrew), and the whole prefix was a
// read-only root, readable by every project script. Only its `assets` and
// `magic` folders are.
TEST_CASE("Install prefix not readable by scripts", "[cap:app-startup][req:Installation root and search paths]") {
  Session s;
  const auto prefix = s.dir.path() / "usr-local";
  for (const char* folder : {"assets/schematic/xschem_library/devices", "magic/sys", "other", "bin"}) {
    std::filesystem::create_directories(prefix / folder);
  }
  s.env.install_root = prefix;
  REQUIRE(s.start({}).ok());
  CHECK_FALSE(has_root(s.editor.script.sandbox.read_only_roots, prefix));
  const hefesto::script::SandboxFilesystem layer(s.editor.script.sandbox);
  const auto check = [&](const std::filesystem::path& path) { return layer.check("open", path.string(), "/"); };
  const auto library = check(prefix / "assets/schematic/xschem_library/devices/res.sym");
  CHECK(library.allowed);
  CHECK_FALSE(library.writable);
  CHECK(check(prefix / "magic/sys/.magicrc").allowed);
  CHECK_FALSE(check(prefix / "other/file").allowed);
  CHECK_FALSE(check(prefix / "bin/hefesto-cli").allowed);
}

TEST_CASE("the folder of an opened layout is granted, unless it is the home folder",
          "[cap:hefesto-security][req:Script sandbox enforcement]") {
  Session s;
  const auto project = s.dir.path() / "project";
  std::filesystem::create_directories(project);
  app::StartupOptions options;
  options.files.push_back(app::FileArgument{(project / "inv").string(), app::FileKind::cell});
  options.files.push_back(app::FileArgument{(s.env.home / "top").string(), app::FileKind::cell});
  REQUIRE(s.start(options).ok());
  CHECK(has_root(s.editor.script.sandbox.granted_roots, project));
  CHECK_FALSE(has_root(s.editor.script.sandbox.granted_roots, s.env.home));
}
