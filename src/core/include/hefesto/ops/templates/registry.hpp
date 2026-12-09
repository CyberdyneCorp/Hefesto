// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading templates and the template registry (capability
// hefesto-onboarding-and-help, "Template format and limits", "Templates and
// example designs"; Q-TAPEOUT-148, -149; design D12).
//
// Built-in templates are embedded in the core at build time from
// assets/templates/<pdk>/<id>/ (every platform, iPadOS included, has them
// without an install path). User templates are read from
// `<user config>/templates/<id>/`. Both go through the same checks; a user
// template that fails one is refused, reported (Registry::refused) and never
// offered. A user template whose id a built-in template already uses for one
// of its PDK variants is refused too (OPS-TEMPLATE-011): built-in ids keep
// their meaning in scripts.
//
// Owner: PROJECT.

#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/ops/templates/template.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::templates {

/// Where a template's files are read from.
class TemplateTree {
 public:
  TemplateTree() = default;
  TemplateTree(const TemplateTree&) = delete;
  TemplateTree& operator=(const TemplateTree&) = delete;
  virtual ~TemplateTree() = default;

  /// Size of the file at `relative` (a path that passed
  /// check_relative_path). A disk tree checks every component with lstat:
  /// OPS-TEMPLATE-006 for a symbolic link, OPS-TEMPLATE-009 when the file
  /// is missing or not a regular file.
  [[nodiscard]] virtual diag::Outcome<std::uint64_t> size(std::string_view relative) const = 0;
  /// The file's bytes, at most `max_bytes` of them (the size checked before).
  [[nodiscard]] virtual diag::Outcome<std::string> read(std::string_view relative, std::uint64_t max_bytes) const = 0;
  /// "built-in sky130A/analog-block" or the folder path.
  [[nodiscard]] virtual std::string location() const = 0;
};

/// One embedded file of a built-in template (generated from assets/templates/).
struct EmbeddedFile {
  std::string_view folder;    // "<pdk>/<id>", e.g. "sky130A/analog-block"
  std::string_view relative;  // e.g. "template.json"
  std::string_view bytes;
};

/// The built-in files, in folder then path order.
[[nodiscard]] std::span<const EmbeddedFile> builtin_files() noexcept;

/// A template whose manifest and file list passed every check.
struct LoadedTemplate {
  Template manifest;
  std::shared_ptr<const TemplateTree> tree;
  bool builtin = false;

  [[nodiscard]] std::string location() const { return tree ? tree->location() : std::string{}; }
};

/// Reads and checks a template from `tree`: the manifest (size, depth,
/// members, file count, path rules), then every listed file's size and
/// type, and the total size, in that order. Nothing but sizes is read
/// besides `template.json`.
[[nodiscard]] diag::Outcome<LoadedTemplate> load_template(std::shared_ptr<const TemplateTree> tree,
                                                          const TemplateLimits& limits, bool builtin = false);

/// load_template on a folder on disk (lstat on every component of every
/// path below `folder`, and on `folder` itself).
[[nodiscard]] diag::Outcome<LoadedTemplate> read_template(const platform::Path& folder,
                                                          const TemplateLimits& limits = {});

/// A user template that was refused, with the reason.
struct RefusedTemplate {
  std::string location;
  diag::Diagnostic reason;
};

class Registry {
 public:
  /// The embedded built-in templates. A built-in template that fails a
  /// check is a build error caught by the unit tests; at run time it is
  /// listed in refused() like a user template.
  [[nodiscard]] static Registry builtin(const TemplateLimits& limits = {});

  /// Adds the templates of `folder` (each direct subfolder is one
  /// template; a missing folder adds nothing). Refused ones go to refused().
  void add_user_folder(const platform::Path& folder, const TemplateLimits& limits = {});
  /// Adds one checked template; OPS-TEMPLATE-011 when its id is taken for one of its variants.
  [[nodiscard]] diag::Status add(LoadedTemplate loaded);

  /// The templates that serve `variant`, built-in first, then by id.
  [[nodiscard]] std::vector<const LoadedTemplate*> list(std::string_view variant) const;
  /// The template `id` for `variant`; nullptr when there is none.
  [[nodiscard]] const LoadedTemplate* find(std::string_view id, std::string_view variant) const;
  [[nodiscard]] const std::vector<LoadedTemplate>& all() const noexcept { return templates_; }
  [[nodiscard]] const std::vector<RefusedTemplate>& refused() const noexcept { return refused_; }
  /// One OPS-TEMPLATE-010 warning per refused template, naming its reason.
  [[nodiscard]] std::vector<diag::Diagnostic> refusal_warnings() const;

 private:
  std::vector<LoadedTemplate> templates_;
  std::vector<RefusedTemplate> refused_;
};

}  // namespace hefesto::ops::templates
