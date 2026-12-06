// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// MACROS entries of LibreLane configurations (block/import/macros.hpp), read
// with the configuration editor's span-keeping JSON and YAML readers in
// read-only mode (digital/config, Q-DIGITAL-28; tasks.md 8.1). A YAML
// construct outside the subset (anchors, aliases, tags, multi-line scalars,
// several documents, ...) refuses the import with DIGITAL-CONFIG-001 naming
// the line and the construct; the limits are the block-import ones
// (DIGITAL-BLOCK-018).
//
// Owner: IMPORT (reader swap by CONFIG in round 2).

#include "hefesto/digital/block/import/macros.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/config/config.hpp"
#include "hefesto/digital/config/design.hpp"

namespace hefesto::digital {

namespace {

using config::ConfigNode;
using config::NodeKind;

diag::Diagnostic parse_error(std::string text) {
  return diag::make(codes::kConfigParse, "configuration: " + std::move(text));
}

diag::Diagnostic limit_error(const std::string& what, std::size_t value, std::size_t limit) {
  return diag::make(codes::kBlockLimit, "configuration " + what + " " + std::to_string(value) +
                                            " exceeds the limit of " + std::to_string(limit));
}

// The configuration's top-level mapping, read-only constructs refused.
diag::Outcome<ConfigNode> parse_config(std::string_view text, ConfigSyntax syntax, const Limits& limits) {
  const auto format = syntax == ConfigSyntax::yaml ? config::ConfigFormat::yaml : config::ConfigFormat::json;
  auto doc = config::ConfigDocument::parse(text, format, config::ConfigLimits::for_block_import(limits));
  if (!doc) {
    return doc.error();
  }
  if (doc.value().read_only()) {
    return diag::make(codes::kConfigParse, doc.value().read_only_reason()->text);
  }
  return *doc.value().root();
}

// A path of a MACROS view field, resolved; nullopt (with a warning) for an
// unsupported preprocessor expression.
std::optional<platform::Path> resolve_path(const std::string& text, const platform::Path& dir, const std::string& view,
                                           std::vector<diag::Diagnostic>& warnings) {
  if (text.starts_with("dir::")) {
    return dir / text.substr(5);
  }
  const auto colons = text.find("::");
  const bool prefixed = colons != std::string::npos && colons > 0 &&
                        std::all_of(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(colons),
                                    [](char c) { return (c >= 'a' && c <= 'z') || c == '_'; });
  if (prefixed) {
    warnings.push_back(diag::make(codes::kPreprocessor, "view " + view + ": the preprocessor expression " +
                                                            text.substr(0, colons + 2) +
                                                            " is not supported in block import; \"" + text +
                                                            "\" is skipped"));
    return std::nullopt;
  }
  const platform::Path path{text};
  return path.is_absolute() ? path : dir / path;
}

std::vector<platform::Path> path_list(const ConfigNode& value, const platform::Path& dir, const std::string& view,
                                      std::vector<diag::Diagnostic>& warnings) {
  std::vector<platform::Path> out;
  const auto add = [&](const ConfigNode& item) {
    if (item.kind == NodeKind::string) {
      if (auto p = resolve_path(item.text, dir, view, warnings)) {
        out.push_back(std::move(*p));
      }
    }
  };
  if (value.kind == NodeKind::list) {
    std::for_each(value.items.begin(), value.items.end(), add);
  } else {
    add(value);
  }
  return out;
}

// A scalar as written (a string decoded; a number with its source spelling);
// a list or dictionary as one line of JSON, as round 1 kept it.
std::string scalar_text(const ConfigNode& value) {
  if (!value.is_scalar()) {
    return config::compact_json(value);
  }
  return value.kind != NodeKind::null ? value.text : std::string{};
}

std::vector<MacroInstance> read_instances(const ConfigNode& value) {
  std::vector<MacroInstance> out;
  if (value.kind != NodeKind::mapping) {
    return out;
  }
  for (const ConfigNode& body : value.items) {
    MacroInstance instance;
    instance.name = body.key;
    const ConfigNode* location = body.member("location");
    if (location != nullptr && location->kind == NodeKind::list && location->items.size() == 2) {
      instance.x = scalar_text(location->items[0]);
      instance.y = scalar_text(location->items[1]);
    }
    if (const ConfigNode* orientation = body.member("orientation")) {
      instance.orientation = scalar_text(*orientation);
    }
    out.push_back(std::move(instance));
  }
  return out;
}

bool is_corner_field(std::string_view key) noexcept {
  return key == "lib" || key == "spef" || key == "sdf";
}

bool is_view_field(std::string_view key) noexcept {
  return key == "gds" || key == "lef" || key == "vh" || key == "nl" || key == "pnl" || key == "spice" ||
         key == "json_h" || key == "cdl";
}

void read_field(const ConfigNode& field, const platform::Path& dir, MacroEntry& entry) {
  const std::string& key = field.key;
  if (is_view_field(key)) {
    entry.views[key] = path_list(field, dir, key, entry.warnings);
  } else if (is_corner_field(key) && field.kind == NodeKind::mapping) {
    for (const ConfigNode& corner : field.items) {
      entry.corners[key][corner.key] = path_list(corner, dir, key, entry.warnings);
    }
  } else if (key == "instances") {
    entry.instances = read_instances(field);
  }
}

diag::Outcome<const ConfigNode*> choose_entry(const ConfigNode& root, std::string_view key, const Limits& limits,
                                              std::string& name) {
  const ConfigNode* macros = root.member("MACROS");
  if (macros == nullptr || macros->kind != NodeKind::mapping) {
    return parse_error("no MACROS dictionary");
  }
  if (macros->items.size() > limits.macros_entries) {
    return limit_error("MACROS entry count", macros->items.size(), limits.macros_entries);
  }
  if (key.empty()) {
    if (macros->items.size() != 1) {
      return parse_error("MACROS has " + std::to_string(macros->items.size()) + " entries; name the one to import");
    }
    name = macros->items.front().key;
    return &macros->items.front();
  }
  const ConfigNode* chosen = macros->member(key);
  if (chosen == nullptr) {
    return parse_error("MACROS has no entry " + std::string{key});
  }
  name = std::string{key};
  return chosen;
}

}  // namespace

std::optional<ConfigSyntax> config_syntax(const platform::Path& path) {
  const std::string ext = path.extension().string();
  if (ext == ".json") {
    return ConfigSyntax::json;
  }
  if (ext == ".yaml" || ext == ".yml") {
    return ConfigSyntax::yaml;
  }
  return std::nullopt;
}

diag::Outcome<MacroEntry> parse_macros_entry(std::string_view text, ConfigSyntax syntax,
                                             const platform::Path& config_dir, std::string_view key,
                                             const Limits& limits) {
  auto root = parse_config(text, syntax, limits);
  if (!root) {
    return root.error();
  }
  MacroEntry entry;
  auto chosen = choose_entry(root.value(), key, limits, entry.name);
  if (!chosen) {
    return chosen.error();
  }
  const ConfigNode& body = *chosen.value();
  if (body.kind != NodeKind::mapping) {
    return parse_error("MACROS entry " + entry.name + " is not a dictionary");
  }
  for (const ConfigNode& field : body.items) {
    read_field(field, config_dir, entry);
  }
  return entry;
}

}  // namespace hefesto::digital
