// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The m13-operations round-1 desktop screens (ops_desktop_screens.hpp).
// Owner: SHELL.

#include "ops_desktop_screens.hpp"

#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/ops/consent/consent.hpp"
#include "hefesto/ops/ports.hpp"
#include "hefesto/ops/state.hpp"
#include "onboarding_menu.hpp"

namespace hefesto::shell::operations {

namespace {

OpsStartupState read_state(const ReadOpsState& read) { return read ? read() : OpsStartupState{}; }

// The site and first-launch files are small; a longer file is passed on
// truncated past the limit, which the core readers refuse as malformed.
constexpr std::size_t kStateFileLimit = 64 * 1024;

std::optional<std::string> read_small_file(const platform::Path& path) {
  std::ifstream in(path.string(), std::ios::binary);
  if (!in) return std::nullopt;
  std::string text(kStateFileLimit + 1, '\0');
  in.read(text.data(), static_cast<std::streamsize>(text.size()));
  text.resize(static_cast<std::size_t>(in.gcount()));
  return text;
}

SettingSource source_of(ops::consent::Source source) noexcept {
  switch (source) {
    case ops::consent::Source::user:
      return SettingSource::user;
    case ops::consent::Source::administrator:
      return SettingSource::administrator;
    case ops::consent::Source::builtin_default:
      break;
  }
  return SettingSource::builtin;
}

}  // namespace

OpsStartupState read_core_ops_state(const editor::EditorState& editor) {
  namespace consent = ops::consent;
  std::vector<diag::Diagnostic> warnings;
  const std::optional<std::string> site_text = read_small_file(consent::default_site_file());
  const std::optional<std::string> first_text = read_small_file(ops::first_launch_file(ops::state_dir()));
  const consent::SiteLayer site = consent::read_site_layer(site_text, warnings);
  const consent::FirstLaunchState first = consent::read_first_launch(first_text, warnings);
  const consent::Consent resolved = consent::resolve(editor.settings, site, first, &warnings);
  OpsStartupState state;
  state.first_launch_answered = resolved.first_launch_answered;
  state.privacy.choices.crash = static_cast<CrashChoice>(resolved.crash);
  state.privacy.choices.telemetry = resolved.telemetry;
  state.privacy.choices.update_checks = resolved.update_checks;
  state.privacy.crash_source = source_of(resolved.source_of(consent::Key::crash_reports));
  state.privacy.telemetry_source = source_of(resolved.source_of(consent::Key::telemetry));
  state.privacy.update_checks_source = source_of(resolved.source_of(consent::Key::update_check));
  return state;
}

OpsDesktopScreens::OpsDesktopScreens(ScreenContext& ctx, RunLine run, ReadOpsState read,
                                     onboarding::ListTemplates templates)
    : run_(std::move(run)),
      read_(read ? std::move(read) : ReadOpsState{[&ctx] { return read_core_ops_state(ctx.editor()); }}),
      gate_(read_state(read_).first_launch_answered, read_state(read_).privacy.choices),
      preview_(ctx, run_),
      privacy_(ctx, run_, [this] { return read_state(read_).privacy; }, preview_),
      first_launch_(
          ctx, run_, [this](const ConsentChoices& choices) { gate_.sheet_finished(choices); },
          [this] { preview_.open(PreviewCategory::crash_report); }),
      wizard_(ctx, run_, std::move(templates)) {
  // The window, and so the Vulkan device with its ICD and GPU driver, exists
  // now: name their frames in a crash report (they were not loaded when the
  // crash handler took the module table at startup).
  ops::refresh_crash_modules();
}

void OpsDesktopScreens::start() {
  const OpsStartupState state = read_state(read_);
  first_launch_.show(FirstLaunchModel(state.first_launch_answered));
}

void OpsDesktopScreens::sync() {
  first_launch_.sync();
  privacy_.sync();
  preview_.sync();
  wizard_.sync();
}

bool OpsDesktopScreens::choose(std::string_view script) {
  if (script == onboarding::kNewProjectScript) {
    wizard_.open();
    return true;
  }
  if (script == kPrivacySettingsScript) {
    privacy_.open();
    return true;
  }
  return false;
}

}  // namespace hefesto::shell::operations
