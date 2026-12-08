// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the `project` command and `hefesto-cli --new-project` share: the PDK
// manager of one run and the creation with the session's hosts (private to
// ops/cmd; hefesto/ops/cmd/project.hpp is the public side).
//
// Owner: PROJECT.

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/ops/cmd/project.hpp"
#include "hefesto/ops/project/project.hpp"
#include "hefesto/ops/templates/registry.hpp"
#include "hefesto/pdk/manager.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::cmd::detail {

/// The PDK manager of one run, over `root` (else PDK_ROOT, else ~/.ciel).
/// It never downloads: only the installed versions are read.
class ProjectPdk {
 public:
  ProjectPdk(platform::FileSystem& fs, const ProjectHosts& hosts, const std::optional<platform::Path>& root);

  [[nodiscard]] const pdk::PdkManager& manager() const noexcept { return manager_; }

 private:
  std::unique_ptr<pdk::InstallHost> host_;
  std::unique_ptr<pdk::Fetcher> fetcher_;
  pdk::PdkManager manager_;
};

/// The built-in templates plus the user folder of `hosts`.
[[nodiscard]] templates::Registry project_registry(const ProjectHosts& hosts);

/// `<name>[@<version>]` into the request's pdk and pdk_version.
void set_pdk(project::NewProjectRequest& request, std::string_view spec);

/// project::create with the hosts' registry and PDK manager.
[[nodiscard]] diag::Outcome<project::ProjectCreated> create_project(const project::NewProjectRequest& request,
                                                                    const std::optional<platform::Path>& root,
                                                                    const ProjectHosts& hosts,
                                                                    platform::FileSystem& fs);

/// The OPS-PROJECT-009 note of a created project.
[[nodiscard]] diag::Diagnostic created_note(const project::NewProjectRequest& request,
                                            const project::ProjectCreated& created);

}  // namespace hefesto::ops::cmd::detail
