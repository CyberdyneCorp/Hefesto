// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the block manifest (tasks.md 3.1, 3.2 replace them).
//
// Owner: BLOCK.

#include "hefesto/digital/block/manifest/manifest.hpp"

#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

std::string_view representation_name(Representation r) noexcept {
  return r == Representation::full ? "full" : "abstract";
}

std::optional<Representation> parse_representation(std::string_view text) noexcept {
  if (text == "full") {
    return Representation::full;
  }
  if (text == "abstract") {
    return Representation::abstract;
  }
  return std::nullopt;
}

std::string_view extraction_name(Extraction e) noexcept {
  return e == Extraction::transistor ? "transistor" : "abstract";
}

std::string_view source_kind_name(SourceKind k) noexcept {
  switch (k) {
    case SourceKind::run:
      return "run";
    case SourceKind::macro:
      return "macro";
    case SourceKind::files:
      break;
  }
  return "files";
}

const ViewEntry* Manifest::view(std::string_view id) const {
  const auto it = views.find(std::string{id});
  return it == views.end() ? nullptr : &it->second;
}

std::vector<const ViewFile*> Manifest::all_files() const {
  return {};
}

diag::Outcome<Manifest> parse_manifest(std::string_view /*text*/, const ManifestLimits& /*limits*/) {
  return not_implemented("digital::parse_manifest");
}

std::string write_manifest(const Manifest& /*manifest*/) {
  return {};
}

bool is_block_name(std::string_view /*name*/) noexcept {
  return false;
}

diag::Status check_block_name(std::string_view /*name*/) {
  return not_implemented("digital::check_block_name");
}

bool is_corner_key(std::string_view /*key*/) noexcept {
  return false;
}

std::string corner_folder(std::string_view key) {
  return std::string{key};
}

diag::Status check_corner_keys(std::string_view /*view*/, const std::vector<std::string>& /*keys*/) {
  return not_implemented("digital::check_corner_keys");
}

bool is_safe_relative_path(std::string_view /*path*/) noexcept {
  return false;
}

diag::Status check_manifest_paths(const Manifest& /*manifest*/, const platform::Path& /*block_dir*/) {
  return not_implemented("digital::check_manifest_paths");
}

}  // namespace hefesto::digital
