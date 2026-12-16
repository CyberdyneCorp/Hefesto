// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugin importers and exporters by format id (see format_registry.hpp).
// Owner: IO (openspec/changes/m13-plugins design D3, D11).

#include "hefesto/plugin/io/format_registry.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "hefesto/plugin/bridge/args.hpp"
#include "hefesto/plugin/io/codes.hpp"

namespace hefesto::plugin::io {

namespace {

constexpr std::array<BuiltinFormat, 6> kBuiltins = {{
    {"magic", "Magic layout", ".mag", "load", "save"},
    {"gds", "GDSII stream", ".gds .gds2 .gdsii .strm", "gds read", "gds write"},
    {"oasis", "OASIS", ".oas .oasis", "oasis read", "oasis write"},
    {"cif", "Caltech Intermediate Form", ".cif", "cif read", "cif write"},
    {"lef", "LEF", ".lef", "lef read", "lef write"},
    {"def", "DEF", ".def", "def read", "def write"},
}};

bool lower_alnum(char c) noexcept {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

// `<name>` of a format id: [a-z][a-z0-9_-]{0,47}.
bool valid_format_name(std::string_view name) noexcept {
  constexpr std::size_t kMaxName = 48;
  if (name.empty() || name.size() > kMaxName || name.front() < 'a' || name.front() > 'z') {
    return false;
  }
  return std::all_of(name.begin(), name.end(), [](char c) { return lower_alnum(c) || c == '_' || c == '-'; });
}

// An extension: a dot and 1-16 of [a-z0-9_-].
bool valid_extension(std::string_view ext) noexcept {
  constexpr std::size_t kMaxExtension = 17;
  if (ext.size() < 2 || ext.size() > kMaxExtension || ext.front() != '.') {
    return false;
  }
  return std::all_of(ext.begin() + 1, ext.end(), [](char c) { return lower_alnum(c) || c == '_' || c == '-'; });
}

hefesto::diag::Diagnostic bad_format(std::string_view id, std::string text) {
  return hefesto::diag::make(codes::kBadFormat, "format \"" + std::string{id.substr(0, 64)} + "\": " + std::move(text));
}

hefesto::diag::Diagnostic limit(std::string text) {
  return hefesto::diag::make(codes::kRegistrationLimit, std::move(text));
}

hefesto::diag::Status validate_strings(const FormatInfo& info) {
  if (info.id.size() > kMaxDescriptorStringBytes || info.display_name.size() > kMaxDescriptorStringBytes) {
    return limit("a format descriptor string is longer than 4 KiB");
  }
  if (info.extensions.size() > kMaxExtensionsPerFormat) {
    return hefesto::diag::make(codes::kBadFormat, "format \"" + info.id.substr(0, 64) +
                                                      "\" declares more than 32 extensions");  // Q-PLUGIN-36
  }
  if (std::any_of(info.extensions.begin(), info.extensions.end(),
                  [](const std::string& e) { return e.size() > kMaxDescriptorStringBytes; })) {
    return limit("a format descriptor string is longer than 4 KiB");
  }
  return hefesto::diag::Done{};
}

bool claims(std::string_view extensions, std::string_view ext) noexcept {
  std::size_t start = 0;
  while (start < extensions.size()) {
    const std::size_t end = std::min(extensions.find(' ', start), extensions.size());
    if (extensions.substr(start, end - start) == ext) {
      return true;
    }
    start = end + 1;
  }
  return false;
}

template <typename Map>
std::vector<FormatInfo> infos(const Map& map) {
  std::vector<FormatInfo> out;
  out.reserve(map.size());
  for (const auto& [id, entry] : map) {
    out.push_back(entry.info);
  }
  return out;  // std::map: sorted by id
}

template <typename Map>
std::size_t count_prefix(const Map& map, std::string_view prefix) {
  return static_cast<std::size_t>(
      std::count_if(map.begin(), map.end(), [&](const auto& item) { return item.second.prefix == prefix; }));
}

template <typename Map>
void erase_prefix(Map& map, std::string_view prefix) {
  std::erase_if(map, [&](const auto& item) { return item.second.prefix == prefix; });
}

}  // namespace

std::string_view data_kind_name(DataKind kind) noexcept {
  constexpr std::array<std::string_view, 4> kNames = {"layout", "schematic", "netlist", "other"};
  return kNames.at(static_cast<std::size_t>(kind));
}

std::span<const BuiltinFormat> builtin_formats() noexcept {
  return kBuiltins;
}

const BuiltinFormat* find_builtin_format(std::string_view id) noexcept {
  const auto* it = std::find_if(kBuiltins.begin(), kBuiltins.end(), [&](const BuiltinFormat& f) { return f.id == id; });
  return it == kBuiltins.end() ? nullptr : it;
}

hefesto::diag::Status FormatRegistry::validate(std::string_view prefix, const FormatInfo& info) {
  if (auto strings = validate_strings(info); !strings.ok()) {
    return strings;
  }
  const std::string expected = std::string{prefix} + ".";
  if (info.id.size() <= expected.size() || info.id.compare(0, expected.size(), expected) != 0 ||
      !valid_format_name(std::string_view{info.id}.substr(expected.size()))) {
    return bad_format(info.id, "the id must be \"" + expected + "<name>\" with <name> matching [a-z][a-z0-9_-]{0,47}");
  }
  if (info.display_name.empty() || !bridge::valid_utf8_without_nul(info.display_name)) {
    return bad_format(info.id, "the display name must be non-empty UTF-8 text without NUL");
  }
  for (const std::string& ext : info.extensions) {
    if (!valid_extension(ext)) {
      return bad_format(info.id, "extension \"" + ext.substr(0, 32) + "\" is not a dot and 1-16 of [a-z0-9_-]");
    }
  }
  return hefesto::diag::Done{};
}

std::size_t FormatRegistry::count_of(std::string_view prefix, Direction direction) const {
  return direction == Direction::import ? count_prefix(importers_, prefix) : count_prefix(exporters_, prefix);
}

hefesto::diag::Status FormatRegistry::add_importer(std::string_view prefix, FormatInfo info, ImportFn run) {
  if (count_of(prefix, Direction::import) >= kMaxImportersPerPlugin) {
    return limit("plugin \"" + std::string{prefix} + "\" already registered 64 importers");
  }
  if (auto valid = validate(prefix, info); !valid.ok()) {
    return valid;
  }
  if (importers_.contains(info.id)) {
    return hefesto::diag::make(codes::kDuplicateFormat, "importer \"" + info.id + "\" is already registered");
  }
  std::string id = info.id;
  importers_.emplace(std::move(id), Importer{std::string{prefix}, std::move(info), std::move(run)});
  return hefesto::diag::Done{};
}

hefesto::diag::Status FormatRegistry::add_exporter(std::string_view prefix, FormatInfo info, ExportFn run,
                                                   bool command_thread) {
  if (count_of(prefix, Direction::export_) >= kMaxExportersPerPlugin) {
    return limit("plugin \"" + std::string{prefix} + "\" already registered 64 exporters");
  }
  if (auto valid = validate(prefix, info); !valid.ok()) {
    return valid;
  }
  if (exporters_.contains(info.id)) {
    return hefesto::diag::make(codes::kDuplicateFormat, "exporter \"" + info.id + "\" is already registered");
  }
  std::string id = info.id;
  exporters_.emplace(std::move(id), Exporter{std::string{prefix}, std::move(info), std::move(run), command_thread});
  return hefesto::diag::Done{};
}

void FormatRegistry::remove(std::string_view prefix) {
  erase_prefix(importers_, prefix);
  erase_prefix(exporters_, prefix);
}

const FormatRegistry::Importer* FormatRegistry::find_importer(std::string_view id) const {
  const auto it = importers_.find(id);
  return it == importers_.end() ? nullptr : &it->second;
}

const FormatRegistry::Exporter* FormatRegistry::find_exporter(std::string_view id) const {
  const auto it = exporters_.find(id);
  return it == exporters_.end() ? nullptr : &it->second;
}

std::vector<FormatInfo> FormatRegistry::list(Direction direction) const {
  return direction == Direction::import ? infos(importers_) : infos(exporters_);
}

std::vector<FormatChoice> FormatRegistry::for_extension(std::string_view extension, Direction direction) const {
  std::vector<FormatChoice> out;
  for (const BuiltinFormat& f : kBuiltins) {
    if (claims(f.extensions, extension)) {
      const std::string_view command = direction == Direction::import ? f.read_command : f.write_command;
      out.push_back(FormatChoice{std::string{f.id}, std::string{f.display_name}, true, std::string{command}});
    }
  }
  for (const FormatInfo& info : list(direction)) {
    if (std::find(info.extensions.begin(), info.extensions.end(), extension) != info.extensions.end()) {
      out.push_back(FormatChoice{info.id, info.display_name, false, {}});
    }
  }
  return out;
}

}  // namespace hefesto::plugin::io
