// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The first-launch sheet's model and the network gate
// (ops_first_launch_model.hpp). Owner: SHELL.

#include "ops_first_launch_model.hpp"

#include <utility>

namespace hefesto::shell::operations {

namespace {

constexpr std::string_view kIntro =
    "Choose what Hefesto may send. You can change this at any time in Settings > Privacy & Updates. "
    "Nothing is sent until you choose or close this sheet.";

// The data categories of each choice (Q-TAPEOUT-128, -133, -136; board pin 1).
constexpr std::string_view kCrashSends =
    "Sends: app version and commit, OS and GPU, the process, the signal, stack frames as module and offset "
    "(symbols only for Hefesto), the last 32 diagnostic codes. Never your designs, names or paths.";
constexpr std::string_view kTelemetrySends =
    "Sends once a day: counts of built-in commands and dialogs used, and performance histograms. Your own "
    "procedures count as \"user-defined\". No install id.";
constexpr std::string_view kUpdateSends =
    "Asks the update server once a day for the signed list of releases on your channel. Nothing is downloaded "
    "until you confirm.";

std::string on_off(bool on) { return on ? "on" : "off"; }

}  // namespace

std::string_view crash_choice_value(CrashChoice choice) noexcept {
  switch (choice) {
    case CrashChoice::always:
      return "always";
    case CrashChoice::never:
      return "never";
    case CrashChoice::ask:
      break;
  }
  return "ask";
}

std::string set_crash_line(CrashChoice choice) {
  return "preferences set privacy.crash-reports " + std::string{crash_choice_value(choice)};
}

std::string set_telemetry_line(bool on) { return "preferences set privacy.telemetry " + on_off(on); }

std::string set_update_checks_line(bool on) { return "preferences set updates.check " + on_off(on); }

FirstLaunchModel::FirstLaunchModel(bool answered) noexcept : open_(!answered) {}

FirstLaunchView FirstLaunchModel::view() const {
  FirstLaunchView view;
  view.intro = std::string{kIntro};
  view.categories = {ConsentCategory{"Crash reports", std::string{kCrashSends}},
                     ConsentCategory{"Usage statistics", std::string{kTelemetrySends}},
                     ConsentCategory{"Check for updates", std::string{kUpdateSends}}};
  view.crash = static_cast<int>(choices_.crash);
  view.telemetry = choices_.telemetry;
  view.update_checks = choices_.update_checks;
  view.defaults_line = "Defaults: " + std::string{kCrashChoiceLabels[static_cast<std::size_t>(kDefaultChoices.crash)]} +
                       " · " + (kDefaultChoices.telemetry ? "On" : "Off") + " · " +
                       (kDefaultChoices.update_checks ? "On" : "Off");
  view.open = open_;
  return view;
}

void FirstLaunchModel::set_crash(CrashChoice choice) noexcept { choices_.crash = choice; }

void FirstLaunchModel::set_telemetry(bool on) noexcept { choices_.telemetry = on; }

void FirstLaunchModel::set_update_checks(bool on) noexcept { choices_.update_checks = on; }

std::vector<std::string> FirstLaunchModel::accept() {
  if (!open_) return {};
  open_ = false;
  return {set_crash_line(choices_.crash), set_telemetry_line(choices_.telemetry),
          set_update_checks_line(choices_.update_checks), std::string{kFirstLaunchDoneLine}};
}

std::vector<std::string> FirstLaunchModel::close() {
  if (!open_) return {};
  open_ = false;
  choices_ = kDefaultChoices;
  return {std::string{kFirstLaunchDoneLine}};
}

NetworkGate::NetworkGate(bool answered, ConsentChoices choices) : open_(answered), choices_(choices) {}

bool NetworkGate::allowed(NetworkOperation operation, const ConsentChoices& choices) noexcept {
  switch (operation) {
    case NetworkOperation::update_check:
      return choices.update_checks;
    case NetworkOperation::telemetry:
      return choices.telemetry;
    case NetworkOperation::crash_report:
      break;
  }
  return choices.crash != CrashChoice::never;
}

bool NetworkGate::submit(NetworkOperation operation, Operation run) {
  if (!open_) {
    queue_.push_back(Queued{operation, std::move(run)});
    return false;
  }
  if (!allowed(operation, choices_) || !run) return false;
  run();
  return true;
}

void NetworkGate::sheet_finished(ConsentChoices choices) {
  if (open_) return;
  open_ = true;
  choices_ = choices;
  std::vector<Queued> queued = std::move(queue_);
  queue_.clear();
  for (Queued& item : queued) {
    if (allowed(item.operation, choices_) && item.run) item.run();
  }
}

}  // namespace hefesto::shell::operations
