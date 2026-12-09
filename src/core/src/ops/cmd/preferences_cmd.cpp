// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `preferences` (capability hefesto-product-operations "Operations settings
// and consent"; openspec/changes/m13-operations design D5, Q-TAPEOUT-126,
// -127, -134): the command surface the desktop's first-launch sheet and
// Settings > Privacy & Updates issue.
//   preferences set <key> <value>    set an operations consent setting in the
//                                    user layer and save the preferences file
//   preferences firstlaunch done     record that the first-launch sheet was
//                                    answered or closed
//   preferences preview crash-report|telemetry|update-check
//                                    the exact bytes that category would send
// Only the four consent settings (privacy.crash-reports, privacy.telemetry,
// updates.check, updates.channel) can be set here; the site layer still
// restricts them when they are resolved. Nothing here opens a connection.
// `set` and `firstlaunch done` change consent, so they run only from the
// user's own action (origin gui or cli, user_origin()); a sourced script, a
// project or PDK startup file, a plugin or an agent gets OPS-CONSENT-006 and
// nothing is saved (Q-TAPEOUT-126, -127).
//
// Owner: CONSENT.

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/app/settings_stack.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/ops/cmd/commands.hpp"
#include "hefesto/ops/consent/codes.hpp"
#include "hefesto/ops/consent/consent.hpp"
#include "hefesto/ops/consent/keys.hpp"
#include "hefesto/ops/consent/preview.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "hefesto/ops/net/endpoints.hpp"
#include "hefesto/ops/state.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::cmd {

namespace {

using Result = hefesto::cmd::CommandResult;

constexpr std::string_view kUsage =
    "usage: preferences set <key> <value> | firstlaunch done | preview crash-report|telemetry|update-check";

Result usage() {
  return Result::failure(diag::make(consent::codes::kUsage, std::string{kUsage}));
}

bool settable(std::string_view key) noexcept {
  return key == consent::kCrashReports || key == consent::kTelemetry || key == consent::kUpdateCheck ||
         key == consent::kUpdateChannel;
}

bool valid_value(const consent::KeyInfo& info, std::string_view value) noexcept {
  for (const std::string_view allowed : info.values) {
    if (allowed == value) {
      return true;
    }
  }
  return false;
}

std::optional<std::string> read_optional(platform::FileSystem& fs, const platform::Path& path, std::size_t cap) {
  auto text = fs.read_at_most(path, cap);
  return text ? std::optional<std::string>{std::move(text).value()} : std::nullopt;
}

Result set_value(platform::FileSystem& fs, app::SettingsStack& settings, std::span<const std::string> args) {
  const consent::KeyInfo* info = args.size() == 2 ? consent::find_key(args[0]) : nullptr;
  if (info == nullptr || !settable(args[0]) || !valid_value(*info, args[1])) {
    return usage();
  }
  settings.set(app::SettingLayer::user, args[0], args[1]);
  (void)fs.create_directories(state_dir());
  if (auto saved = app::save_preferences(fs, preferences_file(state_dir()), settings); !saved) {
    return Result::failure(saved.error());
  }
  return Result::success(args[1]);
}

Result first_launch_done(platform::FileSystem& fs) {
  const platform::Path file = first_launch_file(state_dir());
  (void)fs.create_directories(file.parent_path());
  if (auto written = fs.write_atomic(file, consent::first_launch_text()); !written) {
    return Result::failure(written.error());
  }
  return Result::success(std::string{});
}

Result preview(platform::FileSystem& fs, const app::SettingsStack& settings, std::string_view category) {
  std::vector<diag::Diagnostic> warnings;
  const auto site_text = read_optional(fs, consent::default_site_file(), consent::kSiteFileLimit + 1);
  const consent::SiteLayer site = consent::read_site_layer(site_text, warnings);
  const consent::Consent resolved = consent::resolve(settings, site, consent::FirstLaunchState{true, false}, &warnings);
  consent::PreviewInputs inputs;
  inputs.build = crash::this_build();
  inputs.update_feed_url = net::effective_endpoint(settings, consent::kUpdateFeed);
  const consent::Preview bytes = consent::build_preview(resolved, inputs);
  if (category == "crash-report") {
    return Result::success(bytes.crash_report);
  }
  if (category == "telemetry") {
    return Result::success(bytes.telemetry_queue);
  }
  if (category == "update-check") {
    return Result::success(bytes.update_request);
  }
  return usage();
}

Result not_user_origin(std::string_view what) {
  return Result::failure(diag::make(consent::codes::kNotUserOrigin,
                                    std::string{what} + " changes operations consent and runs only from the user's own "
                                                        "action; nothing is saved"));
}

Result run_preferences(app::SettingsStack& settings, std::span<const std::string> args, hefesto::cmd::Origin origin) {
  if (args.empty()) {
    return usage();
  }
  platform::LocalFileSystem fs;
  const std::string& sub = args[0];
  const auto rest = args.subspan(1);
  if (sub == "set") {
    return user_origin(origin) ? set_value(fs, settings, rest) : not_user_origin("preferences set");
  }
  if (sub == "firstlaunch" && rest.size() == 1 && rest[0] == "done") {
    return user_origin(origin) ? first_launch_done(fs) : not_user_origin("preferences firstlaunch done");
  }
  if (sub == "preview" && rest.size() == 1) {
    return preview(fs, settings, rest[0]);
  }
  return usage();
}

}  // namespace

bool user_origin(hefesto::cmd::Origin origin) noexcept {
  return origin == hefesto::cmd::Origin::gui || origin == hefesto::cmd::Origin::cli;
}

bool register_preferences_command(hefesto::cmd::CommandRegistry& registry) {
  hefesto::cmd::CommandSpec spec{
      "preferences", "preferences set <key> <value>|firstlaunch done|preview crash-report|telemetry|update-check",
      "Sets an operations consent setting in the user preferences, records the answered first-launch sheet, or "
      "prints the exact bytes a category would send (capability hefesto-product-operations).",
      [](hefesto::cmd::CommandContext& context, const hefesto::cmd::Invocation& invocation) {
        auto editor = hefesto::cmd::require_editor(context);
        app::SettingsStack fallback;
        if (!editor) {
          platform::LocalFileSystem fs;
          (void)app::load_preferences(fs, preferences_file(state_dir()), fallback);
        }
        app::SettingsStack& settings = editor ? editor.value()->settings : fallback;
        return run_preferences(settings, invocation.args, invocation.origin);
      }};
  return !registry.add(std::move(spec), hefesto::cmd::kScriptClient).has_value();
}

}  // namespace hefesto::ops::cmd
