// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Program profile sources (capability tapeout-shuttle-packages "Program
// profile format", "Shuttle export command" `shuttle profiles`; Q-TAPEOUT-22;
// design D4, D5). A source serves validated profiles; failing ones are
// reported once, through diagnostics(), and never listed.
//
// Sources: BuiltinProfileSource (the profiles embedded in the core),
// ProjectProfileSource (<project>/shuttle/profiles/*.json). The catalog
// source arrives with the PDK catalog's `programs` index (round 3).
//
// Owner: PROFILE.

#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::pdk {
class Catalog;
}  // namespace hefesto::pdk

namespace hefesto::tapeout::shuttle {

/// Where a profile comes from, in increasing priority for equal versions
/// (Q-TAPEOUT-22: project, then catalog, then built-in).
enum class ProfileOrigin : std::uint8_t { builtin, catalog, project };

/// "built-in", "catalog" or "project" (the `shuttle profiles` source column).
[[nodiscard]] std::string_view origin_name(ProfileOrigin origin) noexcept;

/// What `shuttle profiles` lists for one profile.
struct ProfileRef {
  std::string id;
  std::uint32_t version = 0;
  std::string title;
  std::string pdk;                   // the PDK variants, comma-separated
  std::vector<std::string> aliases;
  ProfileOrigin origin = ProfileOrigin::builtin;
  std::string location;              // file path or embedded asset name, for display
  std::string verified;              // verification.last_confirmed

  friend bool operator==(const ProfileRef&, const ProfileRef&) = default;
};

/// The reference shown for `profile` served from `origin` at `location`.
[[nodiscard]] ProfileRef make_ref(const ProgramProfile& profile, ProfileOrigin origin, std::string location);

class ProfileSource {
 public:
  ProfileSource() = default;
  ProfileSource(const ProfileSource&) = delete;
  ProfileSource& operator=(const ProfileSource&) = delete;
  ProfileSource(ProfileSource&&) = delete;
  ProfileSource& operator=(ProfileSource&&) = delete;
  virtual ~ProfileSource() = default;

  /// The valid profiles of this source, sorted by id.
  [[nodiscard]] virtual std::vector<ProfileRef> list() const = 0;
  /// The profile with this id (not alias); TAPEOUT-SHUTTLE-113 when absent.
  [[nodiscard]] virtual diag::Outcome<ProgramProfile> load(std::string_view id) const = 0;
  /// Every profile this source refused or skipped, each reported once.
  [[nodiscard]] virtual const std::vector<diag::Diagnostic>& diagnostics() const noexcept = 0;
};

/// A source holding its profiles in memory, loaded once at construction.
class LoadedProfileSource : public ProfileSource {
 public:
  [[nodiscard]] std::vector<ProfileRef> list() const override;
  [[nodiscard]] diag::Outcome<ProgramProfile> load(std::string_view id) const override;
  [[nodiscard]] const std::vector<diag::Diagnostic>& diagnostics() const noexcept override { return diagnostics_; }

 protected:
  LoadedProfileSource() = default;
  /// Reads, validates and keeps one document, or records why it was refused
  /// (the diagnostic's location is `location`). A second profile with an id
  /// already held is kept only when its version is higher; the other one is
  /// ignored with a TAPEOUT-SHUTTLE-117 warning (Q-TAPEOUT-22, -106).
  void add_document(std::string_view json, ProfileOrigin origin, const std::string& location,
                    const pdk::Catalog* catalog);
  void report(diag::Diagnostic diagnostic) { diagnostics_.push_back(std::move(diagnostic)); }

 private:
  struct Entry {
    ProgramProfile profile;
    ProfileRef ref;
  };
  std::vector<Entry> entries_;  // sorted by id
  std::vector<diag::Diagnostic> diagnostics_;
};

/// The built-in profiles embedded in the core at configure time
/// (assets/tapeout/shuttle/profiles/*.json), origin `built-in`.
class BuiltinProfileSource final : public LoadedProfileSource {
 public:
  explicit BuiltinProfileSource(const pdk::Catalog* catalog = nullptr);
};

/// The project's own profiles: `<project_dir>/shuttle/profiles/*.json`, in
/// file-name order, origin `project`. At most `max_files` files are read
/// (Q-TAPEOUT-24: 64); the rest are ignored with one TAPEOUT-SHUTTLE-112
/// warning. A file larger than the profile size limit is refused without
/// being read in full. A missing folder is an empty source.
class ProjectProfileSource final : public LoadedProfileSource {
 public:
  static constexpr std::size_t kMaxFiles = 64;
  /// The folder listing stops after this many `*.json` entries (a bounded
  /// scan of a folder of any size); more are reported as "more than 4096".
  static constexpr std::size_t kMaxListed = 4096;

  explicit ProjectProfileSource(const std::filesystem::path& project_dir, const pdk::Catalog* catalog = nullptr,
                                std::size_t max_files = kMaxFiles);

 private:
  void read_file(const std::filesystem::path& file, const pdk::Catalog* catalog);
};

/// The names of the embedded built-in profile documents and their JSON text.
struct EmbeddedProfile {
  std::string_view name;  // file name, e.g. "tinytapeout-sky130A.json"
  std::string_view json;
};
[[nodiscard]] std::vector<EmbeddedProfile> embedded_profiles();

}  // namespace hefesto::tapeout::shuttle
