// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The New Project wizard, File > "New Project…" (board
// docs/design/mockups/Onboarding.dc.html pins 1-7; openspec/changes/m13-operations
// task 15.3, design D12, D16; capability hefesto-onboarding-and-help,
// requirements "New-project wizard" and "New-project command and atomic
// creation"; Q-TAPEOUT-147, -149).
//
// Five steps: Template, PDK, Location, Settings, Review. Each step checks
// its fields; Next stays disabled with an inline error until they are
// valid. Review lists the files to be written and the exact command line,
// and Create issues that same line (`project new -template <id> -pdk
// <name>@<version> [-units <u>] [-magic-compat off] [-agent <p>] <folder>`):
// the wizard never creates files itself, so the result is the one the
// command gives scripts and `hefesto-cli --new-project`. Settings equal to
// the defaults add no option, so the same choices give the same line as
// the CLI's defaults. A missing PDK offers Install (`pdk install <name>`).
//
// Core-free and toolkit-free: the PDKs, templates and the folder probe are
// inputs the window fills (pdk::Manager, ops::templates::Registry,
// std::filesystem). Unit-tested headless
// (tests/unit/shell/onboarding_wizard_model_test.cpp).
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::shell::onboarding {

enum class WizardStep : std::uint8_t { template_choice, pdk, location, settings, review };

inline constexpr std::array<std::string_view, 5> kWizardStepLabels = {"Template", "PDK", "Location", "Settings",
                                                                      "Review"};

/// One template the registry offers.
struct TemplateOption {
  std::string id;           // "analog-block"
  std::string title;        // "Analog block"
  std::string description;
  std::vector<std::string> pdks;   // PDK variants it supports
  bool available = true;           // false: drawn disabled (a later round)
  std::string unavailable_reason;  // "round 2"
  /// Files it writes, relative to the project folder, `{name}` replaced by
  /// the project name ("{name}.mag", "xschem/{name}.sch").
  std::vector<std::string> files;
};

/// One PDK variant with its installed versions.
struct PdkOption {
  std::string name;                   // "sky130A"
  std::vector<std::string> versions;  // installed versions, newest first; empty: not installed
  bool installing = false;
};

/// What the chosen project folder is.
enum class FolderState : std::uint8_t { absent, empty, not_empty, not_a_folder };
using FolderProbe = std::function<FolderState(const std::string& folder)>;

/// The Settings step's choices; the defaults add no option to the command.
inline constexpr std::array<std::string_view, 4> kUnitChoices = {"default", "microns", "lambda", "internal"};
inline constexpr std::string_view kNoAgent = "none";

struct WizardInputs {
  std::vector<TemplateOption> templates;
  std::vector<PdkOption> pdks;
  std::string parent;               // default parent folder (absolute, no trailing '/')
  std::vector<std::string> agents;  // agent providers besides "none"
  FolderProbe probe;                // empty: every folder counts as absent
};

struct WizardForm {
  std::string template_id;
  std::string pdk_filter;   // the Template step's PDK segment
  std::string pdk;
  std::string version;
  std::string name;
  std::string folder;       // absolute; follows the name until edited
  bool folder_edited = false;
  std::string units = std::string{kUnitChoices[0]};
  bool magic_compat = true;
  std::string agent = std::string{kNoAgent};
};

struct WizardView {
  std::string title = "New Project";
  int step = 0;                       // index into kWizardStepLabels
  std::array<bool, 5> step_done{};    // steps before the current one, valid
  std::array<bool, 5> step_error{};   // steps with an error
  std::string error;                  // the current step's inline error
  bool can_back = false;
  bool can_next = false;
  std::string next_label = "Next";    // "Create" on Review
  std::vector<std::string> files;     // Review: what will be written
  std::string command;                // Review: the exact line Create issues
  bool creating = false;
  std::string failure;                // the command's diagnostics after a failed Create
};

/// A project name: `[A-Za-z][A-Za-z0-9_]{0,63}` (Q-TAPEOUT-147).
[[nodiscard]] bool valid_project_name(std::string_view name) noexcept;

/// `folder` as one Tcl word: unchanged when it needs no quoting, else in braces.
[[nodiscard]] std::string tcl_word(std::string_view text);

class NewProjectWizardModel {
 public:
  explicit NewProjectWizardModel(WizardInputs inputs);

  [[nodiscard]] WizardStep step() const noexcept { return step_; }
  [[nodiscard]] const WizardForm& form() const noexcept { return form_; }
  [[nodiscard]] WizardView view() const;

  // Template step.
  [[nodiscard]] std::vector<const TemplateOption*> templates_shown() const;
  void set_pdk_filter(std::string_view pdk);
  void choose_template(std::string_view id);
  // PDK step.
  [[nodiscard]] std::vector<const PdkOption*> pdks_shown() const;
  void choose_pdk(std::string_view pdk, std::string_view version = {});
  /// The PDK manager line for a missing PDK; nullopt when it is installed or unknown.
  [[nodiscard]] std::optional<std::string> install_line(std::string_view pdk) const;
  /// The PDK list changed (an install finished).
  void set_pdks(std::vector<PdkOption> pdks);
  // Location step.
  void set_name(std::string_view name);
  void set_folder(std::string_view folder);
  // Settings step.
  void set_units(std::string_view units);
  void set_magic_compat(bool on) noexcept { form_.magic_compat = on; }
  void set_agent(std::string_view agent);

  /// The first error of `step`; empty when it is valid.
  [[nodiscard]] std::string step_error(WizardStep step) const;
  [[nodiscard]] bool can_next() const { return step_error(step_).empty() && !creating_; }
  /// Goes to the next step when the current one is valid; false otherwise.
  bool next();
  bool back();

  /// The files Review lists, under the project folder's name.
  [[nodiscard]] std::vector<std::string> files() const;
  /// The exact `project new` line Review shows.
  [[nodiscard]] std::string command() const;
  /// Create: the line to issue (the same as command()); nullopt when not on
  /// a valid Review or already creating.
  [[nodiscard]] std::optional<std::string> create();
  /// The issued line's result: success ends the wizard; a failure keeps it
  /// open on Review with the diagnostics.
  void finish(bool ok, std::string diagnostics);
  [[nodiscard]] bool done() const noexcept { return done_; }

 private:
  [[nodiscard]] const TemplateOption* chosen_template() const;
  [[nodiscard]] const PdkOption* find_pdk(std::string_view name) const;
  [[nodiscard]] std::string template_error() const;
  [[nodiscard]] std::string pdk_error() const;
  [[nodiscard]] std::string location_error() const;
  [[nodiscard]] std::string folder_error() const;
  [[nodiscard]] std::string settings_error() const;
  [[nodiscard]] std::string options() const;

  WizardInputs inputs_;
  WizardForm form_;
  WizardStep step_ = WizardStep::template_choice;
  bool creating_ = false;
  bool done_ = false;
  std::string failure_;
};

}  // namespace hefesto::shell::onboarding
