// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `project new`: checks, planning and atomic creation (Q-TAPEOUT-147); see
// hefesto/ops/project/project.hpp.
//
// Owner: PROJECT.

#include "hefesto/ops/project/project.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <random>
#include <system_error>
#include <utility>

#include "hefesto/ops/project/codes.hpp"
#include "hefesto/ops/templates/instantiate.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace hefesto::ops::project {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t kMaxNameBytes = 64;
constexpr std::array<std::string_view, 5> kUnits = {"default", "internal", "lambda", "user", "microns"};

bool is_alpha(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

bool is_name_char(char c) {
  return is_alpha(c) || (c >= '0' && c <= '9') || c == '_';
}

/// The folder's last component, ignoring a trailing separator.
platform::Path normalized(const platform::Path& folder) {
  platform::Path out = folder.lexically_normal();
  if (!out.empty() && out.filename().empty()) {
    out = out.parent_path();
  }
  return out;
}

std::string random_hex() {
  std::random_device device;
  std::uniform_int_distribution<std::uint32_t> digits(0, 0xFFFFFFFFU);
  constexpr std::size_t kDigits = 8;
  constexpr std::string_view kHex = "0123456789abcdef";
  std::uint32_t value = digits(device);
  std::string out(kDigits, '0');
  for (auto it = out.rbegin(); it != out.rend(); ++it) {
    *it = kHex[value & 0xFU];
    value >>= 4U;
  }
  return out;
}

/// "Folder not empty": absent, or an empty folder that is not a symbolic link.
diag::Status check_folder(const platform::Path& folder) {
  std::error_code ec;
  const fs::file_status status = fs::symlink_status(folder, ec);
  if (status.type() == fs::file_type::not_found) {
    return diag::Done{};
  }
  const bool empty_dir = status.type() == fs::file_type::directory && fs::is_empty(folder, ec) && !ec;
  if (!empty_dir) {
    return diag::make(codes::kFolderNotEmpty, "project new: the folder " + folder.string() +
                                                  " exists and is not an empty folder; nothing was written");
  }
  return diag::Done{};
}

diag::Status check_parent(const platform::Path& parent) {
  std::error_code ec;
  if (fs::symlink_status(parent, ec).type() != fs::file_type::directory &&
      fs::status(parent, ec).type() != fs::file_type::directory) {
    return diag::make(codes::kParentMissing,
                      "project new: the parent folder " + parent.string() + " does not exist; nothing was written");
  }
  return diag::Done{};
}

bool matches_version(const InstalledPdk& pdk, const std::optional<std::string>& wanted) {
  constexpr std::size_t kMinPrefix = 7;
  return !wanted || pdk.version == *wanted || (wanted->size() >= kMinPrefix && pdk.version.starts_with(*wanted));
}

std::string install_hint(std::string_view variant, const std::optional<std::string>& version) {
  return "pdk install " + std::string{variant} + " " + version.value_or("latest");
}

/// The installed version the request names: the given version (full or a
/// unique prefix), else the enabled one, else the only one installed.
diag::Outcome<InstalledPdk> pick_version(std::vector<InstalledPdk> found, const std::string& variant,
                                         const std::optional<std::string>& version) {
  if (found.empty()) {
    return diag::make(codes::kPdkMissing, "project new: PDK " + variant + (version ? " version " + *version : "") +
                                              " is not installed; install it with `" + install_hint(variant, version) +
                                              "`");
  }
  if (!version && found.size() > 1) {
    const auto enabled = std::find_if(found.begin(), found.end(), [](const InstalledPdk& p) { return p.enabled; });
    if (enabled == found.end()) {
      return diag::make(codes::kPdkVersion, "project new: several versions of " + variant +
                                                " are installed and none is enabled; name one with -pdk " + variant +
                                                "@<version>");
    }
    return *enabled;
  }
  if (found.size() > 1) {
    return diag::make(codes::kPdkVersion,
                      "project new: version " + *version + " of " + variant + " is ambiguous; give more digits");
  }
  return found.front();
}

diag::Outcome<InstalledPdk> resolve_pdk(const NewProjectRequest& request, const PdkVersions& pdks) {
  auto variant = pdks.resolve_variant(request.pdk);
  if (!variant) {
    return variant.error();
  }
  auto installed = pdks.installed();
  if (!installed) {
    return installed.error();
  }
  std::vector<InstalledPdk> found;
  for (auto& pdk : installed.value()) {
    if (pdk.variant == variant.value() && matches_version(pdk, request.pdk_version)) {
      found.push_back(std::move(pdk));
    }
  }
  return pick_version(std::move(found), variant.value(), request.pdk_version);
}

diag::Status apply_setting(app::ProjectFile& project, const std::string& name, const std::string& value) {
  const auto names = settings::setting_names();
  if (std::find(names.begin(), names.end(), name) != names.end()) {
    if (auto ok = settings::set(project.settings, name, value); !ok) {
      return diag::make(codes::kSetting, "project new: setting " + name + ": " + ok.error().text);
    }
    return diag::Done{};
  }
  if (name == "units" && std::find(kUnits.begin(), kUnits.end(), value) == kUnits.end()) {
    return diag::make(codes::kSetting, "project new: units " + value +
                                           " is not one of default, internal, lambda, user, microns");
  }
  project.extra_settings[name] = value;
  return diag::Done{};
}

/// Template defaults first, then the request's choices.
diag::Status apply_settings(app::ProjectFile& project, const templates::Template& manifest,
                            const NewProjectRequest& request) {
  std::vector<std::pair<std::string, std::string>> chosen = manifest.settings;
  if (request.magic_compat) {
    chosen.emplace_back(std::string{settings::kMagicCompat}, *request.magic_compat ? "on" : "off");
  }
  if (request.units) {
    chosen.emplace_back("units", *request.units);
  }
  if (request.agent_provider != "none" && !request.agent_provider.empty()) {
    chosen.emplace_back("agent-provider", request.agent_provider);
  }
  for (const auto& [name, value] : chosen) {
    if (auto ok = apply_setting(project, name, value); !ok) {
      return ok;
    }
  }
  return diag::Done{};
}

/// Removes `folder` and everything below it (the temporary folder of a
/// failed creation). Best effort: a failure leaves less, never more.
void remove_tree(platform::FileSystem& fs, const platform::Path& folder) {
  std::error_code ec;
  if (fs::symlink_status(folder, ec).type() == fs::file_type::directory) {
    if (auto children = fs.list(folder)) {
      for (const auto& child : children.value()) {
        remove_tree(fs, child);
      }
    }
  }
  (void)fs.remove(folder);
}

struct Plan {
  std::vector<templates::PlannedFile> files;
  app::ProjectFile project;
  ProjectCreated created;
};

diag::Status write_plan(const Plan& plan, platform::FileSystem& fs, const platform::Path& staging) {
  if (auto ok = templates::write_files(plan.files, fs, staging); !ok) {
    return ok;
  }
  // A new project has no per-user workspace yet (Q-COLLAB-28): only
  // hefesto.project is written, and the front end opens the top cell it
  // gets in ProjectCreated::top_cell.
  app::ProjectFile shared = plan.project;
  shared.workspace = {};
  return app::save_project(fs, staging, shared);
}

diag::Outcome<ProjectCreated> commit(const Plan& plan, platform::FileSystem& fs, const CreateHooks& hooks) {
  const platform::Path& folder = plan.created.folder;
  const std::string suffix = hooks.random_suffix ? hooks.random_suffix() : random_hex();
  const platform::Path staging =
      folder.parent_path() / ("." + plan.created.name + ".hefesto-new-" + suffix);
  auto made = fs.create_directory_new(staging);
  if (!made || !made.value()) {
    return diag::make(codes::kWriteFailed, "project new: cannot create the temporary folder " + staging.string() +
                                               (made ? std::string{": it exists"} : ": " + made.error().text));
  }
  auto written = write_plan(plan, fs, staging);
  if (written) {
    written = fs.rename(staging, folder);
  }
  if (!written) {
    remove_tree(fs, staging);
    return diag::make(codes::kWriteFailed, "project new: " + written.error().code + " " + written.error().text +
                                               "; nothing was written to " + folder.string());
  }
  return plan.created;
}

diag::Outcome<Plan> make_plan(const NewProjectRequest& request, const templates::LoadedTemplate& loaded,
                              const InstalledPdk& pdk, const platform::Path& folder) {
  const std::string name = folder.filename().string();
  const templates::Substitution values{name, pdk.variant, pdk.version};
  auto files = templates::plan_files(loaded, values);
  if (!files) {
    return files.error();
  }
  auto project = project_file_for(loaded.manifest, request, pdk, name);
  if (!project) {
    return project.error();
  }
  Plan plan;
  plan.files = std::move(files).value();
  plan.project = std::move(project).value();
  plan.created = ProjectCreated{folder, name, templates::substitute(loaded.manifest.top_cell, values), pdk.variant,
                                pdk.version, {}};
  for (const auto& file : plan.files) {
    plan.created.files.push_back(file.dest);
  }
  plan.created.files.emplace_back(app::kProjectFileName);
  std::sort(plan.created.files.begin(), plan.created.files.end());
  return plan;
}

diag::Status check_request(const platform::Path& folder) {
  const std::string name = folder.filename().string();
  if (!valid_project_name(name)) {
    return diag::make(codes::kName, "project new: project name \"" + name +
                                        "\" must match [A-Za-z][A-Za-z0-9_]{0,63}; nothing was written");
  }
  if (auto ok = check_folder(folder); !ok) {
    return ok;
  }
  return check_parent(folder.parent_path().empty() ? platform::Path{"."} : folder.parent_path());
}

}  // namespace

bool valid_project_name(std::string_view name) noexcept {
  return !name.empty() && name.size() <= kMaxNameBytes && is_alpha(name.front()) &&
         std::all_of(name.begin(), name.end(), is_name_char);
}

diag::Outcome<app::ProjectFile> project_file_for(const templates::Template& manifest,
                                                 const NewProjectRequest& request, const InstalledPdk& pdk,
                                                 std::string_view name) {
  app::ProjectFile project;
  project.pdk = app::PdkPin{pdk.family, pdk.variant, pdk.version, pdk.libraries};
  if (auto ok = apply_settings(project, manifest, request); !ok) {
    return ok.error();
  }
  // The top layout cell opens with the project when the template has one.
  const templates::Substitution values{std::string{name}, pdk.variant, pdk.version};
  const std::string top = templates::substitute(manifest.top_cell, values) + ".mag";
  for (const auto& file : manifest.files) {
    if (templates::substitute(file.dest, values) == top) {
      project.workspace.open_documents.push_back(top);
    }
  }
  return project;
}

diag::Outcome<ProjectCreated> create(const NewProjectRequest& request, const templates::Registry& registry,
                                     const PdkVersions& pdks, platform::FileSystem& fs, const CreateHooks& hooks) {
  const platform::Path folder = normalized(request.folder);
  if (auto ok = check_request(folder); !ok) {
    return ok.error();
  }
  auto pdk = resolve_pdk(request, pdks);
  if (!pdk) {
    return pdk.error();
  }
  const auto* loaded = registry.find(request.template_id, pdk.value().variant);
  if (loaded == nullptr) {
    return diag::make(codes::kNoTemplate, "project new: no template " + request.template_id + " for " +
                                              pdk.value().variant + "; `project templates " + pdk.value().variant +
                                              "` lists them");
  }
  auto plan = make_plan(request, *loaded, pdk.value(), folder);
  if (!plan) {
    return plan.error();
  }
  return commit(plan.value(), fs, hooks);
}

}  // namespace hefesto::ops::project
