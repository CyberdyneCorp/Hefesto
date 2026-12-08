// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The New Project wizard (openspec/changes/m13-operations task 15.3; board
// docs/design/mockups/Onboarding.dc.html pins 1-7; Q-TAPEOUT-147, -149):
// each step's validation, Install for a missing PDK, the command Review
// shows and that Create issues the same line, the failure path, and
// File > "New Project…".
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "onboarding_menu.hpp"
#include "onboarding_wizard_model.hpp"
#include "ops_menu.hpp"

using namespace hefesto::shell;
using namespace hefesto::shell::onboarding;

#define WIZARD_REQ "[cap:hefesto-onboarding-and-help][req:New-project wizard]"
#define COMMAND_REQ "[cap:hefesto-onboarding-and-help][req:New-project command and atomic creation]"

namespace {

constexpr const char* kSkyVersion = "0fe599b2afb6";

WizardInputs inputs() {
  WizardInputs in;
  in.templates = {
      TemplateOption{"empty-layout", "Empty layout", "One top cell", {"sky130A", "gf180mcuD", "ihp-sg13g2"}, true, {},
                     {"{name}.mag"}},
      TemplateOption{"analog-block", "Analog block", "Schematic, symbol, layout, testbench",
                     {"sky130A", "gf180mcuD", "ihp-sg13g2"}, true, {},
                     {"{name}.mag", "xschem/{name}.sch", "xschem/{name}.sym", "xschem/tb_{name}.sch"}},
      TemplateOption{"std-cell", "Standard-cell block", "Rows", {"sky130A"}, false, "round 2", {}},
  };
  in.pdks = {PdkOption{"sky130A", {kSkyVersion, "5740c4a81c42"}, false}, PdkOption{"gf180mcuD", {}, false},
             PdkOption{"ihp-sg13g2", {"a7bf96c0d214"}, false}};
  in.parent = "/home/ana/chips";
  in.agents = {"offline"};
  in.probe = [](const std::string& folder) {
    if (folder == "/home/ana/chips/full") return FolderState::not_empty;
    if (folder == "/home/ana/chips/file") return FolderState::not_a_folder;
    if (folder == "/home/ana/chips/empty") return FolderState::empty;
    return FolderState::absent;
  };
  return in;
}

// Template and PDK chosen, on the Location step.
NewProjectWizardModel at_location() {
  NewProjectWizardModel wizard(inputs());
  wizard.choose_template("analog-block");
  REQUIRE(wizard.next());
  REQUIRE(wizard.next());
  REQUIRE(wizard.step() == WizardStep::location);
  return wizard;
}

NewProjectWizardModel at_review(const std::string& name) {
  NewProjectWizardModel wizard = at_location();
  wizard.set_name(name);
  REQUIRE(wizard.next());
  REQUIRE(wizard.next());
  REQUIRE(wizard.step() == WizardStep::review);
  return wizard;
}

}  // namespace

TEST_CASE("Wizard has the five steps of the spec", COMMAND_REQ) {
  CHECK(std::vector<std::string_view>(kWizardStepLabels.begin(), kWizardStepLabels.end()) ==
        std::vector<std::string_view>{"Template", "PDK", "Location", "Settings", "Review"});
  const NewProjectWizardModel wizard(inputs());
  const WizardView view = wizard.view();
  CHECK(view.title == "New Project");
  CHECK(view.step == 0);
  CHECK_FALSE(view.can_back);
  CHECK_FALSE(view.can_next);
  CHECK(view.error.empty());  // nothing chosen yet: no error shown
}

TEST_CASE("Template step: Next needs an available template of the chosen PDK", WIZARD_REQ) {
  NewProjectWizardModel wizard(inputs());
  CHECK(wizard.templates_shown().size() == 3);
  wizard.choose_template("std-cell");  // drawn disabled: not chosen
  CHECK(wizard.form().template_id.empty());
  CHECK_FALSE(wizard.next());
  wizard.set_pdk_filter("gf180mcuD");
  CHECK(wizard.templates_shown().size() == 2);
  wizard.choose_template("analog-block");
  CHECK(wizard.can_next());
  CHECK(wizard.next());
  CHECK(wizard.step() == WizardStep::pdk);
  CHECK(wizard.view().step_done[0]);
}

TEST_CASE("PDK step: installed versions newest first, Install for a missing PDK", WIZARD_REQ) {
  NewProjectWizardModel wizard(inputs());
  wizard.choose_template("analog-block");
  REQUIRE(wizard.next());
  CHECK(wizard.form().pdk == "sky130A");
  CHECK(wizard.form().version == kSkyVersion);
  CHECK(wizard.pdks_shown().size() == 3);
  wizard.choose_pdk("sky130A", "5740c4a81c42");
  CHECK(wizard.form().version == "5740c4a81c42");
  wizard.choose_pdk("gf180mcuD");
  CHECK_FALSE(wizard.can_next());
  CHECK(wizard.view().error == "gf180mcuD is not installed. Install it first.");
  CHECK(wizard.view().step_error[1]);
  CHECK(wizard.install_line("gf180mcuD") == "pdk install gf180mcuD");
  CHECK_FALSE(wizard.install_line("sky130A").has_value());
  // The install finished: the PDK list is refreshed and the newest version chosen.
  std::vector<PdkOption> pdks = inputs().pdks;
  pdks[1].versions = {"c6b3d7ff2a10"};
  wizard.set_pdks(pdks);
  CHECK(wizard.form().version == "c6b3d7ff2a10");
  CHECK(wizard.can_next());
}

TEST_CASE("Location step: the name rule", COMMAND_REQ) {
  NewProjectWizardModel wizard = at_location();
  CHECK(wizard.view().error.empty());  // untouched
  CHECK_FALSE(wizard.can_next());
  for (const std::string& bad : std::vector<std::string>{"1opamp", "op-amp", "_x", std::string(65, 'a'), "op amp"}) {
    wizard.set_name(bad);
    CHECK_FALSE(wizard.can_next());
    CHECK(wizard.view().error == "The name must start with a letter and use only letters, digits and _ (at most 64).");
  }
  wizard.set_name("A" + std::string(63, '_'));
  CHECK(wizard.can_next());
  wizard.set_name("opamp1");
  CHECK(wizard.form().folder == "/home/ana/chips/opamp1");
  CHECK(wizard.can_next());
  CHECK(valid_project_name("x"));
  CHECK_FALSE(valid_project_name(""));
}

TEST_CASE("Folder not empty", COMMAND_REQ) {
  NewProjectWizardModel wizard = at_location();
  wizard.set_name("full");
  CHECK_FALSE(wizard.can_next());
  CHECK(wizard.view().error == "The folder /home/ana/chips/full is not empty.");
  CHECK(wizard.view().step_error[2]);
  wizard.set_folder("/home/ana/chips/file");
  CHECK(wizard.view().error == "/home/ana/chips/file is a file, not a folder.");
  wizard.set_folder("relative/path");
  CHECK(wizard.view().error == "Choose a folder.");
  wizard.set_folder("/home/ana/chips/empty");
  CHECK(wizard.can_next());
  wizard.set_name("other");  // an edited folder no longer follows the name
  CHECK(wizard.form().folder == "/home/ana/chips/empty");
}

TEST_CASE("Settings step: defaults magic-compat on, agent none, add no option", COMMAND_REQ) {
  NewProjectWizardModel wizard = at_review("opamp1");
  CHECK(wizard.form().magic_compat);
  CHECK(wizard.form().agent == "none");
  CHECK(wizard.form().units == "default");
  CHECK(wizard.command() == std::string{"project new -template analog-block -pdk sky130A@"} + kSkyVersion +
                                " /home/ana/chips/opamp1");
  wizard.set_units("microns");
  wizard.set_magic_compat(false);
  wizard.set_agent("offline");
  wizard.set_units("parsecs");  // not a choice: ignored
  wizard.set_agent("unknown");  // not a provider: ignored
  CHECK(wizard.command() == std::string{"project new -template analog-block -pdk sky130A@"} + kSkyVersion +
                                " -units microns -magic-compat off -agent offline /home/ana/chips/opamp1");
}

TEST_CASE("Same result from the wizard and the CLI: Create issues the command Review shows", COMMAND_REQ) {
  NewProjectWizardModel wizard = at_review("opamp1");
  const WizardView review = wizard.view();
  CHECK(review.next_label == "Create");
  CHECK(review.files == std::vector<std::string>{"opamp1/hefesto.project", "opamp1/opamp1.mag",
                                                 "opamp1/xschem/opamp1.sch", "opamp1/xschem/opamp1.sym",
                                                 "opamp1/xschem/tb_opamp1.sch"});
  const auto issued = wizard.create();
  REQUIRE(issued.has_value());
  CHECK(*issued == review.command);
  CHECK(wizard.view().creating);
  CHECK_FALSE(wizard.create().has_value());  // one Create at a time
  CHECK_FALSE(wizard.view().can_back);
  wizard.finish(true, {});
  CHECK(wizard.done());
}

TEST_CASE("A failed Create keeps the wizard open with the diagnostics", COMMAND_REQ) {
  NewProjectWizardModel wizard = at_review("opamp1");
  REQUIRE(wizard.create().has_value());
  wizard.finish(false, "error: OPS-PROJECT-002: the folder is not empty");
  CHECK_FALSE(wizard.done());
  const WizardView view = wizard.view();
  CHECK_FALSE(view.creating);
  CHECK(view.failure == "error: OPS-PROJECT-002: the folder is not empty");
  CHECK(view.step_error[4]);
  CHECK(wizard.create().has_value());  // Create again after fixing outside
}

TEST_CASE("Folders with spaces and Tcl characters are quoted in the command", COMMAND_REQ) {
  CHECK(tcl_word("/home/ana/chips/opamp1") == "/home/ana/chips/opamp1");
  CHECK(tcl_word("/home/ana/my chips/opamp1") == "{/home/ana/my chips/opamp1}");
  CHECK(tcl_word("/tmp/a$b") == "{/tmp/a$b}");
  CHECK(tcl_word("/tmp/{x") == "/tmp/\\{x");
  NewProjectWizardModel wizard = at_location();
  wizard.set_name("opamp1");
  wizard.set_folder("/home/ana/my chips/opamp1");
  REQUIRE(wizard.next());
  REQUIRE(wizard.next());
  CHECK(wizard.command().ends_with(" {/home/ana/my chips/opamp1}"));
}

TEST_CASE("File menu starts with New Project…", WIZARD_REQ) {
  MenuBarView view;
  MenuBarMenu file;
  file.title = "File";
  MenuBarItem open;
  open.label = "Open…";
  file.items.push_back(open);
  view.menus.push_back(file);
  add_new_project_item(view);
  add_new_project_item(view);  // idempotent
  REQUIRE(view.menus[0].items.size() == 2);
  CHECK(view.menus[0].items[0].label == "New Project…");
  CHECK(view.menus[0].items[0].script == "hefesto::new_project");
  MenuBarView no_file;
  add_new_project_item(no_file);
  CHECK(no_file.menus.empty());
}

TEST_CASE("Options menu ends with Privacy & Updates… and File starts with New Project…",
          "[cap:hefesto-product-operations][req:Operations settings and consent]") {
  MenuBarView view;
  MenuBarMenu file;
  file.title = "File";
  MenuBarMenu options;
  options.title = "Options";
  MenuBarItem grid;
  grid.label = "Grid";
  options.items.push_back(grid);
  view.menus = {file, options};
  operations::add_ops_menu_items(view);
  operations::add_ops_menu_items(view);
  REQUIRE(view.menus[0].items.size() == 1);
  CHECK(view.menus[0].items[0].script == "hefesto::new_project");
  REQUIRE(view.menus[1].items.size() == 2);
  CHECK(view.menus[1].items[1].label == "Privacy & Updates…");
  CHECK(view.menus[1].items[1].script == "hefesto::privacy_settings");
}
