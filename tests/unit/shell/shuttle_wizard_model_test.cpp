// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Export for Shuttle wizard's view model, headless
// (openspec/changes/m13-tapeout-shuttle task 10.2; capability
// tapeout-shuttle-packages "Export for Shuttle wizard"; Q-TAPEOUT-333):
// every step's state, Next disabled while a step has an error, the
// "Metadata error blocks the last step" scenario, the `shuttle` command
// lines Export issues, and the step change within 100 ms (design D15).
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "../../../src/shell/desktop/src/shuttle_wizard_model.hpp"
#include "hefesto/gui/wrapper.hpp"
#include "hefesto/shell/menu_bar_model.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"

namespace shell = hefesto::shell;
namespace shuttle = hefesto::tapeout::shuttle;
namespace fs = std::filesystem;

#define WIZARD_TAGS "[cap:tapeout-shuttle-packages][req:Export for Shuttle wizard]"

namespace {

struct Scratch {
  fs::path root;
  Scratch() {
    std::random_device rd;
    root = fs::temp_directory_path() / ("hefesto-shuttle-wizard-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(root);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;
  ~Scratch() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

std::string info_yaml(bool vapwr) {
  std::string text = "project:\n  title: \"Counter\"\n  author: \"Hefesto\"\n  discord: \"\"\n  description: \"d\"\n"
                     "  language: \"Verilog\"\n  clock_hz: 0\n  tiles: \"1x1\"\n  top_module: \"tt_um_x\"\n"
                     "  analog_pins: 0\n  uses_vapwr: " +
                     std::string{vapwr ? "true" : "false"} + "\n  source_files:\n    - \"project.v\"\npinout:\n";
  for (const char* group : {"ui", "uo", "uio"}) {
    for (int i = 0; i < 8; ++i) {
      text += "  " + std::string{group} + "[" + std::to_string(i) + "]: \"\"\n";
    }
  }
  return text + "yaml_version: 6\n";
}

/// The seven built-in profiles, a sky130A project with a `tt_um_x` top.
shell::ShuttleWizardInput input(const std::string& metadata, const std::string& project = "/proj") {
  shell::ShuttleWizardInput in;
  const shuttle::BuiltinProfileSource source;
  for (const auto& ref : source.list()) {
    auto loaded = source.load(ref.id);
    REQUIRE(loaded.ok());
    in.profiles.push_back(shell::ShuttleWizardProfile{loaded.value(), ref});
  }
  in.pdk_variant = "sky130A";
  in.pdk_pin = "sky130A@0fe599b2";
  in.cells = {"tt_um_x", "inv"};
  in.project_dir = project;
  in.metadata_text = metadata;
  return in;
}

std::size_t row_of(const shell::ShuttleWizardModel& m, std::string_view id) {
  for (std::size_t i = 0; i < m.programs().size(); ++i) {
    if (m.programs()[i].id == id) {
      return i;
    }
  }
  FAIL("no program " << id);
  return 0;
}

bool has_text(const std::vector<shell::ShuttleWizardError>& errors, std::string_view text) {
  return std::any_of(errors.begin(), errors.end(),
                     [text](const shell::ShuttleWizardError& e) { return e.text.find(text) != std::string::npos; });
}

}  // namespace

TEST_CASE("Program step lists the profiles with source and verification", WIZARD_TAGS) {
  shell::ShuttleWizardModel m{input(info_yaml(false)), {}};
  CHECK(m.step() == shell::ShuttleStep::program);
  CHECK_FALSE(m.back_enabled());
  REQUIRE(m.programs().size() == 7);
  const auto& tt = m.programs()[row_of(m, "tinytapeout-sky130A")];
  CHECK(tt.enabled);
  CHECK(tt.source == "built-in");
  CHECK(tt.verified == "2026-12-02");
  CHECK(tt.version == "1");
  // Another PDK than the project's: shown disabled with the reason.
  const std::size_t gf = row_of(m, "tinytapeout-gf180mcuD");
  CHECK_FALSE(m.programs()[gf].enabled);
  CHECK(m.programs()[gf].disabled_reason == "for gf180mcuD; this project uses sky130A");
  CHECK_FALSE(m.select_program(gf));
  CHECK(m.select_program(row_of(m, "tinytapeout-sky130A")));
  CHECK(m.next_enabled());
}

TEST_CASE("Design step applies the profile's top rule and slot", WIZARD_TAGS) {
  shell::ShuttleWizardModel m{input(info_yaml(false)), {}};
  REQUIRE(m.select_program(row_of(m, "tinytapeout-sky130A")));
  REQUIRE(m.next());
  CHECK(m.step() == shell::ShuttleStep::design);
  CHECK(m.expected_top() == "tt_um_*");
  CHECK(m.slot() == "1x1");
  CHECK(m.die_area() == "161.000 × 111.520 µm");
  CHECK(m.forbidden_layers().find("met5") != std::string::npos);
  CHECK_FALSE(m.next_enabled());  // no top chosen yet (the pattern has no default)
  m.set_top("inv");
  CHECK(has_text(m.step_errors(), "must be named tt_um_*"));
  CHECK_FALSE(m.next_enabled());
  m.set_top("tt_um_missing");
  CHECK(has_text(m.step_errors(), "is not in the layout"));
  m.set_top("tt_um_x");
  m.set_slot("9x9");
  CHECK(has_text(m.step_errors(), "choose a slot"));
  m.set_slot("1x1");
  CHECK(m.step_errors().empty());
  CHECK(m.next_enabled());
}

TEST_CASE("Metadata error blocks the last step", WIZARD_TAGS) {
  // GIVEN a Tiny Tapeout export with uses_vapwr set and analog_pins 0.
  const Scratch s;
  shell::ShuttleWizardModel m{input(info_yaml(true)), {}};
  REQUIRE(m.select_program(row_of(m, "tinytapeout-sky130A")));
  REQUIRE(m.next());
  m.set_top("tt_um_x");
  REQUIRE(m.next());
  CHECK(m.step() == shell::ShuttleStep::metadata);
  // The Metadata step shows the program's text and Next is disabled.
  CHECK(has_text(m.metadata_errors(), "Projects with VAPWR power need at least one analog pin"));
  CHECK_FALSE(m.next_enabled());
  CHECK_FALSE(m.next());
  // WHEN the user reaches the Export step (the folder is fine), THEN Export is disabled.
  m.set_folder((s.root / "out").string());
  CHECK_FALSE(m.export_enabled());
  CHECK(m.export_command().empty());
  CHECK_FALSE(m.run_export());
  // Fixing the field clears the error as the user types.
  REQUIRE(m.set_metadata("project.uses_vapwr", "false"));
  CHECK(m.metadata_errors().empty());
  CHECK(m.next_enabled());
  CHECK(m.export_enabled());
}

TEST_CASE("Checks and Export steps issue the shuttle commands", WIZARD_TAGS) {
  const Scratch s;
  std::vector<std::string> ran;
  shell::ShuttleWizardModel m{input(info_yaml(false), (s.root / "my proj").string()),
                              [&ran](const std::string& line) {
                                ran.push_back(line);
                                return true;
                              }};
  REQUIRE(m.select_program(row_of(m, "tinytapeout-sky130A")));
  REQUIRE(m.next());
  m.set_top("tt_um_x");
  REQUIRE(m.next());
  // Metadata: the form lists the scalars; an edit is validated at once.
  const auto fields = m.metadata_fields();
  CHECK(std::any_of(fields.begin(), fields.end(), [](const auto& f) { return f.key == "project.title"; }));
  CHECK(std::any_of(fields.begin(), fields.end(), [](const auto& f) { return f.key == "pinout.ui[0]"; }));
  REQUIRE(m.set_metadata("project.title", "My counter"));
  REQUIRE(m.next());
  // Checks: before a run every item is not-run, in the program's order.
  CHECK(m.step() == shell::ShuttleStep::checks);
  const auto rows = m.check_rows();
  REQUIRE_FALSE(rows.empty());
  CHECK(rows.front().program_name == "Magic DRC");
  CHECK(std::all_of(rows.begin(), rows.end(), [](const auto& r) { return r.result == "not-run"; }));
  CHECK(m.next_enabled());
  REQUIRE(m.next());
  // Export: no folder yet.
  CHECK(m.step() == shell::ShuttleStep::export_package);
  CHECK_FALSE(m.next_enabled());
  CHECK_FALSE(m.export_enabled());
  m.set_folder((s.root / "out").string());
  CHECK(m.folder_kind() == "empty");
  m.set_zip(true);
  REQUIRE(m.export_enabled());
  const auto lines = m.export_commands();
  REQUIRE(lines.size() == 2);
  CHECK(lines[0] == "shuttle metadata tinytapeout-sky130A {" + (s.root / "my proj").string() +
                        "} set project.title {My counter}");
  CHECK(lines[1] == "shuttle export tinytapeout-sky130A " + (s.root / "out").string() + " -top tt_um_x -slot 1x1 -zip " +
                        (s.root / "out").string() + ".zip -project {" + (s.root / "my proj").string() +
                        "} -pdk sky130A@0fe599b2");
  CHECK(m.reveal_path().empty());
  REQUIRE(m.run_export());
  CHECK(ran == lines);
  CHECK(m.reveal_path() == (s.root / "out").string());
  m.set_summary({"package " + (s.root / "out").string(), "not ready"});
  CHECK(m.summary_text() == "package " + (s.root / "out").string() + "\nnot ready");
}

TEST_CASE("Export step refuses an unrecognised folder", WIZARD_TAGS) {
  const Scratch s;
  fs::create_directories(s.root / "busy");
  std::ofstream(s.root / "busy/notes.txt") << "mine\n";
  shell::ShuttleWizardModel m{input(info_yaml(false)), {}};
  REQUIRE(m.select_program(row_of(m, "tinytapeout-sky130A")));
  m.set_top("tt_um_x");
  m.set_folder((s.root / "busy").string());
  REQUIRE(m.folder_error().has_value());
  CHECK(m.folder_error()->code == "TAPEOUT-SHUTTLE-302");
  CHECK(m.folder_kind().empty());
  CHECK_FALSE(m.export_enabled());
}

TEST_CASE("a failed command stops the export", WIZARD_TAGS) {
  const Scratch s;
  int calls = 0;
  shell::ShuttleWizardModel m{input(info_yaml(false)), [&calls](const std::string&) {
                                ++calls;
                                return false;
                              }};
  REQUIRE(m.select_program(row_of(m, "tinytapeout-sky130A")));
  m.set_top("tt_um_x");
  REQUIRE(m.set_metadata("project.title", "x"));
  m.set_folder((s.root / "out").string());
  CHECK_FALSE(m.run_export());
  CHECK(calls == 1);  // the metadata line failed: the export line is not run
  CHECK(m.reveal_path().empty());
}

TEST_CASE("a wizard step change takes at most 100 ms", WIZARD_TAGS) {
  // design D15: "Wizard step change (view model) <= 100 ms".
  shell::ShuttleWizardModel m{input(info_yaml(false)), {}};
  REQUIRE(m.select_program(row_of(m, "tinytapeout-sky130A")));
  const auto start = std::chrono::steady_clock::now();
  REQUIRE(m.next());
  m.set_top("tt_um_x");
  REQUIRE(m.next());
  m.back();
  const auto elapsed = std::chrono::steady_clock::now() - start;
  CHECK(elapsed < std::chrono::milliseconds{100} * 3);
}

TEST_CASE("command words are quoted for Tcl", WIZARD_TAGS) {
  CHECK(shell::shuttle_tcl_word("plain") == "plain");
  CHECK(shell::shuttle_tcl_word("two words") == "{two words}");
  CHECK(shell::shuttle_tcl_word("") == "{}");
  CHECK(shell::shuttle_tcl_word("a{b") == "a\\{b");
  CHECK(shell::shuttle_tcl_word("$x") == "{$x}");
  CHECK(shell::shuttle_step_title(shell::ShuttleStep::export_package) == "Export");
}

TEST_CASE("File > Export for Shuttle… follows Export Image…", WIZARD_TAGS) {
  shell::MenuBarView view = shell::menu_bar_view(hefesto::gui::wrapper_menus(".layout1", true), {}, {}, {});
  shell::add_export_image_item(view);
  shell::add_export_shuttle_item(view);
  const shell::MenuBarMenu& file = view.menus.front();
  REQUIRE(file.title == "File");
  const auto image = std::find_if(file.items.begin(), file.items.end(),
                                  [](const shell::MenuBarItem& i) { return i.label == shell::kExportImageLabel; });
  REQUIRE(image != file.items.end());
  REQUIRE(image + 1 != file.items.end());
  CHECK((image + 1)->label == "Export for Shuttle…");
  CHECK((image + 1)->script == shell::kExportShuttleScript);
  // Not wired to a window yet (task 10.3): disabled, so the sentinel never runs as Tcl.
  CHECK_FALSE((image + 1)->enabled);
  CHECK((image + 1)->tooltip == shell::kExportShuttleTooltip);
  shell::MenuBarView ready = shell::menu_bar_view(hefesto::gui::wrapper_menus(".layout1", true), {}, {}, {});
  shell::add_export_shuttle_item(ready, true);
  const auto& items = ready.menus.front().items;
  const auto gds = std::find_if(items.begin(), items.end(), [](const auto& i) { return i.label == "Write GDS"; });
  REQUIRE(gds != items.end());
  REQUIRE(gds + 1 != items.end());
  CHECK((gds + 1)->label == "Export for Shuttle…");
  CHECK((gds + 1)->enabled);
}
