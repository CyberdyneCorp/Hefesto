// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Helpers shared by the LVS readers (read_common.hpp).
//
// Owner: LVSREAD.

#include "lvs/read/read_common.hpp"

#include <array>
#include <charconv>
#include <filesystem>
#include <optional>

#include "hefesto/lvs/net/names.hpp"
#include "hefesto/lvs/read/codes.hpp"

namespace hefesto::lvs::read {

namespace {

std::string strip_quotes(std::string_view raw) {
  const auto is_quote = [](char c) { return c == '\'' || c == '"' || c == '`'; };
  while (!raw.empty() && is_quote(raw.front())) {
    raw.remove_prefix(1);
  }
  while (!raw.empty() && is_quote(raw.back())) {
    raw.remove_suffix(1);
  }
  return std::string{raw};
}

bool is_high(unsigned char c) noexcept {
  return c >= 0x80;
}

bool is_continuation(unsigned char c) noexcept {
  return c >= 0x80 && c <= 0xBF;
}

/// The bounds of the second byte after lead byte `lead` (RFC 3629), and the
/// sequence length; length 0 when `lead` starts no sequence.
struct LeadRule {
  std::size_t length = 0;
  unsigned char low = 0x80;
  unsigned char high = 0xBF;
};

LeadRule lead_rule(unsigned char lead) noexcept {
  if (lead >= 0xC2 && lead <= 0xDF) {
    return {2, 0x80, 0xBF};
  }
  if (lead == 0xE0) {
    return {3, 0xA0, 0xBF};
  }
  if (lead == 0xED) {
    return {3, 0x80, 0x9F};
  }
  if (lead >= 0xE1 && lead <= 0xEF) {
    return {3, 0x80, 0xBF};
  }
  if (lead == 0xF0) {
    return {4, 0x90, 0xBF};
  }
  if (lead >= 0xF1 && lead <= 0xF3) {
    return {4, 0x80, 0xBF};
  }
  if (lead == 0xF4) {
    return {4, 0x80, 0x8F};
  }
  return {};
}

/// The length of the well-formed UTF-8 sequence at `pos`, or 0.
std::size_t utf8_sequence(std::string_view text, std::size_t pos) noexcept {
  const LeadRule rule = lead_rule(static_cast<unsigned char>(text[pos]));
  if (rule.length == 0 || pos + rule.length > text.size()) {
    return 0;
  }
  const auto second = static_cast<unsigned char>(text[pos + 1]);
  if (second < rule.low || second > rule.high) {
    return 0;
  }
  for (std::size_t k = 2; k < rule.length; ++k) {
    if (!is_continuation(static_cast<unsigned char>(text[pos + k]))) {
      return 0;
    }
  }
  return rule.length;
}

/// Bytes of 0x80 and above that are not part of a well-formed UTF-8
/// sequence.
std::size_t stray_high_bytes(std::string_view token) noexcept {
  std::size_t count = 0;
  std::size_t pos = 0;
  while (pos < token.size()) {
    if (!is_high(static_cast<unsigned char>(token[pos]))) {
      ++pos;
      continue;
    }
    const std::size_t length = utf8_sequence(token, pos);
    count += length == 0 ? 1 : 0;
    pos += length == 0 ? 1 : length;
  }
  return count;
}

}  // namespace

diag::Outcome<std::string> include_path(const ReadOptions& options, std::string_view including_file,
                                        std::uint32_t line, std::string_view raw) {
  std::string name = strip_quotes(raw);
  if (name.starts_with('~')) {
    const auto slash = name.find('/');
    const std::string user = name.substr(1, slash == std::string::npos ? std::string::npos : slash - 1);
    const auto home = options.home_directory ? options.home_directory(user) : std::nullopt;
    if (!home) {
      return diag::make(read_codes::kPathUnreadable,
                        "cannot expand '~" + user + "' in include path '" + name + "' on this platform",
                        diag::SourceLocation{std::string{including_file}, line});
    }
    return *home + (slash == std::string::npos ? std::string{} : name.substr(slash));
  }
  const std::filesystem::path path{name};
  if (path.is_absolute()) {
    return name;
  }
  return (std::filesystem::path{std::string{including_file}}.parent_path() / path).string();
}

std::string format_number(double value) {
  std::array<char, 64> buffer{};
  const auto result =
      std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::general, 15);
  return std::string{buffer.data(), result.ptr};
}

bool looks_binary(std::string_view token, bool netgen_compat) noexcept {
  std::size_t high = 0;
  for (const char c : token) {
    high += is_high(static_cast<unsigned char>(c)) ? std::size_t{1} : std::size_t{0};
  }
  if (high == 0) {
    return false;
  }
  if (netgen_compat) {
    high = stray_high_bytes(token);
  }
  return high > 0 && token.size() < 4 * high;
}

bool numbered_ports(const Cell& cell) {
  if (cell.ports.size() == 1 && cell.ports.front().proxy) {
    return true;
  }
  for (std::size_t i = 0; i < cell.ports.size(); ++i) {
    if (cell.ports[i].name != std::to_string(i + 1)) {
      return false;
    }
  }
  return true;
}

std::string duplicate_name(const NetlistDb& db, const std::string& name, FileNumber file) {
  for (std::size_t k = 0;; ++k) {
    std::string renamed = name + "[[" + std::to_string(k) + "]]";
    if (!db.find_cell_exact(renamed, file)) {
      return renamed;
    }
  }
}

PlaceholderReplacement::PlaceholderReplacement(const NetlistDb& db, CellId placeholder)
    : cell_(placeholder), by_position_(numbered_ports(db.cells.at(placeholder))) {
  for (const auto& port : db.cells.at(placeholder).ports) {
    old_ports_.push_back(port.name);
  }
  for (std::size_t owner = 0; owner < db.cells.size(); ++owner) {
    const auto& instances = db.cells[owner].instances;
    for (std::size_t i = 0; i < instances.size(); ++i) {
      if (instances[i].cell == placeholder) {
        instances_.emplace_back(static_cast<CellId>(owner), i);
      }
    }
  }
}

void PlaceholderReplacement::finish(NetlistDb& db) const {
  const Cell& definition = db.cells.at(cell_);
  // source[j]: the old position whose connection goes to new port j.
  std::vector<std::optional<std::size_t>> source(definition.ports.size());
  for (std::size_t j = 0; j < definition.ports.size(); ++j) {
    for (std::size_t old = 0; old < old_ports_.size() && !source[j]; ++old) {
      const bool same = by_position_ ? old == j
                                     : names_equal(old_ports_[old], definition.ports[j].name,
                                                   definition.flags.case_insensitive);
      if (same) {
        source[j] = old;
      }
    }
  }
  for (const auto& [owner, index] : instances_) {
    auto& instance = db.cells.at(owner).instances.at(index);
    std::vector<NetId> connections(source.size(), kNoNet);
    for (std::size_t j = 0; j < source.size(); ++j) {
      if (source[j] && *source[j] < instance.connections.size()) {
        connections[j] = instance.connections[*source[j]];
      }
    }
    instance.connections = std::move(connections);
  }
}

void clear_definition(Cell& cell) {
  cell.ports.clear();
  cell.clear_nets();
  cell.instances.clear();
  cell.properties.clear();
  cell.flags.placeholder = false;
}

}  // namespace hefesto::lvs::read
