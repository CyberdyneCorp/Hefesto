// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin.json validation (plugin/manifest/manifest.hpp).
// Owner: MANIFEST (m13-plugins design D3).

#include "hefesto/plugin/manifest/manifest.hpp"

#include <algorithm>
#include <limits>
#include <optional>
#include <set>
#include <utility>

#include "hefesto/plugin/manifest/codes.hpp"
#include "plugin/manifest/bounded_json.hpp"

namespace hefesto::plugin::manifest {

namespace {

using json = nlohmann::ordered_json;
using detail::bad_key;
using Problem = std::optional<hefesto::diag::Diagnostic>;

// Code points of valid UTF-8 (the reader has rejected ill-formed text).
std::size_t chars(std::string_view s) {
  return static_cast<std::size_t>(
      std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; }));
}

bool lower_alnum(char c) noexcept {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

template <std::size_t N>
bool one_of(std::string_view word, const std::string_view (&list)[N]) {
  return std::find(std::begin(list), std::end(list), word) != std::end(list);
}

// A lower-case LDH host name: labels of [a-z0-9-], not starting or ending
// with '-', at least two labels, no wildcard (permission `network:<host>`).
bool valid_host(std::string_view host) {
  if (host.empty() || host.size() > 253) {
    return false;
  }
  std::size_t labels = 0;
  std::size_t start = 0;
  while (start <= host.size()) {
    const auto dot = host.find('.', start);
    const auto label = host.substr(start, dot == std::string_view::npos ? std::string_view::npos : dot - start);
    const bool ldh = std::all_of(label.begin(), label.end(), [](char c) { return lower_alnum(c) || c == '-'; });
    if (label.empty() || label.size() > 63 || !ldh || label.front() == '-' || label.back() == '-') {
      return false;
    }
    ++labels;
    if (dot == std::string_view::npos) {
      break;
    }
    start = dot + 1;
  }
  return labels >= 2;
}

bool valid_permission(std::string_view p) {
  static constexpr std::string_view kPlain[] = {
      "layout.read",  "layout.write", "project.read", "project.write", "simulation.read", "simulation.run",
      "pdk.read",     "pdk.adapter",  "ui.panel",     "ui.overlay",    "process.exec",    "process.exec?",
      "clipboard",    "files.read:user-picked",       "files.read:plugin-data",           "files.write:user-picked",
      "files.write:plugin-data"};
  if (one_of(p, kPlain)) {
    return true;
  }
  constexpr std::string_view kNetwork = "network:";
  return p.starts_with(kNetwork) && valid_host(p.substr(kNetwork.size()));
}

bool valid_spdx(std::string_view s) {
  const auto ok = [](char c) {
    return lower_alnum(c) || (c >= 'A' && c <= 'Z') || c == '.' || c == '+' || c == '-' || c == ':' || c == '(' ||
           c == ')' || c == ' ';
  };
  return !s.empty() && s.front() != ' ' && s.back() != ' ' && std::all_of(s.begin(), s.end(), ok);
}

bool valid_https_url(std::string_view s) {
  constexpr std::string_view kScheme = "https://";
  if (!s.starts_with(kScheme) || s.size() == kScheme.size()) {
    return false;
  }
  const auto ok = [](char c) { return static_cast<unsigned char>(c) > 0x20 && c != 0x7F; };
  return s[kScheme.size()] != '/' && std::all_of(s.begin(), s.end(), ok);
}

// A relative path with '/' separators, no empty, '.' or '..' component.
bool valid_relative_path(std::string_view p) {
  if (p.empty() || p.front() == '/' || p.find('\\') != std::string_view::npos ||
      p.find('\0') != std::string_view::npos) {
    return false;
  }
  std::size_t start = 0;
  while (true) {
    const auto slash = p.find('/', start);
    const auto part = p.substr(start, slash == std::string_view::npos ? std::string_view::npos : slash - start);
    if (part.empty() || part == "." || part == "..") {
      return false;
    }
    if (slash == std::string_view::npos) {
      return true;
    }
    start = slash + 1;
  }
}

// ---- value readers ------------------------------------------------------

struct Reader {
  const Limits& limits;
  const ParseContext& context;
  Manifest& m;

  Problem string_value(const json& v, std::string_view key, std::string& out, std::size_t max_chars) const {
    if (!v.is_string()) {
      return bad_key(key, "must be a string");
    }
    const auto& s = v.get_ref<const std::string&>();
    if (chars(s) > max_chars) {
      return bad_key(key, "longer than " + std::to_string(max_chars) + " characters");
    }
    if (s.find('\0') != std::string::npos) {
      return bad_key(key, "contains a NUL character");
    }
    out = s;
    return std::nullopt;
  }

  // A JSON array of strings, at most `cap` entries; `check` validates each.
  template <typename Check>
  Problem string_array(const json& v, std::string_view key, std::size_t cap, std::vector<std::string>& out,
                       Check check) const {
    if (!v.is_array()) {
      return bad_key(key, "must be an array");
    }
    if (v.size() > cap) {
      return bad_key(key, "more than " + std::to_string(cap) + " entries");
    }
    for (const auto& item : v) {
      std::string s;
      if (auto p = string_value(item, key, s, limits.max_string_bytes)) {
        return p;
      }
      if (auto p = check(s)) {
        return bad_key(key, *p);
      }
      out.push_back(std::move(s));
    }
    return std::nullopt;
  }

  static std::optional<std::int64_t> integer(const json& v) {
    if (v.is_number_integer() && !v.is_number_unsigned()) {
      return v.get<std::int64_t>();
    }
    if (v.is_number_unsigned() && v.get<std::uint64_t>() <= static_cast<std::uint64_t>(INT64_MAX)) {
      return static_cast<std::int64_t>(v.get<std::uint64_t>());
    }
    return std::nullopt;
  }

  // ---- one function per key of the spec's table ----

  Problem id(const json& v) const {
    if (auto p = string_value(v, "id", m.id, limits.max_id_chars)) {
      return p;
    }
    return valid_id(m.id, limits.max_id_chars) ? Problem{} : bad_key("id", "not a reverse-DNS id");
  }

  Problem name(const json& v) const {
    if (auto p = string_value(v, "name", m.name, limits.max_name_chars)) {
      return p;
    }
    return m.name.empty() ? bad_key("name", "must not be empty") : Problem{};
  }

  Problem version(const json& v) const {
    std::string text;
    if (auto p = string_value(v, "version", text, kMaxVersionText)) {
      return p;
    }
    const auto parsed = SemVer::parse(text);
    if (!parsed) {
      return bad_key("version", "not a SemVer 2.0.0 version");
    }
    m.version = *parsed;
    return std::nullopt;
  }

  Problem prefix(const json& v) const {
    if (auto p = string_value(v, "prefix", m.prefix, 32)) {
      return p;
    }
    if (!valid_prefix(m.prefix)) {
      return bad_key("prefix", "must match ^[a-z][a-z0-9_]{1,31}$");
    }
    if (one_of(m.prefix, kReservedNamespaces)) {
      return bad_key("prefix", "`" + m.prefix + "` is a built-in Tcl namespace");
    }
    if (context.is_builtin_command && context.is_builtin_command(m.prefix)) {
      return bad_key("prefix", "`" + m.prefix + "` is a built-in command name");
    }
    return std::nullopt;
  }

  Problem kind(const json& v) const {
    std::string text;
    if (auto p = string_value(v, "kind", text, 16)) {
      return p;
    }
    if (text != "native" && text != "script") {
      return bad_key("kind", "must be \"native\" or \"script\"");
    }
    m.kind = text == "native" ? Kind::native : Kind::script;
    return std::nullopt;
  }

  Problem api(const json& v) const {
    if (!v.is_object() || v.size() != 2 || !v.contains("major") || !v.contains("minorMin")) {
      return bad_key("api", "must be {\"major\": int, \"minorMin\": int}");
    }
    const auto major = integer(v["major"]);
    const auto minor = integer(v["minorMin"]);
    if (!major || !minor || *major < 0 || *minor < 0) {
      return bad_key("api", "major and minorMin must be non-negative integers");
    }
    m.api = {*major, *minor};
    return std::nullopt;
  }

  Problem hefesto(const json& v) const {
    if (auto p = string_value(v, "hefesto", m.hefesto_text, kMaxRangeText)) {
      return p;
    }
    const auto range = Range::parse(m.hefesto_text);
    if (!range) {
      return bad_key("hefesto", "not a SemVer range");
    }
    m.hefesto = *range;
    return std::nullopt;
  }

  Problem platforms(const json& v) const {
    std::set<std::string, std::less<>> seen;
    auto check = [&seen](const std::string& s) -> std::optional<std::string> {
      if (!one_of(s, kPlatforms)) {
        return "unknown platform \"" + s + "\"";
      }
      if (!seen.insert(s).second) {
        return "platform \"" + s + "\" listed twice";
      }
      return std::nullopt;
    };
    if (auto p = string_array(v, "platforms", std::size(kPlatforms), m.platforms, check)) {
      return p;
    }
    return m.platforms.empty() ? bad_key("platforms", "must not be empty") : Problem{};
  }

  Problem provides(const json& v) const {
    std::set<std::string, std::less<>> seen;
    auto check = [&seen](const std::string& s) -> std::optional<std::string> {
      if (!one_of(s, kExtensionPoints)) {
        return "unknown extension point \"" + s + "\"";
      }
      if (!seen.insert(s).second) {
        return "extension point \"" + s + "\" listed twice";
      }
      return std::nullopt;
    };
    return string_array(v, "provides", limits.max_provides, m.provides, check);
  }

  Problem permissions(const json& v) const {
    auto check = [](const std::string& s) -> std::optional<std::string> {
      if (!valid_permission(s)) {
        return "unknown permission \"" + s + "\"";
      }
      return std::nullopt;
    };
    return string_array(v, "permissions", limits.max_permissions, m.permissions, check);
  }

  Problem dependency(const json& item, std::set<std::string, std::less<>>& seen) const {
    constexpr std::string_view kKey = "dependencies";
    if (!item.is_object() || item.size() != 2 || !item.contains("id") || !item.contains("version")) {
      return bad_key(kKey, "each entry must be {\"id\": string, \"version\": range}");
    }
    Dependency dep;
    if (auto p = string_value(item["id"], kKey, dep.id, limits.max_id_chars)) {
      return p;
    }
    if (auto p = string_value(item["version"], kKey, dep.range_text, kMaxRangeText)) {
      return p;
    }
    const auto range = Range::parse(dep.range_text);
    if (!valid_id(dep.id, limits.max_id_chars) || !range) {
      return bad_key(kKey, "invalid id or range in \"" + dep.id + "\"");
    }
    if (!seen.insert(dep.id).second) {
      return bad_key(kKey, "\"" + dep.id + "\" listed twice");
    }
    dep.range = *range;
    m.dependencies.push_back(std::move(dep));
    return std::nullopt;
  }

  Problem dependencies(const json& v) const {
    if (!v.is_array()) {
      return bad_key("dependencies", "must be an array");
    }
    if (v.size() > limits.max_dependencies) {
      return bad_key("dependencies", "more than " + std::to_string(limits.max_dependencies) + " entries");
    }
    std::set<std::string, std::less<>> seen;
    for (const auto& item : v) {
      if (auto p = dependency(item, seen)) {
        return p;
      }
    }
    return std::nullopt;
  }

  Problem license(const json& v) const {
    if (auto p = string_value(v, "license", m.license, limits.max_string_bytes)) {
      return p;
    }
    return valid_spdx(m.license) ? Problem{} : bad_key("license", "not an SPDX license expression");
  }

  Problem authors(const json& v) const {
    const std::size_t max_chars = limits.max_author_chars;
    auto check = [max_chars](const std::string& s) -> std::optional<std::string> {
      if (chars(s) > max_chars) {
        return "an author longer than " + std::to_string(max_chars) + " characters";
      }
      return std::nullopt;
    };
    return string_array(v, "authors", limits.max_authors, m.authors, check);
  }

  Problem homepage(const json& v) const {
    if (auto p = string_value(v, "homepage", m.homepage, limits.max_string_bytes)) {
      return p;
    }
    return valid_https_url(m.homepage) ? Problem{} : bad_key("homepage", "must be an https URL");
  }

  Problem description(const json& v) const {
    return string_value(v, "description", m.description, limits.max_description_chars);
  }

  // `entry` after `kind` and `platforms`: native maps each declared platform
  // to bin/<platform>/<lib>; script names a relative .tcl path.
  Problem native_entry(const json& v) const {
    if (!v.is_object() || v.size() != m.platforms.size()) {
      return bad_key("entry", "must map every declared platform to bin/<platform>/<lib>");
    }
    for (const auto& [platform, path] : v.items()) {
      const bool declared = std::find(m.platforms.begin(), m.platforms.end(), platform) != m.platforms.end();
      std::string text;
      if (auto p = string_value(path, "entry", text, limits.max_string_bytes)) {
        return p;
      }
      const std::string dir = "bin/" + platform + "/";
      const bool shape = text.starts_with(dir) && text.find('/', dir.size()) == std::string::npos;
      if (!declared || !shape || !valid_relative_path(text)) {
        return bad_key("entry", "\"" + platform + "\" must be a declared platform mapped to bin/" + platform + "/<lib>");
      }
      m.native_entry.emplace(platform, std::move(text));
    }
    return std::nullopt;
  }

  Problem script_entry(const json& v) const {
    if (auto p = string_value(v, "entry", m.script_entry, limits.max_string_bytes)) {
      return p;
    }
    if (!valid_relative_path(m.script_entry) || !m.script_entry.ends_with(".tcl")) {
      return bad_key("entry", "must be the relative path of a .tcl file");
    }
    return std::nullopt;
  }
};

struct KeyRule {
  std::string_view key;
  bool required;
  Problem (Reader::*read)(const json&) const;
};

// The spec's table, in order (`schema` is read first; `entry` last).
constexpr KeyRule kRules[] = {
    {"id", true, &Reader::id},
    {"name", true, &Reader::name},
    {"version", true, &Reader::version},
    {"prefix", true, &Reader::prefix},
    {"kind", true, &Reader::kind},
    {"api", true, &Reader::api},
    {"hefesto", false, &Reader::hefesto},
    {"platforms", false, &Reader::platforms},
    {"provides", true, &Reader::provides},
    {"permissions", true, &Reader::permissions},
    {"dependencies", false, &Reader::dependencies},
    {"license", true, &Reader::license},
    {"authors", false, &Reader::authors},
    {"homepage", false, &Reader::homepage},
    {"description", false, &Reader::description},
};

bool known_key(std::string_view key) {
  return key == "schema" || key == "entry" ||
         std::any_of(std::begin(kRules), std::end(kRules), [key](const KeyRule& r) { return r.key == key; });
}

Problem read_schema(const json& root, Manifest& m) {
  if (!root.contains("schema")) {
    return bad_key("schema", "missing");
  }
  const auto schema = Reader::integer(root["schema"]);
  if (!schema || *schema < 1) {
    return bad_key("schema", "must be a positive integer");
  }
  if (*schema > kManifestSchema) {
    return hefesto::diag::make(codes::kManifestSchema,
                      "plugin manifest schema " + std::to_string(*schema) + " requires a newer Hefesto");
  }
  m.schema = static_cast<int>(*schema);
  return std::nullopt;
}

Problem read_keys(const json& root, const Reader& reader) {
  for (const auto& rule : kRules) {
    if (!root.contains(rule.key)) {
      if (rule.required) {
        return bad_key(rule.key, "missing");
      }
      continue;
    }
    if (auto p = (reader.*rule.read)(root[std::string{rule.key}])) {
      return p;
    }
  }
  return std::nullopt;
}

Problem read_entry(const json& root, const Reader& reader) {
  if (reader.m.kind == Kind::native && reader.m.platforms.empty()) {
    return bad_key("platforms", "missing (required for native plugins)");
  }
  if (!root.contains("entry")) {
    return bad_key("entry", "missing");
  }
  const json& v = root["entry"];
  return reader.m.kind == Kind::native ? reader.native_entry(v) : reader.script_entry(v);
}

}  // namespace

bool Manifest::provides_point(std::string_view point) const {
  return std::find(provides.begin(), provides.end(), point) != provides.end();
}

bool Manifest::supports_platform(std::string_view platform) const {
  if (kind == Kind::script && platforms.empty()) {
    return true;
  }
  return std::find(platforms.begin(), platforms.end(), platform) != platforms.end();
}

bool valid_prefix(std::string_view prefix) {
  if (prefix.size() < 2 || prefix.size() > 32 || prefix.front() < 'a' || prefix.front() > 'z') {
    return false;
  }
  return std::all_of(prefix.begin() + 1, prefix.end(), [](char c) { return lower_alnum(c) || c == '_'; });
}

bool valid_id(std::string_view id, std::size_t max_chars) {
  if (id.empty() || id.size() > max_chars || id.front() < 'a' || id.front() > 'z') {
    return false;
  }
  std::size_t dots = 0;
  bool previous_dot = false;
  for (const char c : id) {
    if (c == '.') {
      if (previous_dot) {
        return false;
      }
      ++dots;
    } else if (!lower_alnum(c) && c != '-') {
      return false;
    }
    previous_dot = c == '.';
  }
  return dots >= 2 && !previous_dot;
}

hefesto::diag::Outcome<ParsedManifest> parse_manifest(std::string_view bytes, const Limits& limits, const ParseContext& context) {
  auto root = detail::read_bounded_json(bytes, {limits.max_bytes, limits.max_depth, limits.max_bytes});
  if (!root) {
    return root.error();
  }
  const json& doc = root.value();
  if (!doc.is_object()) {
    return bad_key("plugin.json", "must be a JSON object");
  }
  ParsedManifest out;
  if (auto p = read_schema(doc, out.manifest)) {
    return std::move(*p);
  }
  const Reader reader{limits, context, out.manifest};
  if (auto p = read_keys(doc, reader)) {
    return std::move(*p);
  }
  if (auto p = read_entry(doc, reader)) {
    return std::move(*p);
  }
  for (const auto& [key, value] : doc.items()) {
    if (!known_key(key)) {
      out.warnings.push_back(hefesto::diag::make(codes::kManifestUnknownKey,
                                        "plugin manifest key `" + key + "` is not known to this Hefesto; ignored"));
    }
  }
  return out;
}

}  // namespace hefesto::plugin::manifest
