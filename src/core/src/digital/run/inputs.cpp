// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Input hashing of the reproducibility record (run/records.hpp; Q-DIGITAL-35):
// the `dir::` paths of the configuration text, single-component globs,
// regular files only.
//
// Owner: RUN.

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>
#include <system_error>

#include "digital/run/json_detail.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/run/records.hpp"
#include "hefesto/pdk/manager.hpp"

namespace hefesto::digital::run {

namespace {

constexpr std::string_view kDirPrefix = "dir::";

bool word_char(char c) noexcept {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool token_end(char c) noexcept {
  return c == '"' || c == '\'' || c == ',' || c == ']' || c == '}' || c == ' ' || c == '\t' || c == '\r' ||
         c == '\n' || c == '#';
}

/// Every `dir::<path>` of the text whose `dir::` is not part of a longer
/// word (`pdk_dir::` is LibreLane's PDK prefix, not a design path).
std::set<std::string> dir_patterns(std::string_view text) {
  std::set<std::string> out;
  for (std::size_t at = text.find(kDirPrefix); at != std::string_view::npos; at = text.find(kDirPrefix, at + 1)) {
    if (at > 0 && word_char(text[at - 1])) {
      continue;
    }
    std::size_t end = at + kDirPrefix.size();
    while (end < text.size() && !token_end(text[end])) {
      ++end;
    }
    if (end > at + kDirPrefix.size()) {
      out.emplace(text.substr(at + kDirPrefix.size(), end - at - kDirPrefix.size()));
    }
  }
  return out;
}

bool has_glob(std::string_view s) noexcept {
  return s.find_first_of("*?[") != std::string_view::npos;
}

bool class_match(std::string_view pattern, std::size_t& p, char c) noexcept {
  std::size_t i = p + 1;
  const bool negate = i < pattern.size() && (pattern[i] == '!' || pattern[i] == '^');
  i += negate ? 1 : 0;
  bool matched = false;
  bool first = true;
  for (; i < pattern.size() && (first || pattern[i] != ']'); ++i, first = false) {
    if (i + 2 < pattern.size() && pattern[i + 1] == '-' && pattern[i + 2] != ']') {
      matched = matched || (c >= pattern[i] && c <= pattern[i + 2]);
      i += 2;
    } else {
      matched = matched || c == pattern[i];
    }
  }
  if (i >= pattern.size()) {
    return c == '[';  // no closing bracket: a literal '['
  }
  p = i;
  return matched != negate;
}

struct Expansion {
  std::vector<platform::Path> paths;  // design-relative
  std::vector<std::string> skipped;
};

/// The children of `dir` matching one pattern component.
std::vector<std::string> matching_children(platform::FileSystem& fs, const platform::Path& dir,
                                           std::string_view component) {
  std::vector<std::string> out;
  const auto entries = fs.list(dir);
  if (!entries) {
    return out;
  }
  for (const platform::Path& entry : entries.value()) {
    const std::string name = entry.filename().string();
    if (glob_match(component, name)) {
      out.push_back(name);
    }
  }
  return out;
}

bool escapes(const platform::Path& rel) {
  const platform::Path normal = rel.lexically_normal();
  return normal.empty() || rel.is_absolute() || *normal.begin() == "..";
}

/// Expands `pattern` (design-relative) one component at a time.
diag::Status expand(platform::FileSystem& fs, const platform::Path& design_dir, std::string_view pattern,
                    const RunLimits& limits, Expansion& out) {
  const platform::Path rel{std::string{pattern}};
  if (escapes(rel)) {
    out.skipped.emplace_back(pattern);
    return diag::Done{};
  }
  std::vector<platform::Path> current{platform::Path{}};
  for (const platform::Path& part : rel.lexically_normal()) {
    std::vector<platform::Path> next;
    for (const platform::Path& base : current) {
      if (!has_glob(part.string())) {
        next.push_back(base / part);
        continue;
      }
      for (const std::string& name : matching_children(fs, design_dir / base, part.string())) {
        next.push_back(base / name);
      }
    }
    current = std::move(next);
    if (current.size() + out.paths.size() > limits.input_files) {
      return detail::limit_reached("dir:: inputs of the configuration", "files", limits.input_files);
    }
  }
  out.paths.insert(out.paths.end(), current.begin(), current.end());
  return diag::Done{};
}

/// A regular file inside the design directory (symbolic links and
/// directories are skipped; a missing file is ignored).
enum class Kind : std::uint8_t { file, skipped, missing };

Kind classify_path(platform::FileSystem& fs, const platform::Path& design_dir, const platform::Path& rel) {
  const platform::Path full = design_dir / rel;
  std::error_code ec;
  const auto status = std::filesystem::symlink_status(full, ec);
  if (!ec && std::filesystem::is_symlink(status)) {
    return Kind::skipped;
  }
  // A symbolic link on the way (a linked folder) must not lead outside.
  const platform::Path real = std::filesystem::weakly_canonical(full, ec);
  const platform::Path root = std::filesystem::weakly_canonical(design_dir, ec);
  if (escapes(real.lexically_relative(root))) {
    return Kind::skipped;
  }
  if (!fs.exists(full)) {
    return Kind::missing;
  }
  return fs.list(full) ? Kind::skipped : Kind::file;  // a listable path is a directory
}

}  // namespace

namespace {

// The pattern element at `q` (`?`, a class or a character) against `c`; a
// class advances `q` to its closing bracket.
bool element_matches(std::string_view pattern, std::size_t& q, char c) noexcept {
  const char e = pattern[q];
  if (e == '?') {
    return true;
  }
  return e == '[' ? class_match(pattern, q, c) : e == c;
}

}  // namespace

bool glob_match(std::string_view pattern, std::string_view name) noexcept {
  if (!name.empty() && name.front() == '.' && (pattern.empty() || pattern.front() != '.')) {
    return false;
  }
  std::size_t p = 0;
  std::size_t n = 0;
  std::size_t star = std::string_view::npos;
  std::size_t resume = 0;
  while (n < name.size()) {
    if (p < pattern.size() && pattern[p] == '*') {
      star = p++;
      resume = n;
      continue;
    }
    std::size_t q = p;
    if (p < pattern.size() && element_matches(pattern, q, name[n])) {
      p = q + 1;
      ++n;
    } else if (star != std::string_view::npos) {
      p = star + 1;
      n = ++resume;
    } else {
      return false;
    }
  }
  while (p < pattern.size() && pattern[p] == '*') {
    ++p;
  }
  return p == pattern.size();
}

diag::Outcome<InputHashes> hash_inputs(std::string_view config_text, const platform::Path& design_dir,
                                       platform::FileSystem& fs, const RunLimits& limits) {
  Expansion expansion;
  for (const std::string& pattern : dir_patterns(config_text)) {
    if (auto expanded = expand(fs, design_dir, pattern, limits, expansion); !expanded) {
      return expanded.error();
    }
  }
  InputHashes out;
  std::set<std::string> skipped(expansion.skipped.begin(), expansion.skipped.end());
  for (const platform::Path& rel : expansion.paths) {
    const std::string key = rel.generic_string();
    const Kind kind = classify_path(fs, design_dir, rel);
    if (kind == Kind::skipped) {
      skipped.insert(key);
      continue;
    }
    if (kind == Kind::missing || out.files.contains(key)) {
      continue;
    }
    const auto size = fs.size(design_dir / rel);
    if (size && size.value() > limits.input_file_bytes) {
      return detail::limit_reached("input " + key, "bytes", limits.input_file_bytes);
    }
    const auto data = fs.read_at_most(design_dir / rel, to_size(limits.input_file_bytes));
    if (data) {
      out.files.emplace(key, pdk::sha256_hex(data.value()));
    }
  }
  out.skipped.assign(skipped.begin(), skipped.end());
  return out;
}

}  // namespace hefesto::digital::run
