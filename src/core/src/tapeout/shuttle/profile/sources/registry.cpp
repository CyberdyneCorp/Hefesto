// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The profile registry (Q-TAPEOUT-22); see sources/registry.hpp.
//
// Owner: PROFILE.

#include "hefesto/tapeout/shuttle/profile/sources/registry.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/tapeout/shuttle/profile/codes.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = profile_codes;

/// True when `candidate` beats `current`: a higher version, or the same
/// version from a higher-priority origin. Equal ones keep the earlier source.
bool beats(const ProfileRef& candidate, const ProfileRef& current) {
  if (candidate.version != current.version) {
    return candidate.version > current.version;
  }
  return static_cast<int>(candidate.origin) > static_cast<int>(current.origin);
}

}  // namespace

void ProfileRegistry::add(std::unique_ptr<ProfileSource> source) {
  if (source) {
    sources_.push_back(std::move(source));
  }
}

std::vector<ProfileRegistry::Winner> ProfileRegistry::winners() const {
  std::map<std::string, Winner> by_id;
  for (const auto& source : sources_) {
    for (ProfileRef& ref : source->list()) {
      const auto it = by_id.find(ref.id);
      if (it == by_id.end() || beats(ref, it->second.ref)) {
        std::string id = ref.id;
        by_id[id] = Winner{std::move(ref), source.get()};
      }
    }
  }
  std::vector<Winner> out;
  out.reserve(by_id.size());
  for (auto& [id, winner] : by_id) {
    out.push_back(std::move(winner));
  }
  return out;
}

std::vector<ProfileRef> ProfileRegistry::list() const {
  std::vector<ProfileRef> out;
  for (Winner& winner : winners()) {
    out.push_back(std::move(winner.ref));
  }
  return out;
}

diag::Outcome<ResolvedProfile> ProfileRegistry::find(std::string_view id_or_alias) const {
  const std::vector<Winner> all = winners();
  auto it = std::find_if(all.begin(), all.end(), [&](const Winner& w) { return w.ref.id == id_or_alias; });
  if (it == all.end()) {
    it = std::find_if(all.begin(), all.end(), [&](const Winner& w) {
      return std::find(w.ref.aliases.begin(), w.ref.aliases.end(), id_or_alias) != w.ref.aliases.end();
    });
  }
  if (it == all.end()) {
    return diag::make(codes::kNotFound, "no program profile \"" + std::string{id_or_alias} + "\"");
  }
  auto profile = it->source->load(it->ref.id);
  if (!profile) {
    return profile.error();
  }
  return ResolvedProfile{std::move(profile).value(), it->ref};
}

std::vector<diag::Diagnostic> ProfileRegistry::diagnostics() const {
  std::vector<diag::Diagnostic> out;
  for (const auto& source : sources_) {
    out.insert(out.end(), source->diagnostics().begin(), source->diagnostics().end());
  }
  const std::vector<Winner> all = winners();
  std::set<std::string> taken;
  for (const Winner& winner : all) {
    taken.insert(winner.ref.id);
  }
  for (const Winner& winner : all) {
    for (const std::string& alias : winner.ref.aliases) {
      if (!taken.insert(alias).second) {
        out.push_back(diag::make(codes::kAliasIgnored, "alias \"" + alias + "\" of profile " + winner.ref.id +
                                                           " is ignored: the name is already taken"));
      }
    }
  }
  return out;
}

ProfileRegistry default_registry(const std::filesystem::path& project_dir, const pdk::Catalog* catalog) {
  ProfileRegistry registry;
  registry.add(std::make_unique<BuiltinProfileSource>(catalog));
  if (!project_dir.empty()) {
    registry.add(std::make_unique<ProjectProfileSource>(project_dir, catalog));
  }
  return registry;
}

}  // namespace hefesto::tapeout::shuttle
