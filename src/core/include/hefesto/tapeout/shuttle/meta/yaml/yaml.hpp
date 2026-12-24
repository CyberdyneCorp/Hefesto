// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The bounded YAML subset that Tiny Tapeout's `info.yaml` uses, read into a
// node tree that keeps every scalar's source span, and written back with
// only the edited spans rewritten (capability tapeout-shuttle-packages,
// requirements "Tiny Tapeout metadata" and "Package input limits";
// docs/decisions/open-questions/TAPEOUT.md Q-TAPEOUT-23 and Q-TAPEOUT-24;
// openspec/changes/m13-tapeout-shuttle/design.md D6).
//
// The subset: block mappings and block sequences, plain, single-quoted and
// double-quoted one-line scalars, the empty flow collections `[]` and `{}`,
// comments, and an optional `---` / `...` around one document. Anchors,
// aliases, tags, other flow collections, a second document, block and
// multi-line scalars, complex keys, compact nested collections in a
// sequence item, directives and duplicate keys are refused. The limits
// apply in both magic-compat modes (the reader takes no compat setting).
//
// Owner: META (openspec/changes/m13-tapeout-shuttle/design.md D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::tapeout::shuttle::yaml {

/// Q-TAPEOUT-24: `info.yaml` at most 256 KiB, 4 096 lines of at most 4 096
/// bytes (line end excluded), collections nested at most 16 deep (the root
/// collection is depth 1).
struct Limits {
  std::size_t max_bytes = 256U * 1024U;
  std::size_t max_lines = 4096;
  std::size_t max_line_bytes = 4096;
  std::size_t max_depth = 16;
};

enum class NodeKind : std::uint8_t { null, scalar, mapping, sequence };
enum class ScalarStyle : std::uint8_t { plain, single_quoted, double_quoted };

/// A byte range [begin, end) of the source text.
struct Span {
  std::size_t begin = 0;
  std::size_t end = 0;

  friend bool operator==(const Span&, const Span&) = default;
};

/// A value to store with Document::set. Strings, integers and booleans;
/// integers and booleans are written plain.
struct Scalar {
  enum class Type : std::uint8_t { string, integer, boolean };
  Type type = Type::string;
  std::string text;
  std::int64_t integer = 0;
  bool boolean = false;

  static Scalar string(std::string_view value) { return {Type::string, std::string{value}, 0, false}; }
  static Scalar of(std::int64_t value) { return {Type::integer, {}, value, false}; }
  static Scalar of(bool value) { return {Type::boolean, {}, 0, value}; }
};

/// One node. A mapping keeps its keys in file order in `keys`, with the
/// value of keys[i] in children[i]; a sequence keeps its items in
/// `children`. A null node is an empty or `~`/`null` value; a plain
/// `null` keeps its text in `value`.
struct Node {
  NodeKind kind = NodeKind::null;
  /// Decoded text of a scalar (or of a plain null such as `~`).
  std::string value;
  ScalarStyle style = ScalarStyle::plain;
  /// A scalar's (or written null's) token in the source, quotes included.
  /// An empty null value has an empty span just after its `:` or `-`.
  Span span;
  /// 1-based source line of the node (0 for a node added by set()).
  std::size_t line = 0;
  /// Column of the entries of a block mapping or sequence.
  std::size_t indent = 0;
  /// `[]` or `{}`: an empty flow collection.
  bool flow = false;
  /// Offset after which a key appended by set() is inserted (end of the
  /// mapping's last content line, before its line end).
  std::size_t append_at = 0;
  /// Mapping entries present in the source; later ones were added by set().
  std::size_t source_entries = 0;
  /// set() changed this scalar: the writer replaces `span` with its text.
  bool edited = false;
  std::vector<std::string> keys;
  std::vector<Node> children;

  /// The value of `key` in a mapping, or nullptr.
  [[nodiscard]] const Node* find(std::string_view key) const noexcept;
  [[nodiscard]] Node* find(std::string_view key) noexcept;

  /// YAML 1.1 resolution as PyYAML's safe_load applies it to plain
  /// scalars; quoted scalars are always strings.
  [[nodiscard]] bool is_null() const noexcept;
  [[nodiscard]] bool is_string() const noexcept;
  [[nodiscard]] std::optional<bool> as_bool() const noexcept;
  [[nodiscard]] std::optional<std::int64_t> as_int() const noexcept;
};

using Path = std::vector<std::string>;

class Document {
 public:
  Document() = default;
  Document(std::string source, Node root) : source_(std::move(source)), root_(std::move(root)) {}

  [[nodiscard]] const std::string& source() const noexcept { return source_; }
  [[nodiscard]] const Node& root() const noexcept { return root_; }

  /// The node at `path` (mapping keys from the root), or nullptr.
  [[nodiscard]] const Node* get(const Path& path) const noexcept;

  /// Stores `value` at `path`. The parent of the last key must be a block
  /// mapping; an existing scalar or null value is replaced in place, a new
  /// key is appended at the end of the mapping with its indentation. A
  /// collection value is not replaced. TAPEOUT-SHUTTLE-220 on failure.
  diag::Status set(const Path& path, const Scalar& value);
  diag::Status set(const Path& path, std::string_view value) { return set(path, Scalar::string(value)); }
  diag::Status set(const Path& path, const char* value) { return set(path, Scalar::string(value)); }

  /// True when set() changed something since the document was read.
  [[nodiscard]] bool edited() const noexcept { return edited_; }

 private:
  std::string source_;
  Node root_;
  bool edited_ = false;
};

/// Reads the subset. The first limit exceeded or construct refused is the
/// error (TAPEOUT-SHUTTLE-201..212), with its 1-based source line.
[[nodiscard]] diag::Outcome<Document> parse(std::string_view text, const Limits& limits = {});

/// The scalar a text value is stored as (`shuttle metadata set`, `shuttle
/// export -set`, the wizard; Q-TAPEOUT-334): the existing value's type is
/// kept. Replacing a plain boolean (or a new key, or a null), `true`/`false`
/// is a boolean; replacing a plain integer (or a new key, or a null), a
/// decimal integer written as its value prints (optional `-`, at most 18
/// digits, no leading zero) is an integer; both are written plain, so that
/// PyYAML reads them as tt-support-tools expects. Anything else, and every
/// value replacing a quoted or plain string, is a string ("007" stays
/// "007").
[[nodiscard]] Scalar typed_scalar(const Node* existing, std::string_view text);

/// The document's text: the source unchanged when nothing was edited;
/// otherwise the source with each edited scalar's span replaced and each
/// added key inserted, every other byte kept.
[[nodiscard]] std::string write(const Document& document);

}  // namespace hefesto::tapeout::shuttle::yaml
