// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Project templates (capability hefesto-onboarding-and-help, requirements
// "Template format and limits" and "Templates and example designs";
// Q-TAPEOUT-148, -149; openspec/changes/m13-operations design D12).
//
// A template is a folder holding `template.json` and the files it lists.
// Format `hefesto-template/1`:
//
//   {
//     "format": "hefesto-template/1",
//     "id": "analog-block",                       // [A-Za-z0-9][A-Za-z0-9._-]{0,63}
//     "title": "Analog block",
//     "description": "...",
//     "kind": "empty-layout" | "analog-block" | "std-cell" | "shuttle",
//     "pdk": {"family": "sky130", "variants": ["sky130A"]},
//     "top_cell": "{name}",
//     "files": [{"source": "top.mag", "dest": "{name}.mag", "substitute": false}, ...],
//     "settings": {"magic-compat": "on"},         // optional: project setting defaults
//     "shuttle_program": "tinytapeout-sky130"     // shuttle templates only
//   }
//
// The only placeholders are `{name}`, `{pdk}` and `{pdk_version}`, in `dest`,
// `top_cell` and in files marked `substitute`. Templates are data: nothing in
// them runs. Unknown members are ignored (a newer writer). The limits below
// apply with magic-compat ON and OFF; a template over one is refused with an
// OPS-TEMPLATE code naming the limit.
//
// Owner: PROJECT (openspec/changes/m13-operations design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::ops::templates {

inline constexpr std::string_view kFormat = "hefesto-template/1";
inline constexpr std::string_view kManifestName = "template.json";

enum class Kind : std::uint8_t { empty_layout, analog_block, std_cell, shuttle };

[[nodiscard]] std::string_view kind_name(Kind kind) noexcept;
[[nodiscard]] std::optional<Kind> parse_kind(std::string_view name) noexcept;

/// The limits of Q-TAPEOUT-148 (design D18), the same in both magic-compat modes.
struct TemplateLimits {
  std::size_t max_manifest_bytes = 64U * 1024U;        // template.json
  std::size_t max_depth = 16;                          // JSON nesting
  std::size_t max_files = 256;                         // entries of "files"
  std::uint64_t max_total_bytes = 16U * 1024U * 1024U;  // sum of the listed files
  std::size_t max_segment_bytes = 255;                 // one path segment
  std::size_t max_path_bytes = 1024;                   // one path
};

struct TemplateFile {
  std::string source;  // relative to the template folder
  std::string dest;    // relative to the project folder, may hold placeholders
  bool substitute = false;

  friend bool operator==(const TemplateFile&, const TemplateFile&) = default;
};

struct Template {
  std::string id;
  std::string title;
  std::string description;
  Kind kind = Kind::empty_layout;
  std::string pdk_family;
  std::vector<std::string> pdk_variants;
  std::string top_cell;  // may hold placeholders
  std::vector<TemplateFile> files;
  std::vector<std::pair<std::string, std::string>> settings;  // name -> value text, sorted by name
  std::string shuttle_program;                                // shuttle templates only

  [[nodiscard]] bool serves(std::string_view variant) const noexcept;

  friend bool operator==(const Template&, const Template&) = default;
};

/// Parses `template.json` text: the size limit is checked before parsing,
/// the depth limit while parsing (SAX), then the members, the file count
/// and the path rules of every `source` and `dest` (before placeholder
/// expansion). `where` names the template in the messages.
[[nodiscard]] diag::Outcome<Template> parse_template(std::string_view text, const TemplateLimits& limits,
                                                     std::string_view where);

/// The path rules of Q-TAPEOUT-148 for one relative path: not empty, not
/// absolute, no `..`, `.` or empty segment, no backslash or NUL, segments
/// of at most `max_segment_bytes`, at most `max_path_bytes` in all.
/// OPS-TEMPLATE-005 naming the path and the rule; `what` says which path
/// ("source", "destination").
[[nodiscard]] diag::Status check_relative_path(std::string_view path, const TemplateLimits& limits,
                                               std::string_view what, std::string_view where);

}  // namespace hefesto::ops::templates
