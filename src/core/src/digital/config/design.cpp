// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Flow design folders, new flow designs and MACROS entries (design.hpp;
// Q-DIGITAL-57, -58, -61, -64).
//
// Owner: CONFIG.

#include "hefesto/digital/config/design.hpp"

#include <string>
#include <utility>

#include "digital/config/readers.hpp"
#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::config {

namespace {

constexpr std::array<std::string_view, 10> kMacroFields = {"gds", "lef",  "vh",  "nl",  "pnl",
                                                           "spice", "lib", "spef", "sdf", "json_h"};
constexpr std::array<std::string_view, 8> kOrientations = {"N", "S", "E", "W", "FN", "FS", "FE", "FW"};

bool is_corner_field(std::string_view field) noexcept {
  return field == "lib" || field == "spef" || field == "sdf";
}

// True when `path` lies inside `dir` (both lexically normal and absolute).
bool inside(const platform::Path& path, const platform::Path& dir) {
  auto p = path.begin();
  for (auto d = dir.begin(); d != dir.end(); ++d, ++p) {
    if (d->empty()) {
      continue;  // the trailing separator of "a/b/"
    }
    if (p == path.end() || *p != *d) {
      return false;
    }
  }
  return true;
}

ConfigNode path_list(const FileList& files, const platform::Path& block_dir, const platform::Path& design_dir) {
  ConfigNode list = ConfigNode::list();
  for (const ViewFile& file : files) {
    list.items.push_back(ConfigNode::string(design_path(block_dir / file.path, design_dir)));
  }
  return list;
}

ConfigNode view_value(std::string_view field, const ViewEntry& view, const platform::Path& block_dir,
                      const platform::Path& design_dir) {
  if (!is_corner_field(field)) {
    return path_list(view.files, block_dir, design_dir);
  }
  ConfigNode corners = ConfigNode::mapping();
  if (!view.cornered) {
    corners.set_member("*", path_list(view.files, block_dir, design_dir));  // Q-DIGITAL-39's corner key
  }
  for (const auto& [corner, files] : view.corners) {
    corners.set_member(corner, path_list(files, block_dir, design_dir));
  }
  return corners;
}

diag::Outcome<ConfigNode> instance_value(const MacroInstance& instance) {
  for (const std::string* coordinate : {&instance.x, &instance.y}) {
    if (!is_json_number(*coordinate)) {
      return diag::make(codes::kConfigType, "MACROS instance " + instance.name + ": location \"" + *coordinate +
                                                "\" is not a number of microns");
    }
  }
  bool known = false;
  for (const std::string_view o : kOrientations) {
    known = known || instance.orientation == o;
  }
  if (!known) {
    return diag::make(codes::kBadOrientation, "MACROS instance " + instance.name + ": orientation \"" +
                                                  instance.orientation +
                                                  "\" is not one of N, S, E, W, FN, FS, FE, FW");
  }
  ConfigNode body = ConfigNode::mapping();
  body.set_member("location", ConfigNode::list({ConfigNode::number(instance.x), ConfigNode::number(instance.y)}));
  body.set_member("orientation", ConfigNode::string(instance.orientation));
  return body;
}

bool has_files(const ViewEntry& view) {
  if (!view.files.empty()) {
    return true;
  }
  for (const auto& corner : view.corners) {
    if (!corner.second.empty()) {
      return true;
    }
  }
  return false;
}

}  // namespace

std::string design_path(const platform::Path& file, const platform::Path& design_dir) {
  const platform::Path dir = design_dir.lexically_normal();
  const platform::Path full = (file.is_absolute() ? file : dir / file).lexically_normal();
  if (dir.is_absolute() && inside(full, dir)) {
    return "dir::" + full.lexically_relative(dir).generic_string();
  }
  if (!dir.is_absolute() && file.is_relative()) {
    const platform::Path rel = file.lexically_normal();
    if (!rel.empty() && *rel.begin() != "..") {
      return "dir::" + rel.generic_string();
    }
  }
  return full.generic_string();
}

diag::Outcome<DesignConfig> find_design_config(platform::FileSystem& fs, const platform::Path& design_dir) {
  DesignConfig out;
  for (const std::string_view name : kConfigNames) {
    const platform::Path path = design_dir / std::string{name};
    if (fs.exists(path)) {
      out.candidates.push_back(path);
    }
  }
  if (out.candidates.empty()) {
    return diag::make(codes::kConfigParse, "no LibreLane configuration file (config.json, config.yaml, config.yml "
                                           "or config.tcl) in " + design_dir.string());
  }
  if (out.candidates.size() > 1) {
    std::string names;
    for (const platform::Path& path : out.candidates) {
      names += (names.empty() ? "" : ", ") + path.filename().string();
    }
    out.notes.push_back(diag::make(codes::kConfigSeveral, design_dir.string() + " holds several configuration "
                                                          "files (" + names + "); choose one"));
    return out;
  }
  out.chosen = out.candidates.front();
  if (config_format(*out.chosen) == ConfigFormat::tcl) {
    out.notes.push_back(diag::make(codes::kConfigReadOnly, out.chosen->string() + ": a Tcl configuration is "
                                                           "read-only in the editor; it stays launchable"));
  }
  return out;
}

namespace {

// DIGITAL-CONFIG-058 when `dir` already holds a configuration file (Q-DIGITAL-58).
diag::Status refuse_existing_config(platform::FileSystem& fs, const platform::Path& dir) {
  for (const std::string_view name : kConfigNames) {
    if (fs.exists(dir / std::string{name})) {
      return diag::make(kDesignExists, (dir / std::string{name}).string() +
                                           " exists; a new flow design never replaces a configuration file");
    }
  }
  return diag::Done{};
}

}  // namespace

diag::Outcome<platform::Path> new_design(platform::FileSystem& fs, const NewDesignRequest& request) {
  if (auto free = refuse_existing_config(fs, request.dir); !free) {
    return free.error();
  }
  if (!is_json_number(request.clock_period)) {
    return diag::make(codes::kConfigType, "CLOCK_PERIOD: \"" + request.clock_period + "\" is not a number");
  }
  const std::string name = request.name.empty() ? request.dir.lexically_normal().filename().string() : request.name;
  if (name.empty()) {
    return diag::make(codes::kConfigType, "DESIGN_NAME: the design needs a name");
  }
  ConfigNode verilog = ConfigNode::list();
  for (const platform::Path& file : request.verilog) {
    verilog.items.push_back(ConfigNode::string(design_path(file, request.dir)));
  }
  if (verilog.items.empty()) {
    verilog.items.push_back(ConfigNode::string("dir::src/" + name + ".v"));
  }
  const bool json = request.format == ConfigFormat::json;
  auto doc = ConfigDocument::parse(json ? "{}\n" : "", json ? ConfigFormat::json : ConfigFormat::yaml);
  for (auto& [key, value] : {std::pair{"DESIGN_NAME", ConfigNode::string(name)}, std::pair{"VERILOG_FILES", verilog},
                             std::pair{"CLOCK_PORT", ConfigNode::string(request.clock_port)},
                             std::pair{"CLOCK_PERIOD", ConfigNode::number(request.clock_period)}}) {
    if (auto ok = doc.value().set({key}, value); !ok) {
      return ok.error();
    }
  }
  if (auto made = fs.create_directories(request.dir); !made) {
    return made.error();
  }
  const platform::Path file = request.dir / (json ? "config.json" : "config.yaml");
  if (auto written = save_config(fs, file, doc.value()); !written) {
    return written.error();
  }
  return file;
}

diag::Outcome<ConfigNode> macros_entry_value(const Manifest& manifest, const platform::Path& block_dir,
                                             const platform::Path& design_dir,
                                             std::span<const MacroInstance> instances) {
  ConfigNode entry = ConfigNode::mapping();
  if (!instances.empty()) {
    ConfigNode placed = ConfigNode::mapping();
    for (const MacroInstance& instance : instances) {
      auto body = instance_value(instance);
      if (!body) {
        return body.error();
      }
      placed.set_member(instance.name, std::move(body).value());
    }
    entry.set_member("instances", std::move(placed));
  }
  for (const std::string_view field : kMacroFields) {
    const ViewEntry* view = manifest.view(field);
    if (view != nullptr && has_files(*view)) {
      entry.set_member(std::string{field}, view_value(field, *view, block_dir, design_dir));
    }
  }
  return entry;
}

std::string compact_json(const ConfigNode& node) {
  if (node.is_scalar()) {
    return node.kind == NodeKind::string ? detail::json_quote(node.text) : node.text;
  }
  const bool map = node.kind == NodeKind::mapping;
  std::string out = map ? "{" : "[";
  for (std::size_t i = 0; i < node.items.size(); ++i) {
    out += i == 0 ? "" : ", ";
    out += map ? detail::json_quote(node.items[i].key) + ": " : "";
    out += compact_json(node.items[i]);
  }
  return out + (map ? "}" : "]");
}

diag::Outcome<std::string> macros_entry(const Manifest& manifest, const platform::Path& block_dir,
                                        const platform::Path& design_dir, std::span<const MacroInstance> instances) {
  auto entry = macros_entry_value(manifest, block_dir, design_dir, instances);
  if (!entry) {
    return entry.error();
  }
  return detail::json_quote(manifest.name) + ": " + compact_json(entry.value());
}

diag::Status add_macro(ConfigDocument& doc, const std::string& name, const ConfigNode& entry) {
  const ConfigNode* macros = doc.get({"MACROS"});
  if (macros != nullptr && macros->kind == NodeKind::mapping && !macros->items.empty()) {
    return doc.set({"MACROS", name}, entry);
  }
  if (macros != nullptr && macros->kind != NodeKind::null && macros->kind != NodeKind::mapping) {
    return diag::make(codes::kConfigType, "configuration MACROS: is not a dictionary");
  }
  ConfigNode fresh = ConfigNode::mapping();
  fresh.set_member(name, entry);
  return doc.set({"MACROS"}, fresh);
}

}  // namespace hefesto::digital::config
