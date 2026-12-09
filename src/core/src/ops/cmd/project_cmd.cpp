// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `project` command (capability hefesto-onboarding-and-help,
// "New-project command and atomic creation", "Template format and limits";
// Q-TAPEOUT-147, -148; design D12); see hefesto/ops/cmd/project.hpp.
// `project new` returns the created folder; `project templates [<pdk>]`
// returns `<pdk>/<id>` for every offered template and reports each refused
// user template as an OPS-TEMPLATE-010 warning.
//
// Owner: PROJECT.

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/ops/cmd/project.hpp"
#include "hefesto/ops/project/codes.hpp"
#include "hefesto/platform/session_log.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "ops/cmd/project_run.hpp"

namespace hefesto::ops::cmd {

namespace {

using hefesto::cmd::CommandResult;

constexpr std::string_view kNewUsage =
    "project new -template <id> -pdk <name>[@<version>] [-units <units>] [-magic-compat on|off] [-agent <provider>] "
    "<folder>";
constexpr std::string_view kTemplatesUsage = "project templates [<pdk>]";

/// Options and positionals of one `project` invocation.
struct Words {
  std::map<std::string, std::string, std::less<>> options;
  std::vector<std::string> positional;
};

diag::Diagnostic usage(std::string text) {
  return diag::make(diag::codes::kCmdUsage, "project: " + std::move(text) + "; usage: " + std::string{kNewUsage} +
                                                " | " + std::string{kTemplatesUsage});
}

bool is_option(std::string_view word) {
  static constexpr std::string_view kOptions[] = {"-template", "-pdk", "-units", "-magic-compat", "-agent"};
  return std::find(std::begin(kOptions), std::end(kOptions), word) != std::end(kOptions);
}

diag::Outcome<Words> split(const std::vector<std::string>& args) {
  Words out;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string& word = args[i];
    if (!is_option(word)) {
      if (word.size() > 1 && word.front() == '-') {
        return usage("unknown option " + word);
      }
      out.positional.push_back(word);
    } else if (i + 1 < args.size()) {
      out.options[word] = args[++i];
    } else {
      return usage("option " + word + " needs a value");
    }
  }
  return out;
}

std::optional<std::string> option(const Words& words, std::string_view name) {
  const auto it = words.options.find(name);
  return it == words.options.end() ? std::nullopt : std::optional{it->second};
}

diag::Outcome<project::NewProjectRequest> new_request(const Words& words) {
  const auto tpl = option(words, "-template");
  const auto pdk = option(words, "-pdk");
  if (!tpl || !pdk || words.positional.size() != 2) {
    return usage("new needs -template, -pdk and one folder");
  }
  project::NewProjectRequest request;
  request.template_id = *tpl;
  detail::set_pdk(request, *pdk);
  request.folder = platform::Path{words.positional[1]};
  request.units = option(words, "-units");
  if (const auto compat = option(words, "-magic-compat")) {
    const auto value = settings::parse_bool(*compat);
    if (!value) {
      return diag::make(project::codes::kSetting, "project new: -magic-compat " + *compat + " is not on or off");
    }
    request.magic_compat = *value;
  }
  if (const auto agent = option(words, "-agent")) {
    if (!project::valid_agent_provider(*agent)) {
      return diag::make(project::codes::kSetting,
                        "project new: -agent " + *agent + " is not a provider name ([a-z][a-z0-9-]{0,31})");
    }
    request.agent_provider = *agent;
  }
  return request;
}

/// The session's `pdk-root` setting, when set.
std::optional<platform::Path> chosen_root(const hefesto::cmd::CommandContext& ctx) {
  if (const auto* editor = ctx.editor()) {
    if (const auto chosen = editor->settings.effective(app::kPdkRoot); chosen && !chosen->value.empty()) {
      return platform::Path{chosen->value};
    }
  }
  return std::nullopt;
}

CommandResult run_new(hefesto::cmd::CommandContext& ctx, const ProjectHosts& hosts, const Words& words) {
  auto request = new_request(words);
  if (!request) {
    return CommandResult::failure(request.error());
  }
  auto created = detail::create_project(request.value(), chosen_root(ctx), hosts, ctx.services().files);
  if (!created) {
    return CommandResult::failure(created.error());
  }
  ctx.emit(detail::created_note(request.value(), created.value()));
  return CommandResult::success(created.value().folder.string());
}

CommandResult run_templates(hefesto::cmd::CommandContext& ctx, const ProjectHosts& hosts, const Words& words) {
  if (words.positional.size() > 2) {
    return CommandResult::failure(usage("templates takes at most one PDK"));
  }
  const auto registry = detail::project_registry(hosts);
  for (const auto& warning : registry.refusal_warnings()) {
    ctx.emit(warning);
  }
  std::vector<std::string> ids;
  for (const auto& loaded : registry.all()) {
    for (const auto& variant : loaded.manifest.pdk_variants) {
      if (words.positional.size() < 2 || words.positional[1] == variant) {
        ids.push_back(variant + "/" + loaded.manifest.id);
      }
    }
  }
  std::sort(ids.begin(), ids.end());
  hefesto::cmd::Value::List out(ids.begin(), ids.end());
  return CommandResult::success(hefesto::cmd::Value{std::move(out)});
}

CommandResult run_project(hefesto::cmd::CommandContext& ctx, const ProjectHosts& hosts,
                          const std::vector<std::string>& args) {
  auto words = split(args);
  if (!words) {
    return CommandResult::failure(words.error());
  }
  const auto& positional = words.value().positional;
  const std::string sub = positional.empty() ? std::string{} : positional.front();
  if (sub == "new") {
    return run_new(ctx, hosts, words.value());
  }
  if (sub == "templates") {
    return run_templates(ctx, hosts, words.value());
  }
  return CommandResult::failure(usage(sub.empty() ? "missing subcommand" : "unknown subcommand " + sub));
}

}  // namespace

std::optional<platform::Path> user_templates_folder(const ProjectHosts& hosts) {
  if (hosts.user_templates) {
    return hosts.user_templates();
  }
  return platform::default_storage_dir() / "templates";
}

bool register_project_command(hefesto::cmd::CommandRegistry& registry, ProjectHosts hosts) {
  hefesto::cmd::CommandSpec spec{
      "project", std::string{kNewUsage} + " | " + std::string{kTemplatesUsage},
      "Creates a project from a template in a new or empty folder, atomically, with the PDK version pinned "
      "(project new), or lists the templates offered for a PDK (project templates); capability "
      "hefesto-onboarding-and-help.",
      [hosts = std::move(hosts)](hefesto::cmd::CommandContext& ctx, const hefesto::cmd::Invocation& invocation) {
        return run_project(ctx, hosts, invocation.args);
      }};
  return !registry.add(std::move(spec), hefesto::cmd::kScriptClient).has_value();
}

}  // namespace hefesto::ops::cmd
