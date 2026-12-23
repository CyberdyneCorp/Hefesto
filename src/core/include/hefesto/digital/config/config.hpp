// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// LibreLane configuration documents (capability digital-flow-run
// "Configuration editor", "Design directory and configuration file";
// openspec/changes/m10-digital-flow design D4, D8; Q-DIGITAL-8, -28, -18).
//
// A ConfigDocument reads JSON or the YAML subset of Q-DIGITAL-28 with a
// span-keeping reader: every value remembers the bytes it came from. An edit
// replaces only the span of the edited value (inserted keys go at the end of
// their mapping) and the document is read again, so spans always describe
// the current text. YAML keeps every untouched byte, comments included. JSON
// is written with four-space indentation, LF and one trailing LF: whitespace
// between tokens is normalized while the source text of every value and key
// that was not edited (number spelling, string escapes, preprocessor
// expressions) is copied byte for byte. A YAML file with a construct outside
// the subset (anchors, aliases, tags, multi-line scalars, several documents,
// nested or multi-line flow collections, complex keys, a carriage return
// inside a line, which YAML reads as a line break) and every legacy Tcl
// configuration open read-only with DIGITAL-CONFIG-028 naming the line and
// the construct; they stay launchable. Limits (Q-DIGITAL-18): 16 MiB, nesting
// depth 64, 100,000 keys; at a limit the read stops with the limit code of
// ConfigLimits (DIGITAL-RUN-018 for the editor, DIGITAL-BLOCK-018 for block
// import). Native code: no magic-compat branch (design D5).
//
// Owner: CONFIG.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/limits.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::config {

/// Codes raised by Q-DIGITAL rows of round 2 (docs/diagnostics/codes/digital.md).
inline constexpr std::string_view kConfigNoKey = "DIGITAL-CONFIG-057";   // Q-DIGITAL-57
inline constexpr std::string_view kDesignExists = "DIGITAL-CONFIG-058";  // Q-DIGITAL-58

enum class ConfigFormat : std::uint8_t { json, yaml, tcl };

/// The format of a configuration file by extension (.json, .yaml, .yml, .tcl).
[[nodiscard]] std::optional<ConfigFormat> config_format(const platform::Path& path);

/// The reading limits of Q-DIGITAL-18 and the code raised at one.
struct ConfigLimits {
  std::uint64_t bytes = 16 * kMiB;
  std::size_t depth = 64;
  std::size_t keys = 100'000;
  std::string_view limit_code = "DIGITAL-RUN-018";

  /// The configuration limits of the block-import limits (DIGITAL-BLOCK-018).
  [[nodiscard]] static ConfigLimits for_block_import(const Limits& limits);
};

/// A byte range [begin, end) of the document text.
struct Span {
  std::size_t begin = 0;
  std::size_t end = 0;

  friend bool operator==(const Span&, const Span&) = default;
};

enum class NodeKind : std::uint8_t { null, boolean, number, string, list, mapping };

/// One value of a configuration. Readers fill the source fields; values
/// built by callers (to set or insert) leave `sourced` false and are written
/// in the document's syntax.
struct ConfigNode {
  NodeKind kind = NodeKind::null;
  /// Scalars: a string's decoded text; a number's, boolean's or null's
  /// spelling as written (or "true"/"false"/"null" for built values).
  std::string text;
  /// List items, or mapping members in document order (each with `key`).
  std::vector<ConfigNode> items;
  /// Mapping members only: the decoded key.
  std::string key;

  // --- source information (parsed documents) ---------------------------------
  bool sourced = false;
  Span span;                 // the value's bytes (a block collection: its first to last byte)
  Span key_span;             // a mapping member's key bytes
  std::size_t after_key = 0; // YAML: just after the member's `:` (or the item's `-`)
  bool block = false;        // YAML: a block mapping or sequence (not flow, not a scalar)
  std::size_t indent = 0;    // YAML block collections: the column of their entries
  std::size_t line = 0;      // 1-based line of the value

  [[nodiscard]] bool is_scalar() const noexcept { return kind != NodeKind::list && kind != NodeKind::mapping; }
  /// The member `name` (the last one when a key repeats, Q-DIGITAL-62), or nullptr.
  [[nodiscard]] const ConfigNode* member(std::string_view name) const;

  [[nodiscard]] static ConfigNode null_value();
  [[nodiscard]] static ConfigNode boolean(bool value);
  /// `spelling` must be a JSON number (checked by is_json_number).
  [[nodiscard]] static ConfigNode number(std::string spelling);
  [[nodiscard]] static ConfigNode string(std::string text);
  [[nodiscard]] static ConfigNode list(std::vector<ConfigNode> items = {});
  [[nodiscard]] static ConfigNode mapping();
  /// Appends (or replaces, when the key exists: its last occurrence) a mapping member.
  ConfigNode& set_member(std::string name, ConfigNode value);
};

/// True when `text` is a JSON number (RFC 8259).
[[nodiscard]] bool is_json_number(std::string_view text) noexcept;

/// A path of mapping keys from the top level ({"pdk::sky130*", "FP_CORE_UTIL"}).
using ConfigPath = std::vector<std::string>;

class ConfigDocument {
 public:
  /// Reads `text`. JSON and YAML whose top level is not a mapping, and text
  /// that is not JSON or YAML, fail with DIGITAL-CONFIG-001; a limit fails
  /// with `limits.limit_code`. Tcl and YAML outside the subset succeed
  /// read-only (read_only_reason()).
  [[nodiscard]] static diag::Outcome<ConfigDocument> parse(std::string_view text, ConfigFormat format,
                                                           const ConfigLimits& limits = {});

  [[nodiscard]] ConfigFormat format() const noexcept { return format_; }
  /// DIGITAL-CONFIG-028 naming the line and construct (or the Tcl format)
  /// when the document cannot be edited; nullopt otherwise.
  [[nodiscard]] const std::optional<diag::Diagnostic>& read_only_reason() const noexcept { return read_only_; }
  [[nodiscard]] bool read_only() const noexcept { return read_only_.has_value(); }

  /// The top-level mapping; nullptr when read-only.
  [[nodiscard]] const ConfigNode* root() const noexcept;
  /// The value at `path` (the last occurrence of a repeated key), or nullptr.
  [[nodiscard]] const ConfigNode* get(const ConfigPath& path) const;
  /// The source bytes of a node of this document (empty for a built node).
  [[nodiscard]] std::string_view source(const ConfigNode& node) const;
  /// The text the document holds now (YAML and Tcl: the file bytes; JSON:
  /// the source before normalization).
  [[nodiscard]] const std::string& text() const noexcept { return text_; }

  /// Replaces the value at `path`, or inserts it at the end of its mapping
  /// when the last key is missing (every earlier key must exist and name a
  /// mapping). Fails with DIGITAL-CONFIG-028 when read-only, DIGITAL-CONFIG-003
  /// when a parent is not a dictionary, or the limit code when the edited
  /// document passes a limit; on failure the document is unchanged.
  [[nodiscard]] diag::Status set(const ConfigPath& path, const ConfigNode& value);
  /// Inserts `key` at the end of the mapping at `mapping` ({} = the top
  /// level); an existing key has its value replaced in place instead.
  [[nodiscard]] diag::Status insert(const ConfigPath& mapping, const std::string& key, const ConfigNode& value);

  /// The text to save: YAML and Tcl as held; JSON normalized (Q-DIGITAL-8).
  [[nodiscard]] std::string to_text() const;

 private:
  ConfigDocument() = default;
  [[nodiscard]] diag::Status reparse(std::string text);
  [[nodiscard]] diag::Status replace_value(const ConfigNode& old, const ConfigNode& value, bool in_flow);
  [[nodiscard]] std::size_t indent_of(const ConfigNode& member) const;
  [[nodiscard]] diag::Status append_member(const ConfigPath& mapping, const ConfigNode& parent, const std::string& key,
                                           const ConfigNode& value);

  ConfigFormat format_ = ConfigFormat::json;
  ConfigLimits limits_;
  std::string text_;
  std::optional<ConfigNode> root_;
  std::optional<diag::Diagnostic> read_only_;
};

/// Reads the configuration file `path` (its size checked before it is read).
[[nodiscard]] diag::Outcome<ConfigDocument> load_config(platform::FileSystem& fs, const platform::Path& path,
                                                        const ConfigLimits& limits = {});
/// Writes `doc.to_text()` to `path` atomically; refuses a read-only document.
[[nodiscard]] diag::Status save_config(platform::FileSystem& fs, const platform::Path& path,
                                       const ConfigDocument& doc);

/// The Tcl rendering of a value for scripts: a scalar's text (null: ""), a
/// list as a Tcl list, a mapping as a key/value list.
[[nodiscard]] std::string tcl_text(const ConfigNode& node);

}  // namespace hefesto::digital::config
