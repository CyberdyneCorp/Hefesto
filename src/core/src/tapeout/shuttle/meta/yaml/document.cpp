// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// yaml::Node accessors, Document::set and the round-trip writer
// (Q-TAPEOUT-23; openspec/changes/m13-tapeout-shuttle/design.md D6): an
// unedited document writes back byte-identical; an edit rewrites only the
// edited scalar's span; a new key is inserted after its mapping's last line
// with the mapping's indentation.
//
// Owner: META.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "tapeout/shuttle/meta/yaml/scalar.hpp"

namespace hefesto::tapeout::shuttle::yaml {

namespace {

template <typename N>
N* find_in(N& node, std::string_view key) noexcept {
  if (node.kind != NodeKind::mapping) {
    return nullptr;
  }
  const auto it = std::find(node.keys.begin(), node.keys.end(), key);
  return it == node.keys.end() ? nullptr : &node.children[static_cast<std::size_t>(it - node.keys.begin())];
}

std::string joined(const Path& path) {
  std::string out;
  for (const auto& key : path) {
    out += out.empty() ? "" : ".";
    out += key;
  }
  return out;
}

/// A C0 control character other than tab, or DEL: what the scanner refuses.
bool has_refused_control(std::string_view text) noexcept {
  return std::any_of(text.begin(), text.end(), [](char c) {
    const auto u = static_cast<unsigned char>(c);
    return (u < 0x20U && c != '\t') || u == 0x7FU;
  });
}

diag::Diagnostic set_error(const Path& path, std::string_view why) {
  return diag::make("TAPEOUT-SHUTTLE-220", "info.yaml: cannot set `" + joined(path) + "`: " + std::string{why});
}

ScalarStyle style_of(std::string_view token) noexcept {
  if (token.starts_with('"')) {
    return ScalarStyle::double_quoted;
  }
  return token.starts_with('\'') ? ScalarStyle::single_quoted : ScalarStyle::plain;
}

std::string text_of(const Scalar& value) {
  switch (value.type) {
    case Scalar::Type::integer: return std::to_string(value.integer);
    case Scalar::Type::boolean: return value.boolean ? "true" : "false";
    case Scalar::Type::string: break;
  }
  return value.text;
}

/// Stores `value` in `node` (scalar or null). `token` is the text the
/// writer emits for it; the node's style follows the token.
void store(Node& node, const Scalar& value) {
  const std::string token = detail::format_value(value, node.kind == NodeKind::scalar ? node.style : ScalarStyle::plain);
  node.kind = NodeKind::scalar;
  node.style = style_of(token);
  node.value = text_of(value);
  node.edited = true;
}

struct Edit {
  std::size_t begin = 0;
  std::size_t end = 0;
  std::string text;
};

/// The token the writer emits for an edited or added scalar node.
std::string token_of(const Node& node) {
  if (node.style == ScalarStyle::plain) {
    return node.value;
  }
  Scalar value = Scalar::string(node.value);
  return detail::format_value(value, node.style);
}

/// The line end of the source line that ends at `at` (CRLF or LF); at the
/// end of a file without a final line end, the first line end of the file.
std::string_view line_end_at(std::string_view source, std::size_t at) noexcept {
  if (at < source.size()) {
    return source[at] == '\r' ? "\r\n" : "\n";
  }
  const std::size_t lf = source.find('\n');
  return lf != std::string_view::npos && lf > 0 && source[lf - 1] == '\r' ? "\r\n" : "\n";
}

void collect(std::string_view source, const Node& node, std::vector<Edit>& edits);

void collect_added(std::string_view source, const Node& mapping, std::vector<Edit>& edits) {
  // Q-TAPEOUT-108: an added line takes the line end of the line it follows,
  // so a CRLF file stays CRLF.
  const std::string_view eol = line_end_at(source, mapping.append_at);
  std::string text;
  for (std::size_t i = mapping.source_entries; i < mapping.keys.size(); ++i) {
    text += eol;
    text.append(mapping.indent, ' ');
    text += detail::format_key(mapping.keys[i]) + ": " + token_of(mapping.children[i]);
  }
  if (!text.empty()) {
    edits.push_back({mapping.append_at, mapping.append_at, std::move(text)});
  }
}

void collect(std::string_view source, const Node& node, std::vector<Edit>& edits) {
  if (node.edited) {
    const bool empty = node.span.begin == node.span.end;
    edits.push_back({node.span.begin, node.span.end, (empty ? " " : "") + token_of(node)});
  }
  const std::size_t sourced = node.kind == NodeKind::mapping ? node.source_entries : node.children.size();
  for (std::size_t i = 0; i < sourced; ++i) {
    collect(source, node.children[i], edits);
  }
  if (node.kind == NodeKind::mapping) {
    collect_added(source, node, edits);
  }
}

}  // namespace

const Node* Node::find(std::string_view key) const noexcept {
  return find_in(*this, key);
}

Node* Node::find(std::string_view key) noexcept {
  return find_in(*this, key);
}

bool Node::is_null() const noexcept {
  return kind == NodeKind::null;
}

bool Node::is_string() const noexcept {
  if (kind != NodeKind::scalar) {
    return false;
  }
  return style != ScalarStyle::plain || (!as_bool().has_value() && !as_int().has_value());
}

std::optional<bool> Node::as_bool() const noexcept {
  if (kind != NodeKind::scalar || style != ScalarStyle::plain) {
    return std::nullopt;
  }
  return detail::resolve_bool(value);
}

std::optional<std::int64_t> Node::as_int() const noexcept {
  if (kind != NodeKind::scalar || style != ScalarStyle::plain) {
    return std::nullopt;
  }
  return detail::resolve_int(value);
}

const Node* Document::get(const Path& path) const noexcept {
  const Node* node = &root_;
  for (const auto& key : path) {
    node = node->find(key);
    if (node == nullptr) {
      return nullptr;
    }
  }
  return node;
}

diag::Status Document::set(const Path& path, const Scalar& value) {
  if (path.empty()) {
    return set_error(path, "the path is empty");
  }
  // Q-TAPEOUT-108: never write a value the reader would refuse (control
  // characters other than tab, Q-TAPEOUT-103 (f)).
  if (value.type == Scalar::Type::string && has_refused_control(value.text)) {
    return set_error(path, "the value holds a control character");
  }
  Node* parent = &root_;
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    parent = parent->find(path[i]);
    if (parent == nullptr) {
      return set_error(path, "`" + path[i] + "` is not present");
    }
  }
  if (parent->kind != NodeKind::mapping || parent->flow) {
    return set_error(path, "its parent is not a block mapping");
  }
  if (Node* existing = parent->find(path.back())) {
    if (existing->kind == NodeKind::mapping || existing->kind == NodeKind::sequence) {
      return set_error(path, "it holds a collection");
    }
    store(*existing, value);
  } else {
    Node added;
    store(added, value);
    added.style = style_of(detail::format_value(value, value.type == Scalar::Type::string
                                                           ? ScalarStyle::double_quoted
                                                           : ScalarStyle::plain));
    parent->keys.push_back(path.back());
    parent->children.push_back(std::move(added));
  }
  edited_ = true;
  return diag::Done{};
}

namespace {

std::optional<std::int64_t> decimal_integer(std::string_view text) {
  const std::string_view digits = text.starts_with('-') ? text.substr(1) : text;
  if (digits.empty() || digits.size() > 18 ||
      !std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; })) {
    return std::nullopt;
  }
  return std::stoll(std::string{text});
}

}  // namespace

namespace {

/// What a plain scalar's text reads as, for typed_scalar.
enum class PlainType : std::uint8_t { none, boolean, integer, text };

bool is_boolean(std::string_view text) {
  return text == "true" || text == "false";
}

/// A decimal integer written as its value prints: no leading zero or `+`,
/// so "007" stays text and keeps its zeros.
std::optional<std::int64_t> canonical_integer(std::string_view text) {
  const std::optional<std::int64_t> value = decimal_integer(text);
  if (!value || std::to_string(*value) != text) {
    return std::nullopt;
  }
  return value;
}

PlainType existing_type(const Node* existing) {
  if (existing == nullptr || existing->kind == NodeKind::null) {
    return PlainType::none;
  }
  if (existing->kind != NodeKind::scalar || existing->style != ScalarStyle::plain) {
    return PlainType::text;
  }
  if (is_boolean(existing->value)) {
    return PlainType::boolean;
  }
  return decimal_integer(existing->value) ? PlainType::integer : PlainType::text;
}

}  // namespace

Scalar typed_scalar(const Node* existing, std::string_view text) {
  const PlainType was = existing_type(existing);
  if ((was == PlainType::none || was == PlainType::boolean) && is_boolean(text)) {
    return Scalar::of(text == "true");
  }
  if (was == PlainType::none || was == PlainType::integer) {
    if (const auto value = canonical_integer(text)) {
      return Scalar::of(*value);
    }
  }
  return Scalar::string(text);
}

std::string write(const Document& document) {
  const std::string& source = document.source();
  if (!document.edited()) {
    return source;
  }
  std::vector<Edit> edits;
  collect(source, document.root(), edits);
  std::stable_sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) { return a.begin < b.begin; });
  std::string out;
  out.reserve(source.size() + 64);
  std::size_t cursor = 0;
  for (const Edit& edit : edits) {
    out.append(source, cursor, edit.begin - cursor);
    out += edit.text;
    cursor = edit.end;
  }
  out.append(source, cursor, std::string::npos);
  return out;
}

}  // namespace hefesto::tapeout::shuttle::yaml
