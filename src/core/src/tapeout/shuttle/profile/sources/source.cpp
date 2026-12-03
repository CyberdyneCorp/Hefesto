// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Profile sources held in memory (Q-TAPEOUT-22); see sources/source.hpp.
//
// Owner: PROFILE.

#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/tapeout/shuttle/profile/codes.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/validate.hpp"

namespace hefesto::tapeout::shuttle {

namespace codes = profile_codes;

std::string_view origin_name(ProfileOrigin origin) noexcept {
  switch (origin) {
    case ProfileOrigin::builtin:
      return "built-in";
    case ProfileOrigin::catalog:
      return "catalog";
    case ProfileOrigin::project:
      return "project";
  }
  return "built-in";
}

ProfileRef make_ref(const ProgramProfile& profile, ProfileOrigin origin, std::string location) {
  ProfileRef ref;
  ref.id = profile.id;
  ref.version = profile.version;
  ref.title = profile.title;
  for (const std::string& variant : profile.pdk.variants) {
    ref.pdk += (ref.pdk.empty() ? "" : ",") + variant;
  }
  ref.aliases = profile.aliases;
  ref.origin = origin;
  ref.location = std::move(location);
  ref.verified = profile.verification.last_confirmed;
  return ref;
}

std::vector<ProfileRef> LoadedProfileSource::list() const {
  std::vector<ProfileRef> out;
  out.reserve(entries_.size());
  for (const Entry& entry : entries_) {
    out.push_back(entry.ref);
  }
  return out;
}

diag::Outcome<ProgramProfile> LoadedProfileSource::load(std::string_view id) const {
  const auto it =
      std::find_if(entries_.begin(), entries_.end(), [id](const Entry& entry) { return entry.profile.id == id; });
  if (it == entries_.end()) {
    return diag::make(codes::kNotFound, "no program profile \"" + std::string{id} + "\"");
  }
  return it->profile;
}

void LoadedProfileSource::add_document(std::string_view json, ProfileOrigin origin, const std::string& location,
                                       const pdk::Catalog* catalog) {
  auto profile = read_profile(json);
  if (!profile) {
    diag::Diagnostic error = profile.error();
    error.location = diag::SourceLocation{location, 0};
    report(std::move(error));
    return;
  }
  if (auto valid = validate_profile(profile.value(), catalog); !valid) {
    diag::Diagnostic error = valid.error();
    error.location = diag::SourceLocation{location, 0};
    report(std::move(error));
    return;
  }
  const std::string& id = profile.value().id;
  const auto at = std::lower_bound(entries_.begin(), entries_.end(), id,
                                   [](const Entry& entry, const std::string& key) { return entry.profile.id < key; });
  ProfileRef ref = make_ref(profile.value(), origin, location);
  if (at == entries_.end() || at->profile.id != id) {
    entries_.insert(at, Entry{std::move(profile).value(), std::move(ref)});
    return;
  }
  // Q-TAPEOUT-22, -106: the highest version of an id wins inside one source
  // too; on equal versions the file read first (file-name order) is kept.
  const bool replaces = profile.value().version > at->profile.version;
  const ProfileRef& kept = replaces ? ref : at->ref;
  const ProfileRef& shadowed = replaces ? at->ref : ref;
  report(diag::make(codes::kShadowed,
                    "profile " + id + " version " + std::to_string(shadowed.version) + " in " + shadowed.location +
                        " is ignored: version " + std::to_string(kept.version) + " in " + kept.location + " is used",
                    diag::SourceLocation{shadowed.location, 0}));
  if (replaces) {
    *at = Entry{std::move(profile).value(), std::move(ref)};
  }
}

}  // namespace hefesto::tapeout::shuttle
