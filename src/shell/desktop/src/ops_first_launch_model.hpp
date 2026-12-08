// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The first-launch "Privacy and updates" sheet (board
// docs/design/mockups/Operations.dc.html pin 1; openspec/changes/m13-operations
// task 15.1, design D5, D16; capability hefesto-product-operations,
// requirement "Operations settings and consent"; Q-TAPEOUT-126, -127).
//
// FirstLaunchModel holds the three choices (crash reports, usage
// statistics, update checks) starting at their defaults (ask, off, on).
// "Use These Settings" returns the console lines that write the choices and
// mark the sheet answered; closing returns only the line that marks it
// answered, so the defaults stay. NetworkGate is the desktop's one switch
// for network operations: every operation (update check, crash report,
// telemetry) is submitted to it, and none runs before the sheet is answered
// or closed; then only the operations the answers allow run.
//
// Core-free and toolkit-free; unit-tested headless
// (tests/unit/shell/ops_first_launch_model_test.cpp).
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::shell::operations {

/// `privacy.crash-reports` (Q-TAPEOUT-126).
enum class CrashChoice : std::uint8_t { ask, always, never };

/// The sheet's segment labels, in board order.
inline constexpr std::array<std::string_view, 3> kCrashChoiceLabels = {"Ask", "Always", "Never"};

/// The setting value of a choice ("ask", "always", "never").
[[nodiscard]] std::string_view crash_choice_value(CrashChoice choice) noexcept;

/// The three consent choices of the sheet and the Privacy pane.
struct ConsentChoices {
  CrashChoice crash = CrashChoice::ask;  // privacy.crash-reports
  bool telemetry = false;                // privacy.telemetry
  bool update_checks = true;             // updates.check

  friend bool operator==(const ConsentChoices&, const ConsentChoices&) = default;
};

/// The defaults of Q-TAPEOUT-126: ask, off, on.
inline constexpr ConsentChoices kDefaultChoices{};

/// The console lines that write the settings (the shell's command surface
/// for CONSENT, task 4.1; see docs/design/m13-operations-ui-conformance.md).
[[nodiscard]] std::string set_crash_line(CrashChoice choice);
[[nodiscard]] std::string set_telemetry_line(bool on);
[[nodiscard]] std::string set_update_checks_line(bool on);
/// Marks the first-launch sheet answered (the first-launch state file).
inline constexpr std::string_view kFirstLaunchDoneLine = "preferences firstlaunch done";

/// One choice row of the sheet: what it is and what it sends.
struct ConsentCategory {
  std::string title;
  std::string sends;
};

struct FirstLaunchView {
  std::string title = "Privacy and updates";
  std::string intro;
  std::array<ConsentCategory, 3> categories;  // crash reports, usage statistics, update checks
  int crash = 0;                              // index into kCrashChoiceLabels
  bool telemetry = false;
  bool update_checks = true;
  std::string defaults_line;                  // "Defaults: Ask · Off · On"
  std::string accept_label = "Use These Settings";
  bool open = false;

  friend bool operator==(const FirstLaunchView&, const FirstLaunchView&) = default;
};

class FirstLaunchModel {
 public:
  /// `answered`: the first-launch state says the sheet was answered or
  /// closed before (then the sheet is never shown).
  explicit FirstLaunchModel(bool answered) noexcept;

  /// The sheet is showing: not answered yet and neither accepted nor closed.
  [[nodiscard]] bool is_open() const noexcept { return open_; }
  [[nodiscard]] const ConsentChoices& choices() const noexcept { return choices_; }
  [[nodiscard]] FirstLaunchView view() const;

  void set_crash(CrashChoice choice) noexcept;
  void set_telemetry(bool on) noexcept;
  void set_update_checks(bool on) noexcept;

  /// "Use These Settings": the three setting lines and kFirstLaunchDoneLine;
  /// closes the sheet. Empty when the sheet is not open.
  [[nodiscard]] std::vector<std::string> accept();
  /// The close button or Esc: kFirstLaunchDoneLine only, the choices go
  /// back to the defaults; closes the sheet. Empty when not open.
  [[nodiscard]] std::vector<std::string> close();

 private:
  ConsentChoices choices_;
  bool open_ = false;
};

/// A network operation of the desktop (Q-TAPEOUT-127: none of them before
/// the sheet is answered or closed).
enum class NetworkOperation : std::uint8_t { update_check, crash_report, telemetry };

/// Holds network operations until the first-launch sheet is finished, then
/// runs those the answers allow. Operations submitted after that run at
/// once when allowed and are dropped otherwise.
class NetworkGate {
 public:
  using Operation = std::function<void()>;

  /// `answered`: the sheet was finished at an earlier launch; `choices` are
  /// the effective settings.
  NetworkGate(bool answered, ConsentChoices choices);

  /// Runs `run` now when the gate is open and `operation` is allowed;
  /// queues it while the sheet is open; drops it otherwise. Returns true
  /// when it ran.
  bool submit(NetworkOperation operation, Operation run);
  /// The sheet was answered or closed with `choices`: runs the queued
  /// operations they allow, in order, and drops the others.
  void sheet_finished(ConsentChoices choices);
  /// The settings changed later (Settings > Privacy & Updates).
  void set_choices(ConsentChoices choices) noexcept { choices_ = choices; }

  [[nodiscard]] bool open() const noexcept { return open_; }
  [[nodiscard]] std::size_t queued() const noexcept { return queue_.size(); }
  /// `operation` may make a request under `choices` (crash reports: not
  /// with `never`; `ask` sends only after the prompt's answer).
  [[nodiscard]] static bool allowed(NetworkOperation operation, const ConsentChoices& choices) noexcept;

 private:
  struct Queued {
    NetworkOperation operation;
    Operation run;
  };
  bool open_ = false;
  ConsentChoices choices_;
  std::vector<Queued> queue_;
};

}  // namespace hefesto::shell::operations
