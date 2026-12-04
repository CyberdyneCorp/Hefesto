// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// MACROS entries of LibreLane configurations (block/import/macros.hpp). The
// YAML reader here is the minimal block-mapping reader of round 1, replaced
// by CONFIG 8.1 (the span-keeping reader of Q-DIGITAL-28) in round 2: it
// turns the subset into nlohmann JSON (every scalar a string) and refuses
// anything else (anchors, aliases, flow mappings, tabs, documents) with
// DIGITAL-CONFIG-001, so both syntaxes share one entry reader.
//
// Owner: IMPORT.

#include "hefesto/digital/block/import/macros.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/digital/codes.hpp"

namespace hefesto::digital {

namespace {

using Json = nlohmann::json;

diag::Diagnostic parse_error(std::string text) {
  return diag::make(codes::kConfigParse, "configuration: " + std::move(text));
}

diag::Diagnostic limit_error(const std::string& what, std::size_t value, std::size_t limit) {
  return diag::make(codes::kBlockLimit, "configuration " + what + " " + std::to_string(value) +
                                            " exceeds the limit of " + std::to_string(limit));
}

// --- minimal YAML ----------------------------------------------------------

struct Line {
  std::size_t indent = 0;
  std::string text;  // without indentation and comment
  std::size_t number = 0;
};

// The text before a `#` comment that is outside quotes (and at the line
// start or after a blank).
std::string strip_comment(std::string_view line) {
  char quote = 0;
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (quote != 0) {
      quote = c == quote ? 0 : quote;
    } else if (c == '"' || c == '\'') {
      quote = c;
    } else if (c == '#' && (i == 0 || line[i - 1] == ' ')) {
      return std::string{line.substr(0, i)};
    }
  }
  return std::string{line};
}

std::string trimmed(std::string_view s) {
  const auto b = s.find_first_not_of(" \r");
  if (b == std::string_view::npos) {
    return {};
  }
  const auto e = s.find_last_not_of(" \r");
  return std::string{s.substr(b, e - b + 1)};
}

diag::Outcome<std::vector<Line>> yaml_lines(std::string_view text) {
  std::vector<Line> out;
  std::size_t pos = 0;
  std::size_t number = 0;
  while (pos <= text.size()) {
    const std::size_t eol = std::min(text.find('\n', pos), text.size());
    const std::string_view raw = text.substr(pos, eol - pos);
    pos = eol + 1;
    ++number;
    const std::size_t indent = raw.find_first_not_of(' ');
    if (indent != std::string_view::npos && raw[indent] == '\t') {
      return parse_error("line " + std::to_string(number) + ": tab indentation");
    }
    std::string body = trimmed(strip_comment(raw));
    if (body.empty() || body == "---") {
      continue;
    }
    if (body == "..." || body.front() == '&' || body.front() == '*' || body.front() == '%') {
      return parse_error("line " + std::to_string(number) + ": unsupported YAML construct");
    }
    out.push_back(Line{indent, std::move(body), number});
  }
  return out;
}

// A scalar or flow sequence of the subset, as JSON.
diag::Outcome<Json> yaml_scalar(std::string_view s, std::size_t line);

diag::Outcome<Json> yaml_quoted(std::string_view s, std::size_t line) {
  const char q = s.front();
  if (s.size() < 2 || s.back() != q) {
    return parse_error("line " + std::to_string(line) + ": unterminated quoted scalar");
  }
  std::string out;
  for (std::size_t i = 1; i + 1 < s.size(); ++i) {
    const bool escaped = (q == '"' && s[i] == '\\') || (q == '\'' && s[i] == '\'' && s[i + 1] == '\'');
    if (escaped && i + 2 < s.size()) {
      ++i;
    }
    out += s[i];
  }
  return Json(out);
}

// The comma-separated items of a flow sequence body, outside quotes.
std::vector<std::string> flow_items(std::string_view body) {
  std::vector<std::string> items;
  std::string current;
  char quote = 0;
  for (const char c : body) {
    if (quote != 0) {
      quote = c == quote ? 0 : quote;
    } else if (c == '"' || c == '\'') {
      quote = c;
    } else if (c == ',') {
      items.push_back(trimmed(current));
      current.clear();
      continue;
    }
    current += c;
  }
  if (!trimmed(current).empty()) {
    items.push_back(trimmed(current));
  }
  return items;
}

diag::Outcome<Json> yaml_scalar(std::string_view s, std::size_t line) {
  if (s.empty()) {
    return Json(nullptr);
  }
  if (s.front() == '"' || s.front() == '\'') {
    return yaml_quoted(s, line);
  }
  if (s.front() == '{' || s.front() == '&' || s.front() == '*' || s.front() == '|' || s.front() == '>') {
    return parse_error("line " + std::to_string(line) + ": unsupported YAML construct");
  }
  if (s.front() != '[') {
    return Json(std::string{s});
  }
  if (s.back() != ']') {
    return parse_error("line " + std::to_string(line) + ": unterminated flow sequence");
  }
  Json array = Json::array();
  for (const std::string& item : flow_items(s.substr(1, s.size() - 2))) {
    if (!item.empty() && (item.front() == '[' || item.front() == '{')) {
      return parse_error("line " + std::to_string(line) + ": nested flow collections are not supported");
    }
    auto value = yaml_scalar(item, line);
    if (!value) {
      return value.error();
    }
    array.push_back(std::move(value).value());
  }
  return array;
}

// The offset of the `: ` (or final `:`) that ends a mapping key, outside
// quotes; npos when there is none.
std::size_t key_colon(std::string_view text) {
  char quote = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (quote != 0) {
      quote = c == quote ? 0 : quote;
    } else if (c == '"' || c == '\'') {
      quote = c;
    } else if (c == ':' && (i + 1 == text.size() || text[i + 1] == ' ')) {
      return i;
    }
  }
  return std::string_view::npos;
}

// The key and value text of `key: value` (key may be quoted); nullopt when
// the line is not a mapping entry.
std::optional<std::pair<std::string, std::string>> split_key(std::string_view text) {
  const std::size_t colon = key_colon(text);
  if (colon == std::string_view::npos) {
    return std::nullopt;
  }
  std::string key = trimmed(text.substr(0, colon));
  if (key.size() >= 2 && (key.front() == '"' || key.front() == '\'') && key.back() == key.front()) {
    key = key.substr(1, key.size() - 2);
  }
  return std::pair{std::move(key), trimmed(text.substr(colon + 1))};
}

class YamlReader {
 public:
  YamlReader(std::vector<Line> lines, const Limits& limits) : lines_(std::move(lines)), limits_(limits) {}

  diag::Outcome<Json> document() {
    if (lines_.empty()) {
      return Json::object();
    }
    auto root = node(lines_.front().indent, 0);
    if (root && next_ < lines_.size()) {
      return parse_error("line " + std::to_string(lines_[next_].number) + ": unexpected indentation");
    }
    return root;
  }

 private:
  diag::Outcome<Json> node(std::size_t indent, std::size_t depth) {
    if (depth >= limits_.config_depth) {
      return limit_error("nesting depth", depth + 1, limits_.config_depth);
    }
    const std::string& text = lines_[next_].text;
    return text == "-" || text.starts_with("- ") ? sequence(indent, depth) : mapping(indent, depth);
  }

  // The value after `key:` or `-`: inline text, or a nested block.
  diag::Outcome<Json> value(const std::string& inline_text, std::size_t indent, std::size_t depth) {
    if (!inline_text.empty()) {
      return yaml_scalar(inline_text, lines_[next_ - 1].number);
    }
    if (next_ < lines_.size() && lines_[next_].indent > indent) {
      return node(lines_[next_].indent, depth + 1);
    }
    return Json(nullptr);
  }

  diag::Outcome<Json> sequence(std::size_t indent, std::size_t depth) {
    Json array = Json::array();
    while (next_ < lines_.size() && lines_[next_].indent == indent && lines_[next_].text.starts_with("-")) {
      const std::string item = trimmed(std::string_view{lines_[next_].text}.substr(1));
      ++next_;
      auto v = value(item, indent, depth);
      if (!v) {
        return v.error();
      }
      array.push_back(std::move(v).value());
    }
    return array;
  }

  diag::Outcome<Json> mapping(std::size_t indent, std::size_t depth) {
    Json object = Json::object();
    while (next_ < lines_.size() && lines_[next_].indent == indent) {
      const auto entry = split_key(lines_[next_].text);
      if (!entry) {
        return parse_error("line " + std::to_string(lines_[next_].number) + ": expected `key: value`");
      }
      if (++keys_ > limits_.config_keys) {
        return limit_error("key count", keys_, limits_.config_keys);
      }
      ++next_;
      auto v = value(entry->second, indent, depth);
      if (!v) {
        return v.error();
      }
      object[entry->first] = std::move(v).value();
    }
    return object;
  }

  std::vector<Line> lines_;
  const Limits& limits_;
  std::size_t next_ = 0;
  std::size_t keys_ = 0;
};

// --- shared entry reader ---------------------------------------------------------

std::size_t json_depth(std::string_view text) noexcept {
  std::size_t depth = 0;
  std::size_t deepest = 0;
  bool in_string = false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (in_string) {
      i += c == '\\' ? 1 : 0;
      in_string = c != '"';
    } else if (c == '"') {
      in_string = true;
    } else if (c == '{' || c == '[') {
      deepest = std::max(deepest, ++depth);
    } else if ((c == '}' || c == ']') && depth > 0) {
      --depth;
    }
  }
  return deepest;
}

// The object members of a parsed JSON document, all levels (its depth is
// already within the limit).
std::size_t count_keys(const Json& json) {
  std::size_t count = json.is_object() ? json.size() : 0;
  if (json.is_object() || json.is_array()) {
    for (const Json& child : json) {
      count += count_keys(child);
    }
  }
  return count;
}

diag::Outcome<Json> parse_config(std::string_view text, ConfigSyntax syntax, const Limits& limits) {
  if (text.size() > limits.config_bytes) {
    return limit_error("file size in bytes", text.size(), limits.config_bytes);
  }
  if (syntax == ConfigSyntax::yaml) {
    auto lines = yaml_lines(text);
    if (!lines) {
      return lines.error();
    }
    return YamlReader{std::move(lines).value(), limits}.document();
  }
  if (const std::size_t depth = json_depth(text); depth > limits.config_depth) {
    return limit_error("nesting depth", depth, limits.config_depth);
  }
  Json json = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (json.is_discarded()) {
    return parse_error("not JSON");
  }
  if (const std::size_t keys = count_keys(json); keys > limits.config_keys) {
    return limit_error("key count", keys, limits.config_keys);  // as the YAML reader (Q-DIGITAL-18)
  }
  return json;
}

// A path of a MACROS view field, resolved; nullopt (with a warning) for an
// unsupported preprocessor expression.
std::optional<platform::Path> resolve_path(const std::string& text, const platform::Path& dir, const std::string& view,
                                           std::vector<diag::Diagnostic>& warnings) {
  if (text.starts_with("dir::")) {
    return dir / text.substr(5);
  }
  const auto colons = text.find("::");
  const bool prefixed = colons != std::string::npos && colons > 0 &&
                        std::all_of(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(colons),
                                    [](char c) { return (c >= 'a' && c <= 'z') || c == '_'; });
  if (prefixed) {
    warnings.push_back(diag::make(codes::kPreprocessor, "view " + view + ": the preprocessor expression " +
                                                            text.substr(0, colons + 2) +
                                                            " is not supported in block import; \"" + text +
                                                            "\" is skipped"));
    return std::nullopt;
  }
  const platform::Path path{text};
  return path.is_absolute() ? path : dir / path;
}

std::vector<platform::Path> path_list(const Json& value, const platform::Path& dir, const std::string& view,
                                      std::vector<diag::Diagnostic>& warnings) {
  std::vector<platform::Path> out;
  const auto add = [&](const Json& item) {
    if (item.is_string()) {
      if (auto p = resolve_path(item.get<std::string>(), dir, view, warnings)) {
        out.push_back(std::move(*p));
      }
    }
  };
  if (value.is_array()) {
    std::for_each(value.begin(), value.end(), add);
  } else {
    add(value);
  }
  return out;
}

std::string scalar_text(const Json& value) {
  // A YAML scalar is not UTF-8 checked: invalid bytes are replaced, never thrown.
  return value.is_string() ? value.get<std::string>() : value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

std::vector<MacroInstance> read_instances(const Json& value) {
  std::vector<MacroInstance> out;
  if (!value.is_object()) {
    return out;
  }
  for (const auto& item : value.items()) {
    MacroInstance instance;
    instance.name = item.key();
    const Json& body = item.value();
    if (body.is_object() && body.contains("location") && body.at("location").is_array() &&
        body.at("location").size() == 2) {
      instance.x = scalar_text(body.at("location")[0]);
      instance.y = scalar_text(body.at("location")[1]);
    }
    if (body.is_object() && body.contains("orientation")) {
      instance.orientation = scalar_text(body.at("orientation"));
    }
    out.push_back(std::move(instance));
  }
  return out;
}

bool is_corner_field(std::string_view key) noexcept {
  return key == "lib" || key == "spef" || key == "sdf";
}

bool is_view_field(std::string_view key) noexcept {
  return key == "gds" || key == "lef" || key == "vh" || key == "nl" || key == "pnl" || key == "spice" ||
         key == "json_h" || key == "cdl";
}

void read_field(const std::string& key, const Json& value, const platform::Path& dir, MacroEntry& entry) {
  if (is_view_field(key)) {
    entry.views[key] = path_list(value, dir, key, entry.warnings);
  } else if (is_corner_field(key) && value.is_object()) {
    for (const auto& corner : value.items()) {
      entry.corners[key][corner.key()] = path_list(corner.value(), dir, key, entry.warnings);
    }
  } else if (key == "instances") {
    entry.instances = read_instances(value);
  }
}

diag::Outcome<const Json*> choose_entry(const Json& root, std::string_view key, const Limits& limits,
                                        std::string& name) {
  if (!root.is_object() || !root.contains("MACROS") || !root.at("MACROS").is_object()) {
    return parse_error("no MACROS dictionary");
  }
  const Json& macros = root.at("MACROS");
  if (macros.size() > limits.macros_entries) {
    return limit_error("MACROS entry count", macros.size(), limits.macros_entries);
  }
  if (key.empty()) {
    if (macros.size() != 1) {
      return parse_error("MACROS has " + std::to_string(macros.size()) + " entries; name the one to import");
    }
    name = macros.begin().key();
    return &macros.begin().value();
  }
  if (!macros.contains(key)) {
    return parse_error("MACROS has no entry " + std::string{key});
  }
  name = std::string{key};
  return &macros.at(key);
}

}  // namespace

std::optional<ConfigSyntax> config_syntax(const platform::Path& path) {
  const std::string ext = path.extension().string();
  if (ext == ".json") {
    return ConfigSyntax::json;
  }
  if (ext == ".yaml" || ext == ".yml") {
    return ConfigSyntax::yaml;
  }
  return std::nullopt;
}

diag::Outcome<MacroEntry> parse_macros_entry(std::string_view text, ConfigSyntax syntax,
                                             const platform::Path& config_dir, std::string_view key,
                                             const Limits& limits) {
  auto root = parse_config(text, syntax, limits);
  if (!root) {
    return root.error();
  }
  MacroEntry entry;
  auto chosen = choose_entry(root.value(), key, limits, entry.name);
  if (!chosen) {
    return chosen.error();
  }
  const Json& body = *chosen.value();
  if (!body.is_object()) {
    return parse_error("MACROS entry " + entry.name + " is not a dictionary");
  }
  for (const auto& field : body.items()) {
    read_field(field.key(), field.value(), config_dir, entry);
  }
  return entry;
}

}  // namespace hefesto::digital
