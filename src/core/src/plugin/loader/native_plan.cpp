// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Q-PLUGIN-10 dependency rule: which libraries to map, in which order
// (plan_native_load, plugin/loader/native_loader.hpp).
// Owner: LOADER (m13-plugins design D3, D7).

#include <algorithm>
#include <optional>
#include <set>
#include <span>
#include <utility>

#include "hefesto/plugin/loader/codes.hpp"
#include "hefesto/plugin/loader/native_loader.hpp"

namespace hefesto::plugin::loader {

namespace {

using platform::Path;

hefesto::diag::Diagnostic refused(std::string_view dependency, std::string_view library, std::string_view why) {
  return hefesto::diag::make(codes::kLoadDependencyRefused, "dependency `" + std::string{dependency} + "` of " +
                                                       Path{library}.filename().string() + " refused: " +
                                                       std::string{why});
}

bool plain_file_name(std::string_view name) {
  return !name.empty() && name.find('/') == std::string_view::npos && name != "." && name != "..";
}

// A run path the rule accepts: the library's own directory.
bool accepted_run_path(std::string_view rpath, BinaryFormat format) {
  if (format == BinaryFormat::elf) {
    return rpath == "$ORIGIN" || rpath == "${ORIGIN}" || rpath == "$ORIGIN/" || rpath == "${ORIGIN}/";
  }
  return rpath == "@loader_path" || rpath == "@loader_path/" || rpath == "@loader_path/.";
}

/// Walks the dependency graph of one plugin library depth-first.
class Planner {
 public:
  Planner(platform::FileSystem& files, Path bin_dir, std::string_view platform, const DependencyLimits& limits)
      : files_(files), bin_dir_(std::move(bin_dir)), platform_(platform), limits_(limits) {}

  std::optional<hefesto::diag::Diagnostic> visit(const Path& library) {
    if (!visited_.insert(library.string()).second) {
      return std::nullopt;  // already planned (or on the current path: a cycle maps once)
    }
    if (visited_.size() > kMaxLocalLibraries) {
      return hefesto::diag::make(codes::kLoadReaderCap,
                        "plugin maps more than " + std::to_string(kMaxLocalLibraries) + " libraries");
    }
    auto bytes = files_.read_at_most(library, limits_.max_header_bytes + 1);
    if (!bytes) {
      return bytes.error();
    }
    const auto& text = bytes.value();
    auto deps = dependencies(std::as_bytes(std::span{text.data(), text.size()}), limits_);
    if (!deps) {
      return deps.error();
    }
    if (auto error = check_run_paths(deps.value(), library)) {
      return error;
    }
    for (const auto& dep : deps.value().needed) {
      if (auto error = visit_dependency(dep, deps.value().format, library)) {
        return error;
      }
    }
    order_.push_back(library);
    return std::nullopt;
  }

  [[nodiscard]] std::vector<Path> take() { return std::move(order_); }

 private:
  std::optional<hefesto::diag::Diagnostic> check_run_paths(const DependencyList& deps, const Path& library) const {
    for (const auto& rpath : deps.run_paths) {
      if (!accepted_run_path(rpath, deps.format)) {
        return refused(rpath, library.string(), "run path other than the library's own directory");
      }
    }
    return std::nullopt;
  }

  // The local file a dependency names, when it is one: ELF a plain soname,
  // Mach-O @rpath/<name> or @loader_path/<name>.
  [[nodiscard]] std::optional<std::string_view> local_name(std::string_view dep, BinaryFormat format) const {
    if (format == BinaryFormat::elf) {
      return plain_file_name(dep) ? std::optional{dep} : std::nullopt;
    }
    for (const std::string_view head : {std::string_view{"@rpath/"}, std::string_view{"@loader_path/"}}) {
      if (dep.starts_with(head) && plain_file_name(dep.substr(head.size()))) {
        return dep.substr(head.size());
      }
    }
    return std::nullopt;
  }

  std::optional<hefesto::diag::Diagnostic> visit_dependency(std::string_view dep, BinaryFormat format, const Path& library) {
    if (dep.find("@executable_path") != std::string_view::npos) {
      return refused(dep, library.string(), "@executable_path references are not allowed");
    }
    if (const auto name = local_name(dep, format)) {
      const Path local = bin_dir_ / std::string{*name};
      if (files_.exists(local)) {
        return visit(local);
      }
    }
    if (is_system_library(dep, platform_)) {
      return std::nullopt;
    }
    return refused(dep, library.string(),
                   "not in the plugin's bin/" + std::string{platform_} + "/ and not a system library");
  }

  platform::FileSystem& files_;
  Path bin_dir_;
  std::string platform_;
  const DependencyLimits& limits_;
  std::set<std::string> visited_;
  std::vector<Path> order_;
};

}  // namespace

hefesto::diag::Outcome<std::vector<Path>> plan_native_load(platform::FileSystem& files, const Path& library,
                                                  std::string_view platform, const DependencyLimits& limits) {
  Planner planner(files, library.parent_path(), platform, limits);
  if (auto error = planner.visit(library)) {
    return std::move(*error);
  }
  return planner.take();
}

}  // namespace hefesto::plugin::loader
