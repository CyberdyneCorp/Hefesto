// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Project templates (capability hefesto-onboarding-and-help "Template
// format and limits", "Templates and example designs"; openspec/changes/
// m13-operations design D12, Q-TAPEOUT-148, -149). Area contract; the
// PROJECT workstream implements it (round 1).
//
// Owner: PROJECT (skeleton by SCAFFOLD).

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::templates {

/// Limits of a template (Q-TAPEOUT-148).
struct TemplateLimits {
  std::size_t max_json_bytes = 64 * 1024;
  std::size_t max_depth = 16;
  std::size_t max_files = 256;
  std::size_t max_total_bytes = 16 * 1024 * 1024;
};

struct TemplateFile {
  std::string source;  // relative to the template folder
  std::string dest;    // relative to the project folder, with placeholders
};

struct Template {
  std::string id;
  std::string kind;  // empty-layout, analog-block, std-cell, shuttle
  std::string pdk;
  std::string title;
  platform::Path root;
  std::vector<TemplateFile> files;
};

/// Placeholder values: {name}, {pdk}, {pdk_version}.
struct Substitutions {
  std::string name;
  std::string pdk;
  std::string pdk_version;
};

[[nodiscard]] diag::Outcome<Template> read_template(const platform::Path& folder, const TemplateLimits& limits = {});

/// The built-in templates plus a user folder; refused templates are not offered.
class Registry {
 public:
  [[nodiscard]] static Registry builtin();
  [[nodiscard]] std::vector<const Template*> list(std::string_view pdk) const;
  [[nodiscard]] const Template* find(std::string_view id) const;

 private:
  std::vector<Template> templates_;
};

[[nodiscard]] diag::Status instantiate(const Template& tmpl, const Substitutions& values, const platform::Path& target,
                                       platform::FileSystem& fs);

}  // namespace hefesto::ops::templates
