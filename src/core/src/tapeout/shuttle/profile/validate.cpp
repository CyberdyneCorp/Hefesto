// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Profile validation (capability tapeout-shuttle-packages "Program profile
// format", "Package input limits"; Q-TAPEOUT-24); see validate.hpp.
//
// Owner: PROFILE.

#include "hefesto/tapeout/shuttle/profile/validate.hpp"

#include <algorithm>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/pdk/catalog.hpp"
#include "hefesto/tapeout/shuttle/profile/codes.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = profile_codes;

diag::Diagnostic path_error(std::string_view path, const std::string& rule) {
  std::string shown;
  for (const char c : path) {
    shown += c == '\0' ? std::string{"\\0"} : std::string(1, c);
  }
  return diag::make(codes::kPackagePath, "package path \"" + shown + "\" refused: " + rule);
}

/// The rule a single segment breaks, or empty.
std::string segment_rule(std::string_view segment, const PackagePathLimits& limits) {
  if (segment.empty()) {
    return "empty segment";
  }
  if (segment == "." || segment == "..") {
    return "'" + std::string{segment} + "' segment";
  }
  if (segment.size() > limits.max_segment_bytes) {
    return "a segment is longer than " + std::to_string(limits.max_segment_bytes) + " bytes";
  }
  return {};
}

/// The forbidden character `path` contains, described, or empty.
std::string character_rule(std::string_view path) {
  for (const char c : path) {
    if (c == '\0') {
      return "NUL character";
    }
    if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) {
      return "control character";  // a CR or LF would also split a MANIFEST.sha256 line
    }
    if (c == '\\') {
      return "backslash";
    }
    if (c == ':') {
      return "colon";
    }
  }
  return {};
}

diag::Status check_pdk(const PdkRule& pdk, const pdk::Catalog& catalog) {
  const pdk::Family* family = catalog.find_family(pdk.family);
  if (family == nullptr) {
    return diag::make(codes::kPdk, "PDK family \"" + pdk.family + "\" is not in the PDK catalog");
  }
  if (!family->manufacturable) {
    return diag::make(codes::kPdk, "PDK family \"" + pdk.family + "\" is not manufacturable");
  }
  if (pdk.variants.empty()) {
    return diag::make(codes::kPdk, "profile names no variant of PDK family \"" + pdk.family + "\"");
  }
  for (const std::string& variant : pdk.variants) {
    if (family->find_variant(variant) == nullptr) {
      return diag::make(codes::kPdk, "PDK variant \"" + variant + "\" is not a variant of \"" + pdk.family + "\"");
    }
  }
  return diag::Done{};
}

/// The rule a literal top rule breaks, or empty.
std::string literal_rule(const TopRule& top) {
  if (top.literals.empty()) {
    return "literal names no cell";
  }
  if (std::any_of(top.literals.begin(), top.literals.end(), [](const std::string& name) { return name.empty(); })) {
    return "literal has an empty cell name";
  }
  if (!top.default_name.empty() &&
      std::find(top.literals.begin(), top.literals.end(), top.default_name) == top.literals.end()) {
    return "default \"" + top.default_name + "\" is not one of the literal names";
  }
  return {};
}

diag::Status check_top(const TopRule& top) {
  const auto error = [](const std::string& what) { return diag::make(codes::kTopRule, "top rule: " + what); };
  switch (top.kind) {
    case TopRule::Kind::literal: {
      const std::string rule = literal_rule(top);
      return rule.empty() ? diag::Status{diag::Done{}} : diag::Status{error(rule)};
    }
    case TopRule::Kind::pattern:
      return top.pattern.empty() ? diag::Status{error("pattern is empty")} : diag::Status{diag::Done{}};
    case TopRule::Kind::from_field:
      return top.from_field.empty() ? diag::Status{error("from_field is empty")} : diag::Status{diag::Done{}};
  }
  return error("unknown form");
}

/// The first name of `names` seen twice, or empty.
std::string first_duplicate(const std::vector<std::string>& names) {
  std::set<std::string> seen;
  for (const std::string& name : names) {
    if (!seen.insert(name).second) {
      return name;
    }
  }
  return {};
}

diag::Status check_unique(const std::string& what, const std::vector<std::string>& names) {
  const std::string duplicate = first_duplicate(names);
  if (duplicate.empty()) {
    return diag::Done{};
  }
  return diag::make(codes::kDuplicate, what + " \"" + duplicate + "\" appears more than once");
}

diag::Status check_names(const ProgramProfile& profile) {
  std::vector<std::string> ids{profile.id};
  ids.insert(ids.end(), profile.aliases.begin(), profile.aliases.end());
  std::vector<std::string> slots;
  for (const Slot& slot : profile.slots) {
    slots.push_back(slot.name);
  }
  std::vector<std::string> checks;
  for (const CheckItem& check : profile.checks) {
    checks.push_back(check.id);
  }
  std::vector<std::string> paths;
  for (const PackageEntry& entry : profile.package) {
    paths.push_back(entry.path);
  }
  for (auto [what, names] : {std::pair{"profile id or alias", &ids}, std::pair{"slot name", &slots},
                             std::pair{"check id", &checks}, std::pair{"package path", &paths}}) {
    if (auto status = check_unique(what, *names); !status) {
      return status;
    }
  }
  return diag::Done{};
}

diag::Status check_package(const std::vector<PackageEntry>& package, const PackagePathLimits& limits) {
  if (package.size() > limits.max_entries) {
    return diag::make(codes::kPackageEntries, "package entry limit exceeded: " + std::to_string(package.size()) +
                                                  " entries, at most " + std::to_string(limits.max_entries));
  }
  for (const PackageEntry& entry : package) {
    if (auto status = check_package_path(entry.path, limits); !status) {
      return status;
    }
    if (entry.source) {
      if (auto status = check_package_path(*entry.source, limits); !status) {
        return status;
      }
    }
  }
  return diag::Done{};
}

diag::Status check_header(const ProgramProfile& profile) {
  if (profile.id.empty()) {
    return diag::make(codes::kSchema, "profile member /id: empty");
  }
  if (profile.version == 0) {
    return diag::make(codes::kSchema, "profile member /version: expected a positive integer");
  }
  return diag::Done{};
}

}  // namespace

diag::Status check_package_path(std::string_view path, const PackagePathLimits& limits) {
  if (path.empty()) {
    return path_error(path, "empty path");
  }
  if (path.front() == '/') {
    return path_error(path, "absolute path");
  }
  if (const std::string rule = character_rule(path); !rule.empty()) {
    return path_error(path, rule);
  }
  if (path.size() > limits.max_path_bytes) {
    return path_error(path, "longer than " + std::to_string(limits.max_path_bytes) + " bytes");
  }
  std::size_t start = 0;
  while (start <= path.size()) {
    const std::size_t end = std::min(path.find('/', start), path.size());
    if (const std::string rule = segment_rule(path.substr(start, end - start), limits); !rule.empty()) {
      return path_error(path, rule);
    }
    start = end + 1;
  }
  return diag::Done{};
}

diag::Status validate_profile(const ProgramProfile& profile, const pdk::Catalog* catalog,
                              const PackagePathLimits& limits) {
  static const pdk::Catalog kBuiltin = pdk::Catalog::builtin();
  const pdk::Catalog& pdks = catalog != nullptr ? *catalog : kBuiltin;
  for (const auto& check : {check_header(profile), check_pdk(profile.pdk, pdks), check_top(profile.top),
                            check_package(profile.package, limits), check_names(profile)}) {
    if (!check) {
      return check;
    }
  }
  return diag::Done{};
}

}  // namespace hefesto::tapeout::shuttle
