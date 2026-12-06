// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The in-memory side of export_package: plan, metadata, copies and views
// (design D6-D9; Q-TAPEOUT-29, -31, -105, -162, -163).
//
// Owner: PACKAGE.

#include "tapeout/shuttle/package/export_files.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/shuttle/meta/ihp/info_json.hpp"
#include "hefesto/tapeout/shuttle/meta/tinytapeout/info_yaml.hpp"
#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "hefesto/tapeout/shuttle/package/codes.hpp"
#include "hefesto/tapeout/shuttle/package/templates.hpp"
#include "hefesto/tapeout/shuttle/package/validate/validate.hpp"
#include "hefesto/tapeout/shuttle/package/views/layout.hpp"
#include "hefesto/tapeout/shuttle/package/views/verilog.hpp"
#include "hefesto/tapeout/shuttle/profile/tt_template.hpp"

namespace hefesto::tapeout::shuttle::detail {

namespace {

namespace codes = package_codes;
namespace fs = std::filesystem;

constexpr std::uint64_t kMaxCopyBytes = std::uint64_t{1} << 30;

/// The Tiny Tapeout template module's port order (Q-TAPEOUT-29 (a)).
const std::vector<std::string> kTtPortOrder{"ui_in", "uo_out", "uio_in", "uio_out", "uio_oe", "ua",
                                            "ena",   "clk",    "rst_n",  "VGND",    "VDPWR",  "VAPWR"};

std::optional<std::string> read_regular(const fs::path& path) {
  std::error_code ec;
  if (path.empty() || !fs::is_regular_file(fs::symlink_status(path, ec)) || fs::file_size(path, ec) > kMaxCopyBytes) {
    return std::nullopt;
  }
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool is_tt(const ProgramProfile& profile) {
  return profile.metadata && profile.metadata->kind == MetadataKind::tinytapeout_info_yaml;
}

bool is_ihp(const ProgramProfile& profile) {
  return profile.metadata && profile.metadata->kind == MetadataKind::ihp_info_json;
}

std::string first_error(const std::vector<diag::Diagnostic>& diagnostics, diag::Diagnostic* out) {
  for (const diag::Diagnostic& d : diagnostics) {
    if (d.severity == diag::Severity::error) {
      *out = d;
      return d.code;
    }
  }
  return {};
}

// ---- Tiny Tapeout info.yaml (Q-TAPEOUT-164) ----

std::string generated_info_yaml(const std::string& top, const std::string& slot) {
  std::string text =
      "# Tiny Tapeout project information, written by Hefesto shuttle export (yaml_version 6).\n"
      "project:\n  title: \"\"\n  author: \"\"\n  discord: \"\"\n  description: \"\"\n  language: \"Verilog\"\n"
      "  clock_hz: 0\n  tiles: \"" + slot + "\"\n  top_module: \"" + top + "\"\n  source_files:\n    - \"project.v\"\n"
      "pinout:\n";
  for (const char* group : {"ui", "uo", "uio"}) {
    for (int i = 0; i < 8; ++i) {
      text += "  " + std::string{group} + "[" + std::to_string(i) + "]: \"\"\n";
    }
  }
  return text + "yaml_version: 6\n";
}

yaml::Path split_key(std::string_view key) {
  yaml::Path path;
  std::size_t at = 0;
  while (at <= key.size()) {
    const std::size_t dot = std::min(key.find('.', at), key.size());
    path.emplace_back(key.substr(at, dot - at));
    at = dot + 1;
  }
  return path;
}

/// A typed scalar for a value typed as text: integers and booleans plain.
yaml::Scalar typed_scalar(std::string_view value) {
  std::int64_t number = 0;
  const auto [end, ec] = std::from_chars(value.data(), value.data() + value.size(), number);
  if (!value.empty() && ec == std::errc{} && end == value.data() + value.size()) {
    return yaml::Scalar::of(number);
  }
  if (value == "true" || value == "false") {
    return yaml::Scalar::of(value == "true");
  }
  return yaml::Scalar::string(value);
}

diag::Status set_if_changed(yaml::Document& doc, const yaml::Path& path, const yaml::Scalar& value) {
  const yaml::Node* node = doc.get(path);
  if (node != nullptr && node->kind == yaml::NodeKind::scalar) {
    const bool same_text = value.type == yaml::Scalar::Type::string && node->value == value.text;
    const bool same_int = value.type == yaml::Scalar::Type::integer && node->as_int() == value.integer;
    if (same_text || same_int) {
      return diag::Done{};
    }
  }
  return doc.set(path, value);
}

diag::Outcome<yaml::Document> tt_document(const ExportRequest& request, const std::string& top,
                                          const std::string& slot) {
  const std::string& name = request.profile.metadata->path;
  std::optional<std::string> text = read_regular(request.folder / name);
  if (!text && !request.project_dir.empty()) {
    text = read_regular(request.project_dir / name);
  }
  auto doc = yaml::parse(text ? *text : generated_info_yaml(top, slot));
  if (!doc) {
    return doc.error();
  }
  for (const auto& [key, value] : request.metadata) {
    if (auto set = set_if_changed(doc.value(), split_key(key), typed_scalar(value)); !set) {
      return set.error();
    }
  }
  if (auto set = set_if_changed(doc.value(), {"project", "top_module"}, yaml::Scalar::string(top)); !set) {
    return set.error();
  }
  if (auto set = set_if_changed(doc.value(), {"project", "tiles"}, yaml::Scalar::string(slot)); !set) {
    return set.error();
  }
  return doc;
}

diag::Outcome<std::string> tt_metadata(const ExportRequest& request, ExportPlan& plan) {
  auto doc = tt_document(request, plan.top, plan.slot);
  if (!doc) {
    return doc.error();
  }
  const tt::InfoYaml info = tt::InfoYaml::from(doc.value());
  diag::Diagnostic error;
  if (!first_error(tt::validate(info, request.profile, tt::ValidateOptions{plan.top + ".gds"}), &error).empty()) {
    return error;
  }
  TtTemplateQuery query = info.template_query();
  query.pdk = plan.placeholders.pdk;
  if (auto selected = select_tt_template(request.profile, query); !selected) {
    return selected.error();  // Q-TAPEOUT-105: no package for a tile without a template DEF
  }
  return yaml::write(doc.value());
}

// ---- IHP doc/info.json (Q-TAPEOUT-31) ----

/// (abbrev, digits) of "IHP__OPA1234" or "OPA1234"; empty when it is not one.
std::pair<std::string, std::string> split_name(std::string_view name) {
  if (name.starts_with(ihp::kRepositoryPrefix)) {
    name.remove_prefix(ihp::kRepositoryPrefix.size());
  }
  const bool digits = name.size() > 4 && std::all_of(name.end() - 4, name.end(), [](char c) { return c >= '0' && c <= '9'; });
  return digits ? std::pair{std::string{name.substr(0, name.size() - 4)}, std::string{name.substr(name.size() - 4)}}
                : std::pair{std::string{}, std::string{}};
}

/// The design type of `abbrev` from the profile's category table (the
/// `ip_categories` category's `design_types` letter); empty when unknown.
std::string design_type_of(const ProgramProfile& profile, std::string_view abbrev) {
  const auto member = std::find_if(profile.extra.begin(), profile.extra.end(),
                                   [](const UnknownMember& m) { return m.path == "/ip_categories"; });
  if (member == profile.extra.end()) {
    return {};
  }
  const std::string needle = "\"" + std::string{abbrev} + "\"";
  for (const char* category : {"Analog", "Digital", "Mixed-Signal", "RF", "Photonics"}) {
    const std::size_t at = member->json.find("\"" + std::string{category} + "\"");
    const std::size_t end = at == std::string::npos ? at : member->json.find('}', at);
    if (at != std::string::npos && member->json.substr(at, end - at).find(needle) != std::string::npos) {
      return std::string{category} == "Mixed-Signal" ? "M" : std::string(1, category[0]);
    }
  }
  return {};
}

ihp::MergeInput ihp_input(const ExportRequest& request, const std::optional<std::string>& existing,
                          const std::string& top) {
  ihp::MergeInput in{request.ihp.abbrev, request.ihp.digits, request.ihp.design_type, {}, top};
  std::pair<std::string, std::string> named;
  if (auto info = existing ? ihp::read(*existing) : diag::Outcome<ihp::InfoJson>{diag::make(codes::kMissingFile, "")}) {
    named = split_name(info.value().name);
    in.design_type = in.design_type.empty() ? info.value().design_type : in.design_type;
  }
  if (named.first.empty()) {
    named = split_name(request.folder.filename().string());
  }
  in.abbrev = in.abbrev.empty() ? named.first : in.abbrev;
  in.digits = in.digits.empty() ? named.second : in.digits;
  in.design_type = in.design_type.empty() ? design_type_of(request.profile, in.abbrev) : in.design_type;
  const std::size_t at = request.pdk_pin.find('@');
  in.pdk_version = at == std::string::npos ? std::string{} : request.pdk_pin.substr(at + 1);
  return in;
}

diag::Outcome<std::string> ihp_metadata(const ExportRequest& request, ExportPlan& plan) {
  const std::optional<std::string> existing = read_regular(request.folder / request.profile.metadata->path);
  const ihp::MergeInput input = ihp_input(request, existing, plan.top);
  auto info = ihp::merge(existing ? *existing : std::string{}, input, request.profile);
  for (const auto& [key, value] : request.metadata) {
    if (!info) {
      break;
    }
    info = ihp::set(info.value().text, key, value);
  }
  if (!info) {
    return info.error();
  }
  diag::Diagnostic error;
  const std::string repository = std::string{ihp::kRepositoryPrefix} + info.value().name;
  if (!first_error(ihp::validate(info.value(), repository, plan.top, request.profile), &error).empty()) {
    return error;
  }
  plan.placeholders.extra["version"] = info.value().release_version;
  plan.placeholders.extra["trl_kind"] = ihp::trl_kind(request.profile, info.value().design_type);
  if (request.netlist && request.netlist->has_extension()) {
    plan.placeholders.extra["netlist_ext"] = request.netlist->extension().string().substr(1);
  }
  return info.value().text;
}

// ---- plan ----

std::optional<std::string> metadata_text(const ExportRequest& request) {
  const std::string& name = request.profile.metadata->path;
  if (auto text = read_regular(request.folder / name)) {
    return text;
  }
  return request.project_dir.empty() ? std::nullopt : read_regular(request.project_dir / name);
}

diag::Outcome<std::string> resolve_slot(const ExportRequest& request) {
  const ProgramProfile& profile = request.profile;
  std::string slot = request.slot;
  if (slot.empty() && is_tt(profile)) {
    if (auto doc = yaml::parse(metadata_text(request).value_or(std::string{}))) {
      slot = tt::InfoYaml::from(doc.value()).tiles;
    }
  }
  if (slot.empty() && !profile.slots.empty()) {
    slot = profile.slots.front().name;
  }
  const bool known = profile.slots.empty() || std::any_of(profile.slots.begin(), profile.slots.end(),
                                                          [&slot](const Slot& s) { return s.name == slot; });
  if (!known) {
    return diag::make(codes::kSlot, "slot \"" + slot + "\" is not one of the slots of " + profile.id);
  }
  return slot;
}

diag::Outcome<std::string> resolve_top(const ExportRequest& request) {
  const std::string top = proposed_top(request);
  if (top.empty()) {
    return diag::make(codes::kTopRule, "profile " + request.profile.id + " has no default top; name one with -top");
  }
  if (auto rule = check_top_rule(request.profile, top)) {
    return *rule;
  }
  return top;
}

// ---- files ----

std::optional<std::string> copy_source_bytes(const ExportRequest& request, const std::string& source, bool& own) {
  own = false;
  if (source == "netlist") {
    return request.netlist ? read_regular(*request.netlist) : std::nullopt;
  }
  if (const auto bundled = bundled_template(source)) {
    return std::string{*bundled};
  }
  if (auto bytes = request.project_dir.empty() ? std::nullopt : read_regular(request.project_dir / source)) {
    return bytes;
  }
  own = true;
  return read_regular(request.folder / source);
}

diag::Outcome<PackageFile> copy_file(const ExportRequest& request, const PlannedFile& file) {
  const std::string source = file.source.value_or(file.path);
  bool own = false;
  if (auto bytes = copy_source_bytes(request, source, own)) {
    return PackageFile{file.path, file.generator, std::move(*bytes), own && source == file.path};
  }
  return diag::make(file.required ? codes::kCopySource : codes::kOptionalSkipped,
                    "the source " + source + " of package file " + file.path +
                        " is not in the project or the target folder" + (file.required ? "" : "; skipped"));
}

diag::Outcome<PackageFile> blackbox_file(const ExportRequest& request, const ExportPlan& plan, const PlannedFile& file,
                                         editor::EditorState& editor, std::vector<diag::Diagnostic>& warnings) {
  const db::CellDef* design = editor.cells.find(plan.design);
  if (design == nullptr) {
    return diag::make(codes::kTopMissing, "cell " + plan.design + " is not in the layout");
  }
  const std::vector<LayoutPort> ports = layout_ports(*design, request.profile.layers.power_pins);
  const std::vector<std::string> order = is_tt(request.profile) ? kTtPortOrder : std::vector<std::string>{};
  auto text = write_verilog_blackbox(plan.top, ports, order);
  if (!text) {
    return text.error();
  }
  warnings.insert(warnings.end(), text.value().warnings.begin(), text.value().warnings.end());
  return PackageFile{file.path, file.generator, std::move(text.value().text), false};
}

diag::Outcome<PackageFile> view_file(const ExportRequest& request, const PlannedFile& file, const std::string& assembled,
                                     editor::EditorState& editor, std::vector<diag::Diagnostic>& warnings) {
  db::CellDef* cell = editor.cells.find(assembled);
  if (cell == nullptr) {
    return diag::make(codes::kTopMissing, "cell " + assembled + " is not in the layout");
  }
  auto view = write_view(editor, *cell, file.generator, request.profile, request.subtree);
  if (!view) {
    return view.error();
  }
  warnings.insert(warnings.end(), view.value().warnings.begin(), view.value().warnings.end());
  return PackageFile{file.path, file.generator, std::move(view.value().bytes), false};
}

diag::Outcome<PackageFile> gate_level_file(const ExportRequest& request, const ExportPlan& plan,
                                           const PlannedFile& file) {
  auto copied = copy_file(request, file);
  if (!copied) {
    return copied;
  }
  if (auto checked = check_gl_power_pins(copied.value().bytes, plan.top, request.profile.layers.power_pins); !checked) {
    return diag::make(checked.error().code, file.path + ": " + checked.error().text);
  }
  return copied;
}

diag::Outcome<PackageFile> produce_one(const ExportRequest& request, const ExportPlan& plan, const PlannedFile& file,
                                       const std::string& assembled, editor::EditorState& editor,
                                       std::vector<diag::Diagnostic>& warnings) {
  switch (file.generator) {
    case Generator::metadata:
      return PackageFile{file.path, file.generator, plan.metadata, false};
    case Generator::verilog_blackbox:
      return blackbox_file(request, plan, file, editor, warnings);
    case Generator::verilog_gl:
      return gate_level_file(request, plan, file);
    case Generator::copy:
      return copy_file(request, file);
    default:
      break;
  }
  return view_file(request, file, assembled, editor, warnings);
}

std::string pdk_of(const ExportRequest& request) {
  if (!request.pdk_variant.empty()) {
    return request.pdk_variant;
  }
  return request.profile.pdk.variants.empty() ? std::string{} : request.profile.pdk.variants.front();
}

}  // namespace

diag::Outcome<ExportPlan> plan_export(const ExportRequest& request, editor::EditorState& editor) {
  ExportPlan plan;
  auto top = resolve_top(request);
  if (!top) {
    return top.error();
  }
  plan.top = std::move(top).value();
  plan.design = request.design_cell.empty() ? plan.top : request.design_cell;
  if (editor.cells.find(plan.design) == nullptr) {
    return diag::make(codes::kTopMissing, "cell " + plan.design + " is not in the layout");
  }
  auto slot = resolve_slot(request);
  if (!slot) {
    return slot.error();
  }
  plan.slot = std::move(slot).value();
  plan.placeholders.top = plan.top;
  plan.placeholders.slot = plan.slot;
  plan.placeholders.pdk = pdk_of(request);
  plan.placeholders.layout_format = request.layout_format;
  if (is_tt(request.profile) || is_ihp(request.profile)) {
    auto metadata = is_tt(request.profile) ? tt_metadata(request, plan) : ihp_metadata(request, plan);
    if (!metadata) {
      return metadata.error();
    }
    plan.metadata = std::move(metadata).value();
  }
  return plan;
}

diag::Outcome<std::vector<PackageFile>> produce_files(const ExportRequest& request, const ExportPlan& plan,
                                                     const std::vector<PlannedFile>& planned,
                                                     const std::string& assembled, editor::EditorState& editor,
                                                     std::vector<diag::Diagnostic>& warnings) {
  std::vector<PackageFile> files;
  for (const PlannedFile& file : planned) {
    if (request.cancel.requested()) {
      return diag::make(codes::kCancelled, "export cancelled before " + file.path + "; nothing written");
    }
    auto produced = produce_one(request, plan, file, assembled, editor, warnings);
    if (!produced && produced.error().code == codes::kOptionalSkipped) {
      warnings.push_back(produced.error());
      continue;
    }
    if (!produced) {
      return produced.error();
    }
    files.push_back(std::move(produced).value());
  }
  return files;
}

}  // namespace hefesto::tapeout::shuttle::detail

namespace hefesto::tapeout::shuttle {

std::string proposed_top(const ExportRequest& request) {
  if (!request.top.empty()) {
    return request.top;
  }
  if (std::string top = default_top(request.profile); !top.empty()) {
    return top;
  }
  if (detail::is_tt(request.profile)) {
    if (auto doc = yaml::parse(detail::metadata_text(request).value_or(std::string{}))) {
      return tt::InfoYaml::from(doc.value()).top_module;
    }
    return {};
  }
  if (detail::is_ihp(request.profile)) {
    const auto [abbrev, digits] = detail::split_name(request.folder.filename().string());
    return request.ihp.abbrev.empty() ? abbrev + digits : request.ihp.abbrev + request.ihp.digits;
  }
  return {};
}

}  // namespace hefesto::tapeout::shuttle
