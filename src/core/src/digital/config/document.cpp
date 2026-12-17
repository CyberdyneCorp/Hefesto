// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ConfigDocument (config.hpp): reading, span edits and writing of LibreLane
// configurations (Q-DIGITAL-8, -28, -60, -63). Every edit is a splice of the
// current text followed by a fresh read, so spans always describe the text
// held and an edit that would produce an unreadable or over-limit document
// leaves the document unchanged.
//
// Owner: CONFIG.

#include <string>
#include <utility>

#include "digital/config/readers.hpp"
#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::config {

namespace {

using detail::render_json;
using detail::render_yaml_value;

diag::Diagnostic type_error(const ConfigPath& path, std::string_view what) {
  std::string name;
  for (const std::string& key : path) {
    name += (name.empty() ? "" : "/") + key;
  }
  return diag::make(codes::kConfigType, "configuration " + (name.empty() ? std::string{"top level"} : name) + ": " +
                                            std::string{what});
}

// The offset of the start of the line holding `offset`.
std::size_t line_start(std::string_view text, std::size_t offset) {
  const std::size_t eol = offset == 0 ? std::string_view::npos : text.rfind('\n', offset - 1);
  return eol == std::string_view::npos ? 0 : eol + 1;
}

// The members of `map` in block style with their keys at column 0.
std::string yaml_block_entries(const ConfigNode& map, std::string_view source) {
  std::string out;
  for (const ConfigNode& item : map.items) {
    out += (out.empty() ? "" : "\n") + detail::yaml_key(item, source) + ":" + render_yaml_value(item, source, 0);
  }
  return out;
}

std::string splice(std::string_view text, std::size_t begin, std::size_t end, std::string_view with) {
  std::string out{text.substr(0, begin)};
  out += with;
  out += text.substr(end);
  return out;
}

}  // namespace

std::optional<ConfigFormat> config_format(const platform::Path& path) {
  const std::string ext = path.extension().string();
  if (ext == ".json") {
    return ConfigFormat::json;
  }
  if (ext == ".yaml" || ext == ".yml") {
    return ConfigFormat::yaml;
  }
  if (ext == ".tcl") {
    return ConfigFormat::tcl;
  }
  return std::nullopt;
}

ConfigLimits ConfigLimits::for_block_import(const Limits& limits) {
  return ConfigLimits{limits.config_bytes, limits.config_depth, limits.config_keys, codes::kBlockLimit};
}

diag::Outcome<ConfigDocument> ConfigDocument::parse(std::string_view text, ConfigFormat format,
                                                    const ConfigLimits& limits) {
  if (text.size() > limits.bytes) {
    return detail::limit_error(limits, "file size in bytes", text.size(), limits.bytes);
  }
  ConfigDocument doc;
  doc.format_ = format;
  doc.limits_ = limits;
  doc.text_ = std::string{text};
  if (format == ConfigFormat::tcl) {
    doc.read_only_ = diag::make(codes::kConfigReadOnly,
                                "a Tcl configuration is read-only in the editor; it stays launchable");
    return doc;
  }
  auto read = format == ConfigFormat::json ? detail::read_json(text, limits) : detail::read_yaml(text, limits);
  if (!read) {
    return read.error();
  }
  if (read.value().read_only) {
    doc.read_only_ = std::move(read.value().read_only);
    return doc;
  }
  if (read.value().root.kind != NodeKind::mapping) {
    return detail::parse_error(read.value().root.line, "the top level is not a dictionary");
  }
  doc.root_ = std::move(read.value().root);
  return doc;
}

const ConfigNode* ConfigDocument::root() const noexcept {
  return root_ ? &*root_ : nullptr;
}

const ConfigNode* ConfigDocument::get(const ConfigPath& path) const {
  const ConfigNode* node = root();
  for (const std::string& key : path) {
    if (node == nullptr) {
      return nullptr;
    }
    node = node->member(key);
  }
  return node;
}

std::string_view ConfigDocument::source(const ConfigNode& node) const {
  if (!node.sourced || node.span.end > text_.size() || node.span.begin > node.span.end) {
    return {};
  }
  return std::string_view{text_}.substr(node.span.begin, node.span.end - node.span.begin);
}

diag::Status ConfigDocument::reparse(std::string text) {
  auto again = parse(text, format_, limits_);
  if (!again) {
    return again.error();
  }
  if (again.value().read_only_) {
    return *again.value().read_only_;
  }
  text_ = std::move(again.value().text_);
  root_ = std::move(again.value().root_);
  return diag::Done{};
}

diag::Status ConfigDocument::set(const ConfigPath& path, const ConfigNode& value) {
  if (read_only_) {
    return *read_only_;
  }
  if (path.empty()) {
    return type_error(path, "the top level must stay a dictionary");
  }
  const ConfigPath parent{path.begin(), path.end() - 1};
  if (parent.empty() || get(parent) != nullptr) {
    return insert(parent, path.back(), value);
  }
  return diag::make(kConfigNoKey, "configuration has no key " + parent.back());
}

diag::Status ConfigDocument::insert(const ConfigPath& mapping, const std::string& key, const ConfigNode& value) {
  if (read_only_) {
    return *read_only_;
  }
  const ConfigNode* parent = get(mapping);
  if (parent == nullptr || parent->kind != NodeKind::mapping) {
    return type_error(mapping, "is not a dictionary");
  }
  const ConfigNode* old = parent->member(key);
  const bool flow_parent = format_ == ConfigFormat::yaml && !parent->block;
  const bool scalar_in_place = old != nullptr && value.is_scalar() && old->span.end > old->span.begin;
  if (flow_parent && !scalar_in_place) {
    // A flow mapping is rewritten in block style with the member set (Q-DIGITAL-63).
    ConfigNode rewritten = *parent;
    rewritten.sourced = false;
    rewritten.block = true;
    rewritten.set_member(key, value);
    if (mapping.empty()) {
      // The entries go at column 0 in place of the whole line's start: an
      // indented root (`  {}`) kept its indentation before the first entry
      // only, so nested values landed at that entry's column (fuzz_flow_config).
      const std::size_t from = line_start(text_, parent->span.begin);
      return reparse(splice(text_, from, parent->span.end, yaml_block_entries(rewritten, text_)));
    }
    return set(mapping, rewritten);
  }
  if (old != nullptr) {
    return replace_value(*old, value, flow_parent);
  }
  return append_member(mapping, *parent, key, value);
}

diag::Status ConfigDocument::replace_value(const ConfigNode& old, const ConfigNode& value, bool in_flow) {
  if (format_ == ConfigFormat::json) {
    return reparse(splice(text_, old.span.begin, old.span.end, render_json(value, text_, 0)));
  }
  if (in_flow) {  // a scalar member of a flow mapping, replaced in place
    return reparse(splice(text_, old.span.begin, old.span.end, detail::yaml_scalar(value, text_, true)));
  }
  // The member's own column: the parent block mapping's entries.
  const std::size_t column = indent_of(old);
  std::string rendered = render_yaml_value(value, text_, column);
  const bool inline_old = !old.block && old.span.end > old.span.begin;
  const bool inline_new = rendered.front() == ' ';
  if (inline_old && inline_new) {
    return reparse(splice(text_, old.span.begin, old.span.end, std::string_view{rendered}.substr(1)));
  }
  return reparse(splice(text_, old.after_key, old.span.end, rendered));
}

std::size_t ConfigDocument::indent_of(const ConfigNode& member) const {
  // The column of the member's key on its line.
  const std::size_t at = member.key_span.end > member.key_span.begin ? member.key_span.begin : member.after_key - 1;
  const std::size_t line_start = text_.rfind('\n', at == 0 ? 0 : at - 1);
  const std::size_t start = line_start == std::string::npos || at == 0 ? 0 : line_start + 1;
  return at - start;
}

diag::Status ConfigDocument::append_member(const ConfigPath&, const ConfigNode& parent, const std::string& key,
                                           const ConfigNode& value) {
  ConfigNode member = value;
  member.key = key;
  if (format_ == ConfigFormat::json) {
    const std::string entry = detail::json_quote(key) + ": " + render_json(value, text_, 0);
    if (parent.items.empty()) {
      return reparse(splice(text_, parent.span.begin + 1, parent.span.begin + 1, entry));
    }
    const std::size_t at = parent.items.back().span.end;
    return reparse(splice(text_, at, at, ", " + entry));
  }
  const std::string entry = detail::yaml_key(member, text_) + ":" + render_yaml_value(value, text_, parent.indent);
  if (parent.items.empty()) {  // an empty document
    const bool newline = text_.empty() || text_.back() == '\n';
    return reparse(text_ + (newline ? "" : "\n") + entry + "\n");
  }
  std::size_t at = text_.find('\n', parent.span.end);
  at = at == std::string::npos ? text_.size() : at;
  return reparse(splice(text_, at, at, "\n" + std::string(parent.indent, ' ') + entry));
}

std::string ConfigDocument::to_text() const {
  if (format_ != ConfigFormat::json || !root_) {
    return text_;
  }
  return render_json(*root_, text_, 0) + "\n";
}

diag::Outcome<ConfigDocument> load_config(platform::FileSystem& fs, const platform::Path& path,
                                          const ConfigLimits& limits) {
  const auto format = config_format(path);
  if (!format) {
    return diag::make(codes::kConfigParse, path.string() + " is not a .json, .yaml, .yml or .tcl configuration");
  }
  if (auto size = fs.size(path); size && size.value() > limits.bytes) {
    return detail::limit_error(limits, "file size in bytes", to_size(size.value()), limits.bytes);
  }
  auto text = fs.read_at_most(path, to_size(limits.bytes) + 1);
  if (!text) {
    return text.error();
  }
  return ConfigDocument::parse(text.value(), *format, limits);
}

diag::Status save_config(platform::FileSystem& fs, const platform::Path& path, const ConfigDocument& doc) {
  if (doc.read_only()) {
    return *doc.read_only_reason();
  }
  return fs.write_atomic(path, doc.to_text());
}

}  // namespace hefesto::digital::config
