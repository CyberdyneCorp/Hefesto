// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --new-project` and the helpers the `project` command shares
// with it (Q-TAPEOUT-147; design D12); see hefesto/ops/cmd/project.hpp and
// ops/cmd/project_run.hpp.
//
// Owner: PROJECT.

#include <utility>

#include "hefesto/diag/codes.hpp"
#include "hefesto/ops/cmd/project.hpp"
#include "hefesto/ops/project/codes.hpp"
#include "hefesto/platform/session_log.hpp"
#include "ops/cmd/project_run.hpp"

namespace hefesto::ops::cmd {

namespace detail {

ProjectPdk::ProjectPdk(platform::FileSystem& fs, const ProjectHosts& hosts, const std::optional<platform::Path>& root)
    : host_(hosts.install_host ? hosts.install_host() : pdk::make_local_install_host()),
      fetcher_(pdk::make_unsupported_fetcher()),
      manager_(fs, *host_, *fetcher_, pdk::Catalog::builtin()) {
  manager_.set_root(manager_.resolve_root(root));
}

templates::Registry project_registry(const ProjectHosts& hosts) {
  auto registry = templates::Registry::builtin();
  if (const auto folder = user_templates_folder(hosts)) {
    registry.add_user_folder(*folder);
  }
  return registry;
}

void set_pdk(project::NewProjectRequest& request, std::string_view spec) {
  const auto at = spec.find('@');
  request.pdk = std::string{spec.substr(0, at)};
  if (at != std::string_view::npos) {
    request.pdk_version = std::string{spec.substr(at + 1)};
  }
}

diag::Outcome<project::ProjectCreated> create_project(const project::NewProjectRequest& request,
                                                      const std::optional<platform::Path>& root,
                                                      const ProjectHosts& hosts, platform::FileSystem& fs) {
  const ProjectPdk session{fs, hosts, root};
  const auto pdks = project::make_manager_pdks(session.manager());
  return project::create(request, project_registry(hosts), *pdks, fs);
}

diag::Diagnostic created_note(const project::NewProjectRequest& request, const project::ProjectCreated& created) {
  return diag::make(project::codes::kCreated, "project new: created " + created.folder.string() + " from template " +
                                                  request.template_id + " for " + created.pdk_variant + "@" +
                                                  created.pdk_version);
}

}  // namespace detail

int run_new_project_cli(const CliNewProjectOptions& options, const CliIo& io, const ProjectHosts& hosts) {
  if (!options.template_id || !options.pdk || options.folder.empty()) {
    io.sink.emit(diag::make(diag::codes::kCmdUsage,
                            "hefesto-cli --new-project <folder> --template <id> --pdk <name>[@<version>]"));
    return kCliUsage;
  }
  project::NewProjectRequest request;
  request.template_id = *options.template_id;
  detail::set_pdk(request, *options.pdk);
  request.folder = platform::Path{options.folder};
  platform::LocalFileSystem fs;
  auto created = detail::create_project(request, options.pdk_root, hosts, fs);
  if (!created) {
    io.sink.emit(created.error());
    return kCliUsage;
  }
  io.sink.emit(detail::created_note(request, created.value()));
  io.out(created.value().folder.string());
  return kCliOk;
}

}  // namespace hefesto::ops::cmd
