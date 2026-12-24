// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// File > "Export for Shuttle…" (board docs/design/mockups/ShuttleExport.dc.html;
// openspec/changes/m13-tapeout-shuttle design.md D11, task 10.2; capability
// tapeout-shuttle-packages "Export for Shuttle wizard"; Q-TAPEOUT-333).
// The view model of the five-step wizard:
// 1. Program: the registry's profiles (title, id, version, PDK, source,
//    verification date, notes); a profile for another PDK than the
//    project's is shown disabled with the reason.
// 2. Design: the package top (the profile's `top` rule applied, the
//    expected name shown) and the slot or tiles, with the die area, the
//    forbidden and pin layers of the choice.
// 3. Metadata: the program's metadata file as a form (Tiny Tapeout
//    `info.yaml`: the `project.*` and `pinout.*` scalars), validated as the
//    user types with tt::validate; its errors stay inline.
// 4. Checks: the sign-off summary rows (program name, result, severity,
//    stale); before a run, every item `not-run`.
// 5. Export: the target folder and its detected kind (empty, template
//    clone, previous export, refused), the `.zip` option, Export, then the
//    readiness summary, Copy summary and Reveal in folder.
// Next is disabled while the current step has an error; Export is disabled
// while any step has one ("Metadata error blocks the last step").
//
// Every action is a `shuttle` command line handed to the runner (the
// console runs and echoes it): `shuttle metadata … set …` for each edited
// field, then `shuttle export …`. Toolkit-free and unit-tested headless
// (tests/unit/shell/shuttle_wizard_model_test.cpp); the iPadOS screens
// (M14) use the same model.
//
// Owner: SHELL (m13-tapeout-shuttle design.md D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "hefesto/tapeout/shuttle/ports/signoff_port.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"

namespace hefesto::shell {

namespace shuttle = tapeout::shuttle;

enum class ShuttleStep : std::uint8_t { program, design, metadata, checks, export_package };

/// The step's title in the header ("Program", "Design", …).
[[nodiscard]] std::string_view shuttle_step_title(ShuttleStep step) noexcept;

/// One profile the wizard offers.
struct ShuttleWizardProfile {
  shuttle::ProgramProfile profile;
  shuttle::ProfileRef ref;  // source, location, verification date
};

/// What the wizard reads from the session when it opens.
struct ShuttleWizardInput {
  std::vector<ShuttleWizardProfile> profiles;  // the registry's winners, in its order
  std::string pdk_variant;                     // the project's PDK variant ("sky130A")
  std::string pdk_pin;                         // "<variant>@<hash>", empty when unpinned
  std::vector<std::string> cells;              // the layout's cell names
  std::string project_dir;                     // where info.yaml lives
  std::string metadata_text;                   // the project's metadata file, empty when none
};

/// One row of the Program step.
struct ShuttleProgramRow {
  std::string id, title, version, pdk, source, verified, notes;
  bool enabled = true;
  std::string disabled_reason;  // "for gf180mcuD; this project uses sky130A"
};

/// One field of the Metadata form: the dotted key and its text.
struct ShuttleMetadataField {
  std::string key;
  std::string value;
};

/// One inline error: the code and the program's text.
struct ShuttleWizardError {
  std::string code;
  std::string text;
};

/// One row of the Checks table.
struct ShuttleCheckRow {
  std::string program_name;
  std::string result;  // check_result_name()
  std::string severity;
  bool stale = false;
};

/// Runs one `shuttle` command line (the console echoes it); false when it failed.
using ShuttleCommandRunner = std::function<bool(const std::string& line)>;

class ShuttleWizardModel {
 public:
  ShuttleWizardModel(ShuttleWizardInput input, ShuttleCommandRunner runner);

  // --- navigation -------------------------------------------------------------
  [[nodiscard]] ShuttleStep step() const noexcept { return step_; }
  [[nodiscard]] bool next_enabled() const;
  [[nodiscard]] bool back_enabled() const noexcept { return step_ != ShuttleStep::program; }
  /// Moves on when next_enabled(); false otherwise.
  bool next();
  void back();
  /// The current step's errors (empty when Next is enabled).
  [[nodiscard]] std::vector<ShuttleWizardError> step_errors() const;

  // --- 1. Program -----------------------------------------------------------------
  [[nodiscard]] const std::vector<ShuttleProgramRow>& programs() const noexcept { return rows_; }
  /// Selects a row; a disabled row is not selected (false).
  bool select_program(std::size_t index);
  [[nodiscard]] std::optional<std::size_t> selected_program() const noexcept { return selected_; }

  // --- 2. Design ------------------------------------------------------------------
  void set_top(std::string top);
  void set_slot(std::string slot);
  [[nodiscard]] const std::string& top() const noexcept { return top_; }
  [[nodiscard]] const std::string& slot() const noexcept { return slot_; }
  /// The name the profile's `top` rule proposes ("tt_um_*", "user_project_wrapper").
  [[nodiscard]] std::string expected_top() const;
  [[nodiscard]] std::vector<std::string> slot_names() const;
  /// "161.000 × 111.520 µm" for a fixed slot, the generator otherwise; empty without a slot.
  [[nodiscard]] std::string die_area() const;
  [[nodiscard]] std::string forbidden_layers() const;
  [[nodiscard]] std::string pin_layers() const;

  // --- 3. Metadata ----------------------------------------------------------------
  [[nodiscard]] bool has_metadata() const;
  [[nodiscard]] std::vector<ShuttleMetadataField> metadata_fields() const;
  /// Sets one field (validated at once); false when the file refuses the value.
  bool set_metadata(const std::string& key, const std::string& value);
  [[nodiscard]] const std::vector<ShuttleWizardError>& metadata_errors() const noexcept { return metadata_errors_; }

  // --- 4. Checks ------------------------------------------------------------------
  void set_signoff(const shuttle::SignoffSummary& summary);
  [[nodiscard]] std::vector<ShuttleCheckRow> check_rows() const;
  [[nodiscard]] const std::string& signoff_note() const noexcept { return signoff_note_; }

  // --- 5. Export ------------------------------------------------------------------
  void set_folder(std::string folder);
  void set_zip(bool on) { zip_ = on; }
  [[nodiscard]] const std::string& folder() const noexcept { return folder_; }
  [[nodiscard]] bool zip() const noexcept { return zip_; }
  /// "empty", "template clone", "previous export"; empty when refused or unset.
  [[nodiscard]] const std::string& folder_kind() const noexcept { return folder_kind_; }
  [[nodiscard]] const std::optional<ShuttleWizardError>& folder_error() const noexcept { return folder_error_; }
  /// No step has an error and the folder is accepted.
  [[nodiscard]] bool export_enabled() const;
  /// The `shuttle export …` line Export issues (empty while disabled).
  [[nodiscard]] std::string export_command() const;
  /// The lines Export issues, in order: one `shuttle metadata … set` per
  /// edited field, then the export.
  [[nodiscard]] std::vector<std::string> export_commands() const;
  /// Runs export_commands() through the runner; false when one failed (the
  /// rest are not run) or Export is disabled.
  bool run_export();
  /// The readiness summary lines of the export (the command's TAPEOUT-SHUTTLE-403 lines).
  void set_summary(std::vector<std::string> lines);
  /// "Copy summary": the lines joined with newlines.
  [[nodiscard]] std::string summary_text() const;
  /// "Reveal in folder": the package folder once exported, else empty.
  [[nodiscard]] std::string reveal_path() const;

 private:
  [[nodiscard]] const shuttle::ProgramProfile* profile() const;
  [[nodiscard]] std::vector<ShuttleWizardError> design_errors() const;
  [[nodiscard]] std::vector<ShuttleWizardError> folder_errors() const;
  [[nodiscard]] std::vector<ShuttleWizardError> errors_of(ShuttleStep step) const;
  void program_changed();
  void validate_metadata();
  void inspect_folder();

  ShuttleWizardInput input_;
  ShuttleCommandRunner runner_;
  std::vector<ShuttleProgramRow> rows_;
  ShuttleStep step_ = ShuttleStep::program;
  std::optional<std::size_t> selected_;
  std::string top_, slot_, folder_, folder_kind_, signoff_note_;
  bool zip_ = false;
  bool exported_ = false;
  std::optional<shuttle::yaml::Document> metadata_;
  std::map<std::string, std::string> edited_;  // key -> value, in key order
  std::vector<ShuttleWizardError> metadata_errors_;
  std::optional<ShuttleWizardError> folder_error_;
  shuttle::SignoffSummary signoff_;
  std::vector<std::string> summary_;
};

struct MenuBarView;  // hefesto/shell/menu_bar_model.hpp

/// File > "Export for Shuttle…" (spec "Export for Shuttle wizard"). Its
/// script is not Tcl: the window opens the wizard for it. Until the main
/// window's menu dispatch opens the wizard (task 10.3), the item is shown
/// disabled with kExportShuttleTooltip, so choosing it never runs the
/// sentinel as Tcl (Q-TAPEOUT-333).
inline constexpr std::string_view kExportShuttleLabel = "Export for Shuttle…";
inline constexpr std::string_view kExportShuttleScript = "hefesto::export_shuttle";
inline constexpr std::string_view kExportShuttleTooltip =
    "Export for Shuttle: the wizard window is not wired in this build; use the shuttle command";

/// Adds File > "Export for Shuttle…" after "Export Image…" (else after
/// Write GDS, else at the end of File); no change without a File menu.
/// `window_ready`: the main window opens the wizard for the item.
void add_export_shuttle_item(MenuBarView& view, bool window_ready = false);

/// One Tcl word for a command line: as is when plain, else braced (or
/// backslash-escaped when braces would not hold it).
[[nodiscard]] std::string shuttle_tcl_word(std::string_view text);

}  // namespace hefesto::shell
