// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Values of the configuration editor written in JSON and YAML (readers.hpp;
// Q-DIGITAL-8, -62, -63), the shared diagnostics of the readers and the
// ConfigNode helpers. JSON follows Python's `json.dump(indent=4)` layout,
// which is how LibreLane's example configurations are written: four spaces,
// `", "`-free item separators, `": "` after keys, `[]` and `{}` for empty
// containers. A sourced scalar or key is copied from its span byte for byte.
// YAML writes scalars plain when they read back as the same value and
// double-quoted otherwise; lists of scalars in flow style; mappings and
// lists of collections in block style, so a written value stays inside the
// subset of Q-DIGITAL-28.
//
// Owner: CONFIG.

#include <cstdio>
#include <string>

#include "digital/config/readers.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/pcell/framework/tcl_list.hpp"

namespace hefesto::digital::config {

// --- ConfigNode --------------------------------------------------------------------

const ConfigNode* ConfigNode::member(std::string_view name) const {
  if (kind != NodeKind::mapping) {
    return nullptr;
  }
  for (auto it = items.rbegin(); it != items.rend(); ++it) {
    if (it->key == name) {
      return &*it;
    }
  }
  return nullptr;
}

ConfigNode ConfigNode::null_value() {
  ConfigNode n;
  n.text = "null";
  return n;
}

ConfigNode ConfigNode::boolean(bool value) {
  ConfigNode n;
  n.kind = NodeKind::boolean;
  n.text = value ? "true" : "false";
  return n;
}

ConfigNode ConfigNode::number(std::string spelling) {
  ConfigNode n;
  n.kind = NodeKind::number;
  n.text = std::move(spelling);
  return n;
}

ConfigNode ConfigNode::string(std::string text) {
  ConfigNode n;
  n.kind = NodeKind::string;
  n.text = std::move(text);
  return n;
}

ConfigNode ConfigNode::list(std::vector<ConfigNode> items) {
  ConfigNode n;
  n.kind = NodeKind::list;
  n.items = std::move(items);
  return n;
}

ConfigNode ConfigNode::mapping() {
  ConfigNode n;
  n.kind = NodeKind::mapping;
  return n;
}

ConfigNode& ConfigNode::set_member(std::string name, ConfigNode value) {
  value.key = std::move(name);
  // The last occurrence of a repeated key is the one read (member(), Q-DIGITAL-62).
  for (auto it = items.rbegin(); it != items.rend(); ++it) {
    if (it->key == value.key) {
      *it = std::move(value);
      return *it;
    }
  }
  items.push_back(std::move(value));
  return items.back();
}

namespace {

// The number of decimal digits of `s` from `i` (advanced past them).
std::size_t skip_digits(std::string_view s, std::size_t& i) noexcept {
  const std::size_t from = i;
  while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
    ++i;
  }
  return i - from;
}

// True when s[i] is `c` (and moves past it).
bool take(std::string_view s, std::size_t& i, char c) noexcept {
  if (i < s.size() && s[i] == c) {
    ++i;
    return true;
  }
  return false;
}

}  // namespace

bool is_json_number(std::string_view s) noexcept {
  std::size_t i = 0;
  (void)take(s, i, '-');
  if (!take(s, i, '0') && skip_digits(s, i) == 0) {
    return false;
  }
  if (take(s, i, '.') && skip_digits(s, i) == 0) {
    return false;
  }
  if (take(s, i, 'e') || take(s, i, 'E')) {
    if (!take(s, i, '+')) {
      (void)take(s, i, '-');
    }
    if (skip_digits(s, i) == 0) {
      return false;
    }
  }
  return i == s.size();
}

std::string tcl_text(const ConfigNode& node) {
  if (node.kind == NodeKind::null) {
    return {};
  }
  if (node.is_scalar()) {
    return node.text;
  }
  std::vector<std::string> parts;
  for (const ConfigNode& item : node.items) {
    if (node.kind == NodeKind::mapping) {
      parts.push_back(item.key);
    }
    parts.push_back(tcl_text(item));
  }
  return pcell::merge_tcl_list(parts);
}

namespace detail {

// --- diagnostics ----------------------------------------------------------------------

diag::Diagnostic parse_error(std::size_t line, const std::string& text) {
  return diag::make(codes::kConfigParse, "configuration line " + std::to_string(line) + ": " + text);
}

diag::Diagnostic limit_error(const ConfigLimits& limits, const std::string& what, std::size_t value,
                             std::size_t limit) {
  return diag::make(limits.limit_code, "configuration " + what + " " + std::to_string(value) +
                                           " exceeds the limit of " + std::to_string(limit));
}

diag::Diagnostic read_only_error(std::size_t line, const std::string& construct) {
  return diag::make(codes::kConfigReadOnly, "configuration line " + std::to_string(line) + ": " + construct +
                                                " is outside the supported YAML subset; the configuration is "
                                                "read-only and stays launchable");
}

std::size_t line_of(std::string_view text, std::size_t offset) noexcept {
  std::size_t line = 1;
  for (std::size_t i = 0; i < offset && i < text.size(); ++i) {
    if (text[i] == '\n') {
      ++line;
    }
  }
  return line;
}

// --- JSON -------------------------------------------------------------------------------

std::string json_quote(std::string_view text) {
  std::string out = "\"";
  for (const char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\t') {
      out += "\\t";
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char buffer[8];
      std::snprintf(buffer, sizeof buffer, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
      out += buffer;
    } else {
      out += c;
    }
  }
  return out + "\"";
}

namespace {

std::string_view span_text(std::string_view source, const Span& span) {
  return span.end <= source.size() && span.begin <= span.end ? source.substr(span.begin, span.end - span.begin)
                                                              : std::string_view{};
}

std::string json_scalar(const ConfigNode& node, std::string_view source) {
  if (node.sourced) {
    return std::string{span_text(source, node.span)};
  }
  return node.kind == NodeKind::string ? json_quote(node.text) : node.text;
}

std::string json_key(const ConfigNode& member, std::string_view source) {
  return member.sourced && member.key_span.end > member.key_span.begin ? std::string{span_text(source, member.key_span)}
                                                                       : json_quote(member.key);
}

}  // namespace

std::string render_json(const ConfigNode& node, std::string_view source, std::size_t indent) {
  if (node.is_scalar()) {
    return json_scalar(node, source);
  }
  const bool map = node.kind == NodeKind::mapping;
  if (node.items.empty()) {
    return map ? "{}" : "[]";
  }
  const std::string inner(indent + 4, ' ');
  std::string out = map ? "{" : "[";
  for (std::size_t i = 0; i < node.items.size(); ++i) {
    out += i == 0 ? "\n" : ",\n";
    out += inner;
    if (map) {
      out += json_key(node.items[i], source) + ": ";
    }
    out += render_json(node.items[i], source, indent + 4);
  }
  return out + "\n" + std::string(indent, ' ') + (map ? "}" : "]");
}

// --- YAML -------------------------------------------------------------------------------

namespace {

// Whether `s` written plain stays one scalar with the same text (its
// resolved type aside).
bool plain_shape_safe(std::string_view s, bool in_flow) {
  if (s.empty() || s.front() == ' ' || s.back() == ' ' || s.back() == ':') {
    return false;
  }
  if (std::string_view{"-?:,[]{}#&*!|>'\"%@`"}.find(s.front()) != std::string_view::npos) {
    return false;
  }
  if (s.find(": ") != std::string_view::npos || s.find(" #") != std::string_view::npos) {
    return false;
  }
  if (in_flow && s.find_first_of(",[]{}") != std::string_view::npos) {
    return false;
  }
  for (const char c : s) {
    if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) {
      return false;
    }
  }
  return true;
}

bool plain_safe(std::string_view s, bool in_flow) {
  return plain_shape_safe(s, in_flow) && yaml_plain_kind(s) == NodeKind::string;
}

// A JSON number in the form PyYAML's resolver reads as a number (Q-DIGITAL-62):
// a float with an exponent needs a dot and a signed exponent, so `1e-3`
// becomes `1.0e-3` and `2E5` becomes `2.0E+5`. Other numbers are unchanged.
std::string pyyaml_number(const std::string& json) {
  const std::size_t exp = json.find_first_of("eE");
  if (exp == std::string::npos || yaml_plain_kind(json) == NodeKind::number) {
    return json;
  }
  std::string mantissa = json.substr(0, exp);
  std::string exponent = json.substr(exp + 1);
  if (mantissa.find('.') == std::string::npos) {
    mantissa += ".0";
  }
  if (!exponent.empty() && exponent.front() != '+' && exponent.front() != '-') {
    exponent.insert(0, "+");
  }
  return mantissa + json[exp] + exponent;
}

}  // namespace

std::string yaml_scalar(const ConfigNode& node, std::string_view source, bool in_flow) {
  if (node.sourced) {
    const std::string_view raw = span_text(source, node.span);
    // A block-context plain scalar moved into a flow list must not split.
    const bool splits = in_flow && !raw.empty() && raw.front() != '"' && raw.front() != '\'' &&
                        raw.find_first_of(",[]{}") != std::string_view::npos;
    if (!splits) {
      return std::string{raw};
    }
  }
  if (node.kind == NodeKind::number) {
    return pyyaml_number(node.text);
  }
  if (node.kind != NodeKind::string) {
    return node.text;
  }
  return plain_safe(node.text, in_flow) ? node.text : json_quote(node.text);
}

std::string yaml_key(const ConfigNode& member, std::string_view source) {
  if (member.sourced && member.key_span.end > member.key_span.begin) {
    const std::string_view raw = span_text(source, member.key_span);
    // A plain key of a flow mapping rewritten in block style must still read
    // as that key: `-k` after a comma is a key, at a line start a list item.
    const bool quoted = raw.front() == '"' || raw.front() == '\'';
    if (quoted || plain_shape_safe(raw, false)) {
      return std::string{raw};
    }
  }
  return plain_safe(member.key, false) ? member.key : json_quote(member.key);
}

namespace {

bool flow_list(const ConfigNode& node) {
  if (node.kind != NodeKind::list) {
    return false;
  }
  for (const ConfigNode& item : node.items) {
    if (!item.is_scalar()) {
      return false;
    }
  }
  return true;
}

}  // namespace

std::string render_yaml_value(const ConfigNode& node, std::string_view source, std::size_t indent) {
  if (node.is_scalar()) {
    return " " + yaml_scalar(node, source, false);
  }
  if (node.items.empty()) {
    return node.kind == NodeKind::mapping ? " {}" : " []";
  }
  if (flow_list(node)) {
    std::string out = " [";
    for (std::size_t i = 0; i < node.items.size(); ++i) {
      out += (i == 0 ? "" : ", ") + yaml_scalar(node.items[i], source, true);
    }
    return out + "]";
  }
  const std::string inner(indent + 2, ' ');
  std::string out;
  for (const ConfigNode& item : node.items) {
    out += "\n" + inner;
    out += node.kind == NodeKind::mapping ? yaml_key(item, source) + ":" : "-";
    out += render_yaml_value(item, source, indent + 2);
  }
  return out;
}

}  // namespace detail

}  // namespace hefesto::digital::config
