// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// New-project creation (capability hefesto-onboarding-and-help, "New-project
// command and atomic creation", "New-project wizard"; Q-TAPEOUT-147; design
// D12). The wizard and the scripts share it through the command
//
//   project new -template <id> -pdk <name>[@<version>] [-units <units>] [-magic-compat on|off] <folder>
//
// and `hefesto-cli --new-project <folder> --template <id> --pdk <name>[@<version>]`.
//
// create() checks the name and the folder, resolves the template and the
// installed PDK version, plans every file in memory, writes them into a
// temporary sibling folder `<parent>/.<name>.hefesto-new-<random>`, writes
// `hefesto.project` through app/project_file and renames the folder into
// place. Any failure removes the temporary folder, so nothing partial is
// left. The output is deterministic: the same request on the same template
// and PDK version gives byte-identical folders on every platform.
//
// Owner: PROJECT.

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/app/project_file.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/ops/templates/registry.hpp"
#include "hefesto/pdk/manager.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::project {

struct NewProjectRequest {
  std::string template_id;
  std::string pdk;                          // variant or family name ("sky130A", "sky130")
  std::optional<std::string> pdk_version;   // full hash or a unique prefix of at least 7 digits; none = enabled, else newest
  platform::Path folder;                    // the project folder; its last component is the project name
  std::optional<std::string> units;         // the `units` setting (default, internal, lambda, user, microns)
  std::optional<bool> magic_compat;         // none = the template's default, else ON
  std::string agent_provider = "none";      // the wizard's Settings step; "none" writes nothing

  friend bool operator==(const NewProjectRequest&, const NewProjectRequest&) = default;
};

struct ProjectCreated {
  platform::Path folder;
  std::string name;
  std::string top_cell;
  std::string pdk_variant;
  std::string pdk_version;               // full hash
  std::vector<std::string> files;        // relative paths written, sorted, hefesto.project included

  friend bool operator==(const ProjectCreated&, const ProjectCreated&) = default;
};

/// One installed PDK version, as the PDK manager reports it.
struct InstalledPdk {
  std::string family;
  std::string variant;
  std::string version;                   // full 40-hex hash
  std::vector<std::string> libraries;    // libs.ref/* of the variant, sorted
  bool enabled = false;
};

/// The PDK side of create(): the catalog's family of a variant or family
/// name, and the installed versions. The production one wraps
/// pdk::PdkManager (make_manager_pdks); tests script it.
class PdkVersions {
 public:
  PdkVersions() = default;
  PdkVersions(const PdkVersions&) = delete;
  PdkVersions& operator=(const PdkVersions&) = delete;
  virtual ~PdkVersions() = default;

  /// The variant a name selects (a family name selects its default
  /// variant); the catalog's PDK- error naming the name otherwise.
  [[nodiscard]] virtual diag::Outcome<std::string> resolve_variant(std::string_view name) const = 0;
  [[nodiscard]] virtual diag::Outcome<std::vector<InstalledPdk>> installed() const = 0;
};

/// PdkVersions over the PDK manager's installs (pdk::PdkManager::installed)
/// and its catalog. `manager` must outlive the result.
[[nodiscard]] std::unique_ptr<PdkVersions> make_manager_pdks(const pdk::PdkManager& manager);

/// The hooks of one creation: the random suffix of the temporary folder
/// (tests fix it).
struct CreateHooks {
  std::function<std::string()> random_suffix;  // empty: 8 hex digits from std::random_device
};

/// The project name rule: `[A-Za-z][A-Za-z0-9_]{0,63}`.
[[nodiscard]] bool valid_project_name(std::string_view name) noexcept;

/// The command line the wizard issues for `request` (and Review shows):
/// `project new -template <id> -pdk <pdk>[@<version>] [-units <u>]
/// [-magic-compat on|off] [-agent <provider>] <folder>`, each word
/// Tcl-quoted when needed; `-agent` only for a provider other than "none".
[[nodiscard]] std::string command_line(const NewProjectRequest& request);

/// An agent provider name `project new -agent` accepts: [a-z][a-z0-9-]{0,31}.
[[nodiscard]] bool valid_agent_provider(std::string_view name) noexcept;

/// The `hefesto.project` contents create() writes for project `name` (no
/// file system access): the PDK pin, the template's setting defaults, then
/// the request's units, magic-compat and agent provider, and the top layout
/// cell as the open document of the workspace (create() writes no workspace
/// file: a new project has no per-user state; Q-COLLAB-28). OPS-PROJECT-007
/// for a bad setting value.
[[nodiscard]] diag::Outcome<app::ProjectFile> project_file_for(const templates::Template& manifest,
                                                               const NewProjectRequest& request,
                                                               const InstalledPdk& pdk, std::string_view name);

[[nodiscard]] diag::Outcome<ProjectCreated> create(const NewProjectRequest& request,
                                                   const templates::Registry& registry, const PdkVersions& pdks,
                                                   platform::FileSystem& fs, const CreateHooks& hooks = {});

}  // namespace hefesto::ops::project
