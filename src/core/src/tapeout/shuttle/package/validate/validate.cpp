// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Structural package validation (design D8).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/validate/validate.hpp"

#include <climits>
#include <cmath>
#include <cstdint>
#include <set>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include "hefesto/tapeout/shuttle/meta/ihp/info_json.hpp"
#include "hefesto/tapeout/shuttle/meta/tinytapeout/info_yaml.hpp"
#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "hefesto/tapeout/shuttle/package/codes.hpp"
#include "hefesto/tapeout/shuttle/package/fs/paths.hpp"
#include "hefesto/tapeout/shuttle/package/validate/gds_scan.hpp"
#include "hefesto/tapeout/shuttle/package/views/assemble.hpp"
#include "hefesto/tapeout/shuttle/package/views/verilog.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;
namespace fs = std::filesystem;

constexpr std::uint64_t kMaxReadBytes = std::uint64_t{4} << 30;

using LayerSet = std::set<std::pair<std::int32_t, std::int32_t>>;

bool regular_file(const fs::path& path) {
  std::error_code ec;
  return fs::is_regular_file(fs::symlink_status(path, ec));
}

std::optional<std::string> read_file(const fs::path& path) {
  std::error_code ec;
  if (!regular_file(path) || fs::file_size(path, ec) > kMaxReadBytes) {
    return std::nullopt;
  }
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

const PackageEntry* layout_entry(const ProgramProfile& profile) {
  for (const PackageEntry& e : profile.package) {
    if (is_layout_generator(e.generator)) {
      return &e;
    }
  }
  return nullptr;
}

/// The top named by the metadata file, when the profile has one.
std::string metadata_top(const ProgramProfile& profile, const fs::path& folder) {
  if (!profile.metadata) {
    return {};
  }
  const auto text = read_file(folder / profile.metadata->path);
  if (!text) {
    return {};
  }
  if (profile.metadata->kind == MetadataKind::ihp_info_json) {
    auto info = ihp::read(*text);
    return info ? info.value().top_cell_name : std::string{};
  }
  auto doc = yaml::parse(*text);
  return doc ? tt::InfoYaml::from(doc.value()).top_module : std::string{};
}

/// The layout files in the folder of the layout entry: (stem, format).
std::vector<std::pair<std::string, std::string>> layout_candidates(const fs::path& folder, const PackageEntry& entry) {
  const std::string dir = entry.path.substr(0, entry.path.rfind('/') == std::string::npos ? 0 : entry.path.rfind('/'));
  std::vector<std::pair<std::string, std::string>> out;
  std::error_code ec;
  for (const auto& item : fs::directory_iterator(folder / dir, ec)) {
    const std::string name = item.path().filename().string();
    for (const char* format : {"gds.gz", "gds", "oas"}) {
      const std::string ext = std::string{"."} + format;
      if (name.size() > ext.size() && name.ends_with(ext) && regular_file(item.path())) {
        out.emplace_back(name.substr(0, name.size() - ext.size()), format);
        break;
      }
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

void infer_top(const ProgramProfile& profile, const fs::path& folder, ValidateOptions& o) {
  const PackageEntry* layout = layout_entry(profile);
  std::vector<std::pair<std::string, std::string>> candidates;
  if (layout != nullptr) {
    candidates = layout_candidates(folder, *layout);
  }
  if (o.top.empty()) {
    o.top = metadata_top(profile, folder);
  }
  if (o.top.empty() && candidates.size() == 1) {
    o.top = candidates.front().first;
  }
  if (o.top.empty()) {
    o.top = profile.top.kind == TopRule::Kind::literal && !profile.top.literals.empty() ? profile.top.literals.front()
                                                                                        : profile.top.default_name;
  }
  for (const auto& [stem, format] : candidates) {
    if (stem == o.top && !o.layout_format && layout != nullptr && !layout->path.ends_with("." + format)) {
      o.layout_format = format;
    }
  }
}

/// The IHP placeholders from doc/info.json and the release netlist folder.
void infer_ihp(const ProgramProfile& profile, const fs::path& folder, ValidateOptions& o) {
  if (!profile.metadata || profile.metadata->kind != MetadataKind::ihp_info_json) {
    return;
  }
  const auto text = read_file(folder / profile.metadata->path);
  auto info = text ? ihp::read(*text) : diag::Outcome<ihp::InfoJson>{diag::make(codes::kMissingFile, "")};
  if (!info) {
    return;
  }
  o.extra.try_emplace("version", info.value().release_version);
  o.extra.try_emplace("trl_kind", ihp::trl_kind(profile, info.value().design_type));
  std::error_code ec;
  for (const auto& item : fs::directory_iterator(folder / ("release/" + info.value().release_version + "/netlist"), ec)) {
    const fs::path name = item.path().filename();
    if (name.stem().string() == o.top && name.has_extension()) {
      o.extra.try_emplace("netlist_ext", name.extension().string().substr(1));
    }
  }
  if (o.repository.empty()) {
    o.repository = std::string{ihp::kRepositoryPrefix} + info.value().name;
  }
}

Placeholders placeholders_of(const ProgramProfile& profile, const ValidateOptions& o) {
  Placeholders p;
  p.top = o.top;
  p.pdk = profile.pdk.variants.empty() ? std::string{} : profile.pdk.variants.front();
  p.slot = o.slot.empty() && !profile.slots.empty() ? profile.slots.front().name : o.slot;
  p.extra = o.extra;
  p.layout_format = o.layout_format;
  return p;
}

/// The pair of `used` that `ref` names: its layer with its datatype, or
/// with any datatype when the profile gives none.
std::optional<std::pair<std::int32_t, std::int32_t>> forbidden_use(const LayerRef& ref, const LayerSet& used) {
  const auto first = used.lower_bound({*ref.layer, ref.datatype.value_or(INT32_MIN)});
  if (first == used.end() || first->first != *ref.layer || (ref.datatype && first->second != *ref.datatype)) {
    return std::nullopt;
  }
  return *first;
}

void check_forbidden(const ProgramProfile& profile, const std::string& path, const LayerSet& used,
                     ValidationReport& report) {
  for (const LayerRef& ref : profile.layers.forbidden) {
    if (!ref.layer) {
      report.messages.push_back(diag::make(codes::kForbiddenUnresolved, "forbidden layer " + ref.name + " of " +
                                                                            profile.id + " has no GDS layer number; " +
                                                                            path + " is not checked for it"));
      continue;
    }
    if (const auto pair = forbidden_use(ref, used)) {
      report.messages.push_back(diag::make(codes::kForbiddenLayer, "layout file " + path + " uses the forbidden layer " +
                                                                       ref.name + " (" + std::to_string(pair->first) +
                                                                       "/" + std::to_string(pair->second) + ")"));
    }
  }
}

void check_layout(const ProgramProfile& profile, const fs::path& folder, const PlannedFile& file,
                  const ValidateOptions& o, ValidationReport& report) {
  const std::string stem = fs::path{file.path}.filename().string();
  const std::size_t dot = stem.find('.');
  if (profile.top.equals_file_stem && stem.substr(0, dot) != o.top) {
    report.messages.push_back(diag::make(codes::kTopMismatch, "layout file " + file.path +
                                                                  " has the stem \"" + stem.substr(0, dot) +
                                                                  "\", not the top \"" + o.top + "\""));
  }
  if (file.generator == Generator::oas) {
    return;  // the OASIS structure is read by the checklist
  }
  auto scan = scan_gds_file(folder / file.path);
  if (!scan) {
    report.messages.push_back(scan.error());
    return;
  }
  const std::vector<std::string> tops = scan.value().tops();
  if (tops.size() != 1 || tops.front() != o.top) {
    std::string found;
    for (const std::string& t : tops) {
      found += (found.empty() ? "" : ", ") + t;
    }
    report.messages.push_back(diag::make(codes::kTopMismatch, "layout file " + file.path + " has the top structure(s) " +
                                                                  (found.empty() ? "(none)" : found) + ", not " + o.top));
  }
  if (profile.requirements.dbu_0_001 && std::abs(scan.value().database_unit_m - 1e-9) > 1e-15) {
    report.messages.push_back(diag::make(codes::kDatabaseUnit, "layout file " + file.path + " has a database unit of " +
                                                                   std::to_string(scan.value().database_unit_m * 1e6) +
                                                                   " um, not 0.001 um"));
  }
  check_forbidden(profile, file.path, scan.value().all_layers(), report);
  const Requires& r = profile.requirements;
  const bool wanted = r.identification_option.empty() || o.option == r.identification_option;
  for (const std::string& name : wanted ? r.identification_cells : std::vector<std::string>{}) {
    if (const std::size_t count = scan.value().reference_count(name); count != 1) {
      report.messages.push_back(diag::make(codes::kIdentificationCell,
                                           "identification cell " + name + " is referenced " + std::to_string(count) +
                                               " times in " + file.path + "; exactly one instance is required"));
    }
  }
}

void check_metadata(const ProgramProfile& profile, const fs::path& folder, const ValidateOptions& o,
                    const std::string& layout_path, ValidationReport& report) {
  if (!profile.metadata) {
    return;
  }
  const auto text = read_file(folder / profile.metadata->path);
  if (!text) {
    return;  // reported as missing
  }
  if (profile.metadata->kind == MetadataKind::ihp_info_json) {
    auto info = ihp::read(*text);
    if (!info) {
      report.messages.push_back(info.error());
      return;
    }
    for (diag::Diagnostic& d : ihp::validate(info.value(), o.repository, o.top, profile)) {
      report.messages.push_back(std::move(d));
    }
    return;
  }
  auto doc = yaml::parse(*text);
  if (!doc) {
    report.messages.push_back(doc.error());
    return;
  }
  for (diag::Diagnostic& d : tt::validate(tt::InfoYaml::from(doc.value()), profile, tt::ValidateOptions{layout_path})) {
    report.messages.push_back(std::move(d));
  }
}

void check_gate_level(const ProgramProfile& profile, const fs::path& folder, const PlannedFile& file,
                      const ValidateOptions& o, ValidationReport& report) {
  const auto text = read_file(folder / file.path);
  if (!text) {
    return;
  }
  if (auto checked = check_gl_power_pins(*text, o.top, profile.layers.power_pins); !checked) {
    report.messages.push_back(checked.error());
  }
}

void check_files(const ProgramProfile& profile, const fs::path& folder, const std::vector<PlannedFile>& files,
                 const ValidateOptions& o, ValidationReport& report) {
  std::string layout_path;
  for (const PlannedFile& file : files) {
    report.files.push_back(file.path);
    if (!regular_file(folder / file.path)) {
      if (file.required) {
        report.messages.push_back(diag::make(codes::kMissingFile, "required package file " + file.path + " is missing"));
      }
      continue;
    }
    if (is_layout_generator(file.generator)) {
      layout_path = file.path;
      check_layout(profile, folder, file, o, report);
    } else if (file.generator == Generator::verilog_gl) {
      check_gate_level(profile, folder, file, o, report);
    }
  }
  check_metadata(profile, folder, o, layout_path, report);
}

}  // namespace

std::optional<diag::Diagnostic> check_top_rule(const ProgramProfile& profile, const std::string& top,
                                               const std::string& metadata_top) {
  const TopRule& rule = profile.top;
  bool ok = !top.empty();
  std::string expected;
  switch (rule.kind) {
    case TopRule::Kind::literal:
      ok = ok && std::find(rule.literals.begin(), rule.literals.end(), top) != rule.literals.end();
      for (const std::string& l : rule.literals) {
        expected += (expected.empty() ? "" : " or ") + l;
      }
      break;
    case TopRule::Kind::pattern:
      ok = ok && glob_match(rule.pattern, top);
      expected = "a name matching " + rule.pattern;
      break;
    case TopRule::Kind::from_field:
      ok = ok && (metadata_top.empty() || metadata_top == top);
      expected = rule.from_field + " \"" + metadata_top + "\"";
      break;
  }
  if (ok) {
    return std::nullopt;
  }
  return diag::make(codes::kTopRule, "top cell \"" + top + "\" breaks the " + profile.id + " top rule: expected " + expected);
}

ValidationReport validate_package(const ProgramProfile& profile, const fs::path& folder) {
  return validate_package(profile, folder, ValidateOptions{});
}

ValidationReport validate_package(const ProgramProfile& profile, const fs::path& folder,
                                  const ValidateOptions& options) {
  ValidateOptions o = options;
  infer_top(profile, folder, o);
  infer_ihp(profile, folder, o);
  ValidationReport report;
  report.top = o.top;
  const bool from_field = profile.top.kind == TopRule::Kind::from_field;
  if (auto rule = check_top_rule(profile, o.top, from_field ? metadata_top(profile, folder) : std::string{})) {
    report.messages.push_back(std::move(*rule));
  }
  auto files = expand_paths(profile, placeholders_of(profile, o));
  if (!files) {
    report.messages.push_back(files.error());
    return report;
  }
  check_files(profile, folder, files.value(), o, report);
  return report;
}

}  // namespace hefesto::tapeout::shuttle
