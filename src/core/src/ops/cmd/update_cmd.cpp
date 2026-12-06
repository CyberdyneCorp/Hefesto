// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `updates` and `hefesto-cli --check-updates` (capability
// hefesto-product-operations "Desktop update channels", "Update manifest
// and verification"; openspec/changes/m13-operations design D9,
// Q-TAPEOUT-136..139):
//   updates check <manifest file>  verify <file> against <file>.sig with the
//                                  built-in key ring, evaluate it, never download
//   updates status                 channel, checks, feed and last accepted manifests
//   updates channel [stable|beta]  print or set the channel (user preferences)
// Checking the feed itself (`updates check` without a file) needs the NET
// transport (round 2): with an empty feed it reports OPS-NET-002, otherwise
// OPS-NOTIMPL-001. Nothing here opens a network connection. The command
// is `updates` because Magic's `update` abbreviates `updatedisplay`.
//
// Owner: UPDATE.

#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/app/settings_stack.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/ops/cmd/cli.hpp"
#include "hefesto/ops/cmd/commands.hpp"
#include "hefesto/ops/consent/codes.hpp"
#include "hefesto/ops/consent/consent.hpp"
#include "hefesto/ops/consent/keys.hpp"
#include "hefesto/ops/net/codes.hpp"
#include "hefesto/ops/net/endpoints.hpp"
#include "hefesto/ops/not_implemented.hpp"
#include "hefesto/ops/state.hpp"
#include "hefesto/ops/update/codes.hpp"
#include "hefesto/ops/update/manifest.hpp"
#include "hefesto/ops/update/policy.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/version.hpp"

namespace hefesto::ops::cmd {

namespace {

using Lines = std::vector<std::string>;

struct UpdateRun {
  int status = kCliOk;
  Lines lines;
  std::vector<diag::Diagnostic> diagnostics;
};

UpdateRun usage() {
  return {kCliUsage, {}, {diag::make(update::codes::kUsage, "usage: updates check [<manifest file>] | status | channel [stable|beta]")}};
}

UpdateRun failed(diag::Diagnostic error) {
  return {kCliFailure, {}, {std::move(error)}};
}

std::optional<std::string> read_optional(platform::FileSystem& fs, const platform::Path& path, std::size_t cap) {
  auto text = fs.read_at_most(path, cap);
  return text ? std::optional<std::string>{std::move(text).value()} : std::nullopt;
}

consent::Consent current_consent(platform::FileSystem& fs, const app::SettingsStack& settings,
                                 std::vector<diag::Diagnostic>& warnings) {
  const auto site_text = read_optional(fs, consent::default_site_file(), consent::kSiteFileLimit + 1);
  const auto site = consent::read_site_layer(site_text, warnings);
  return consent::resolve(settings, site, consent::FirstLaunchState{false, true}, &warnings);
}

update::UpdateState load_state(platform::FileSystem& fs, std::vector<diag::Diagnostic>& warnings) {
  return update::read_update_state(read_optional(fs, update_state_file(state_dir()), 64 * 1024 + 1), warnings);
}

update::InstalledState installed_state(consent::Channel channel, const update::UpdateState& state) {
  update::InstalledState installed;
  installed.version = std::string{version()};
#if defined(__APPLE__)
  installed.platform = update::Platform::macos;
  installed.kind = update::PackageKind::macos_zip;
#else
  installed.platform = update::Platform::linux_os;
  const char* appimage = std::getenv("APPIMAGE");
  installed.kind = appimage != nullptr && *appimage != '\0' ? update::PackageKind::appimage : update::PackageKind::deb;
#endif
  if (const SystemProbe* probe = system_probe()) {
    installed.arch = probe->arch();
    installed.os_version = probe->glibc_version().value_or(probe->os_version());
  }
  installed.channel = channel;
  const auto it = state.last_published.find(consent::channel_name(channel));
  if (it != state.last_published.end()) {
    installed.last_published = it->second;
  }
  return installed;
}

std::string offer_line(const update::Offer& offer) {
  return "update available: " + offer.version + " published " + offer.published + ", " +
         std::string{update::kind_name(offer.artifact.kind)} + " of " + std::to_string(offer.artifact.size) +
         " bytes; notes " + offer.notes_url + "; nothing downloaded";
}

/// Verifies, records and evaluates the manifest in `file`.
UpdateRun check_file(platform::FileSystem& fs, const app::SettingsStack& settings, const std::string& file) {
  UpdateRun run;
  const auto c = current_consent(fs, settings, run.diagnostics);
  const update::Limits limits;
  const auto manifest = fs.read_at_most(platform::Path{file}, limits.max_manifest_bytes + 1);
  const auto signature = fs.read_at_most(platform::Path{file + ".sig"}, limits.max_signature_bytes + 1);
  if (!manifest || !signature) {
    return failed(diag::make(update::codes::kUsage, "cannot read '" + file + "' and '" + file + ".sig'"));
  }
  const auto& bytes = manifest.value();
  auto read = update::verify_and_read(std::as_bytes(std::span{bytes.data(), bytes.size()}), signature.value(),
                                      update::builtin_key_ring(), limits);
  if (!read) {
    return failed(read.error());
  }
  auto state = load_state(fs, run.diagnostics);
  const auto offer = update::evaluate(read.value(), installed_state(c.channel, state));
  update::accept(state, read.value());
  (void)fs.create_directories(update_state_file(state_dir()).parent_path());
  (void)fs.write_atomic(update_state_file(state_dir()), update::update_state_text(state));
  if (!offer) {
    run.diagnostics.push_back(offer.error());
    run.status = offer.error().severity == diag::Severity::info ? kCliOk : kCliFailure;
    return run;
  }
  run.lines.push_back(offer_line(offer.value()));
  return run;
}

UpdateRun check(platform::FileSystem& fs, const app::SettingsStack& settings, std::span<const std::string> args) {
  if (args.size() > 1) {
    return usage();
  }
  if (args.size() == 1) {
    return check_file(fs, settings, args[0]);
  }
  if (net::effective_endpoint(settings, consent::kUpdateFeed).empty()) {
    return failed(diag::make(net::codes::kEndpointEmpty, "no update feed is configured; nothing is sent"));
  }
  return {kCliUsage, {}, {not_implemented("updates check of the feed")}};
}

UpdateRun status(platform::FileSystem& fs, const app::SettingsStack& settings) {
  UpdateRun run;
  const auto c = current_consent(fs, settings, run.diagnostics);
  const auto state = load_state(fs, run.diagnostics);
  const std::string feed = net::effective_endpoint(settings, consent::kUpdateFeed);
  run.lines.push_back("channel " + std::string{consent::channel_name(c.channel)} + " (" +
                      std::string{consent::source_name(c.source_of(consent::Key::update_channel))} + ")");
  run.lines.push_back(std::string{"checks "} + (c.update_checks ? "on" : "off") + " (" +
                      std::string{consent::source_name(c.source_of(consent::Key::update_check))} + ")");
  run.lines.push_back("feed " + (feed.empty() ? std::string{"none"} : feed));
  for (const std::string_view channel : {"stable", "beta"}) {
    const auto it = state.last_published.find(channel);
    run.lines.push_back("last accepted " + std::string{channel} + " " +
                        (it == state.last_published.end() ? std::string{"none"} : it->second));
  }
  return run;
}

UpdateRun channel(platform::FileSystem& fs, app::SettingsStack& settings, std::span<const std::string> args,
                  hefesto::cmd::Origin origin) {
  if (args.size() > 1 || (args.size() == 1 && !consent::parse_channel(args[0]))) {
    return usage();
  }
  if (args.size() == 1 && !user_origin(origin)) {
    return failed(diag::make(consent::codes::kNotUserOrigin,
                             "updates channel <name> changes operations consent and runs only from the user's own "
                             "action; nothing is saved"));
  }
  if (args.size() == 1) {
    settings.set(app::SettingLayer::user, consent::kUpdateChannel, args[0]);
    (void)fs.create_directories(state_dir());
    if (auto saved = app::save_preferences(fs, preferences_file(state_dir()), settings); !saved) {
      return failed(saved.error());
    }
  }
  UpdateRun run;
  const auto c = current_consent(fs, settings, run.diagnostics);
  run.lines.push_back(std::string{consent::channel_name(c.channel)});
  return run;
}

UpdateRun run_update(app::SettingsStack& settings, std::span<const std::string> args, hefesto::cmd::Origin origin) {
  if (args.empty()) {
    return usage();
  }
  platform::LocalFileSystem fs;
  const std::string& sub = args[0];
  const auto rest = args.subspan(1);
  if (sub == "check") {
    return check(fs, settings, rest);
  }
  if (sub == "status" && rest.empty()) {
    return status(fs, settings);
  }
  if (sub == "channel") {
    return channel(fs, settings, rest, origin);
  }
  return usage();
}

std::string joined(const Lines& lines) {
  std::string text;
  for (const auto& line : lines) {
    text += text.empty() ? "" : "\n";
    text += line;
  }
  return text;
}

/// The user layer from <app state>/preferences.json (the CLI has no session).
app::SettingsStack preferences_stack() {
  app::SettingsStack settings;
  platform::LocalFileSystem fs;
  (void)app::load_preferences(fs, preferences_file(state_dir()), settings);
  return settings;
}

}  // namespace

bool register_update_command(hefesto::cmd::CommandRegistry& registry) {
  hefesto::cmd::CommandSpec spec{
      "updates", "updates check [<manifest file>]|status|channel [stable|beta]",
      "Checks a signed update manifest without downloading anything, prints the update settings and the last "
      "accepted manifests, or reads and sets the update channel (capability hefesto-product-operations).",
      [](hefesto::cmd::CommandContext& context, const hefesto::cmd::Invocation& invocation) {
        auto editor = hefesto::cmd::require_editor(context);
        app::SettingsStack fallback = editor ? app::SettingsStack{} : preferences_stack();
        app::SettingsStack& settings = editor ? editor.value()->settings : fallback;
        UpdateRun run = run_update(settings, invocation.args, invocation.origin);
        for (std::size_t i = 0; run.status == kCliOk && i < run.diagnostics.size(); ++i) {
          context.sink().emit(run.diagnostics[i]);
        }
        if (run.status != kCliOk) {
          return hefesto::cmd::CommandResult::failure(std::move(run.diagnostics.back()));
        }
        return hefesto::cmd::CommandResult::success(joined(run.lines));
      }};
  return !registry.add(std::move(spec), hefesto::cmd::kScriptClient).has_value();
}

int run_check_updates_cli(std::span<const std::string> args, const CliIo& io) {
  app::SettingsStack settings = preferences_stack();
  std::vector<std::string> words{"check"};
  words.insert(words.end(), args.begin(), args.end());
  const UpdateRun run = run_update(settings, words, hefesto::cmd::Origin::cli);
  for (const auto& line : run.lines) {
    io.out(line);
  }
  for (const auto& d : run.diagnostics) {
    io.sink.emit(d);
  }
  return run.status;
}

}  // namespace hefesto::ops::cmd
