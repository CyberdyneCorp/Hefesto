// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The block manifest `blocks/<name>/block.json` (capability
// digital-flow-block-import "Block storage and manifest"; design D4, D6;
// Q-DIGITAL-13, -14). Reading parses with nlohmann/json under the manifest
// limit, then validates the grammar of the spec (member order is not
// required when reading; a member the grammar does not name is refused, as
// is a format version above kManifestVersion). Writing produces the exact
// text of the writing rules: members in grammar order, view entries and
// corner keys sorted by byte value, files in source order, two spaces per
// level, LF line ends and one final LF; `halo`, `extraction` and `checks`
// are written only when they differ from their defaults.
//
// Owner: BLOCK.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/limits.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital {

/// The manifest format version this build reads and writes.
inline constexpr int kManifestVersion = 1;
/// The manifest's file name inside a block folder.
inline constexpr std::string_view kManifestFile = "block.json";
/// The folder of the project that holds the blocks.
inline constexpr std::string_view kBlocksFolder = "blocks";
/// The longest block name, in bytes (Q-DIGITAL-13).
inline constexpr std::size_t kMaxBlockName = 128;

enum class Representation : std::uint8_t { abstract, full };
enum class Extraction : std::uint8_t { abstract, transistor };
enum class SourceKind : std::uint8_t { run, macro, files };

[[nodiscard]] std::string_view representation_name(Representation r) noexcept;
[[nodiscard]] std::optional<Representation> parse_representation(std::string_view text) noexcept;
[[nodiscard]] std::string_view extraction_name(Extraction e) noexcept;
[[nodiscard]] std::string_view source_kind_name(SourceKind k) noexcept;

struct PdkInfo {
  std::string name;
  std::string version;
  std::optional<std::string> scl;

  friend bool operator==(const PdkInfo&, const PdkInfo&) = default;
};

struct SourceInfo {
  SourceKind kind = SourceKind::files;
  std::string origin;  // the source path as given at import time (informative)
  std::optional<std::string> librelane_version;
  std::optional<std::string> run_tag;

  friend bool operator==(const SourceInfo&, const SourceInfo&) = default;
};

/// One stored file of a view.
struct ViewFile {
  std::string path;    // relative to the block folder, '/' separators
  std::string sha256;  // 64 lower-case hex digits
  std::uint64_t bytes = 0;

  friend bool operator==(const ViewFile&, const ViewFile&) = default;
};
using FileList = std::vector<ViewFile>;

/// One view: a plain file list, or a corner map (corner key -> files).
struct ViewEntry {
  bool cornered = false;
  FileList files;                          // when !cornered
  std::map<std::string, FileList> corners;  // when cornered; key kept as in the source

  friend bool operator==(const ViewEntry&, const ViewEntry&) = default;
};

/// One stored consistency-check finding ("Name and geometry consistency checks").
struct CheckFinding {
  int check = 0;        // 1..5
  bool error = false;   // severity: error or warning
  std::string message;

  friend bool operator==(const CheckFinding&, const CheckFinding&) = default;
};

/// The parsed manifest.
struct Manifest {
  int format_version = kManifestVersion;
  std::string name;
  Representation representation = Representation::full;
  PdkInfo pdk;
  SourceInfo source;
  std::map<std::string, ViewEntry> views;  // view id -> entry (byte order)
  std::string halo = "0";                  // microns, exact decimal text
  Extraction extraction = Extraction::abstract;
  std::vector<CheckFinding> checks;

  /// The view `id`, or nullptr.
  [[nodiscard]] const ViewEntry* view(std::string_view id) const;
  /// Every file of every view, in manifest order.
  [[nodiscard]] std::vector<const ViewFile*> all_files() const;

  friend bool operator==(const Manifest&, const Manifest&) = default;
};

/// Parses and validates manifest text (DIGITAL-BLOCK-002 on a grammar
/// violation, an unknown member or a newer version; DIGITAL-BLOCK-018 over
/// a limit; DIGITAL-BLOCK-013 for a bad name or corner key; DIGITAL-BLOCK-003
/// for an unsafe path).
[[nodiscard]] diag::Outcome<Manifest> parse_manifest(std::string_view text, const ManifestLimits& limits);
/// The exact manifest text of the writing rules.
[[nodiscard]] std::string write_manifest(const Manifest& manifest);

/// True when `name` is a Verilog simple identifier of at most 128 bytes
/// that is not a Verilog keyword (Q-DIGITAL-13).
[[nodiscard]] bool is_block_name(std::string_view name) noexcept;
/// DIGITAL-BLOCK-013 naming `name` when it is not a block name.
[[nodiscard]] diag::Status check_block_name(std::string_view name);
/// True when `key` is a non-empty corner key over `[A-Za-z0-9_.*-]`.
[[nodiscard]] bool is_corner_key(std::string_view key) noexcept;
/// The folder name of a corner key: every `*` replaced by `_`.
[[nodiscard]] std::string corner_folder(std::string_view key);
/// DIGITAL-BLOCK-013 when a key of `keys` is invalid or two map to the same
/// folder name (naming both keys).
[[nodiscard]] diag::Status check_corner_keys(std::string_view view, const std::vector<std::string>& keys);

/// True when `path` is relative, uses '/' separators and has no empty, `.`
/// or `..` segment (writing rules).
[[nodiscard]] bool is_safe_relative_path(std::string_view path) noexcept;
/// Path safety of every manifest path, checked before any view is read:
/// lexically safe, and inside `block_dir` after symlink resolution when the
/// path exists on the local disk. DIGITAL-BLOCK-003 naming the path.
[[nodiscard]] diag::Status check_manifest_paths(const Manifest& manifest, const platform::Path& block_dir);

}  // namespace hefesto::digital
