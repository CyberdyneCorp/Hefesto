// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The comparison rules of the `mcp-transcript` comparator
// (tools/golden/compare/mcp_transcript.py, design D16) for the fake-clock
// replay (proto_replay_test.cpp): masks, the pattern forms, progress per
// token, `expect_none`, and the one-to-one ordered `expect` matching. Kept
// in step with the Python module; the forms are listed in
// tests/golden/AGENT/mcp/README.md.
//
// Owner: DOCS workstream (m11-agent-mcp-server round 2).

#pragma once

#include <algorithm>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/mcp/json/json.hpp"

namespace hefesto::mcp::test::replay {

using Difference = std::optional<std::string>;

inline constexpr std::string_view kMask = "<masked>";

inline bool masked_key(std::string_view key) {
  for (std::string_view k : {"duration_ms", "durationMs", "elapsed_ms", "time", "timestamp", "started"}) {
    if (key == k) {
      return true;
    }
  }
  return false;
}

/// `value` with the D16 masks applied: `result.serverInfo.version` and the
/// duration and time members at any depth.
inline Json mask(const Json& value) {
  if (value.is_array()) {
    Json out = Json::array();
    for (const Json& item : value) {
      out.push_back(mask(item));
    }
    return out;
  }
  if (!value.is_object()) {
    return value;
  }
  Json out = Json::object();
  for (const auto& [key, item] : value.items()) {
    out[key] = masked_key(key) ? Json(kMask) : mask(item);
  }
  if (out.contains("result") && out["result"].is_object() && out["result"].contains("serverInfo") &&
      out["result"]["serverInfo"].is_object() && out["result"]["serverInfo"].contains("version")) {
    out["result"]["serverInfo"]["version"] = kMask;
  }
  return out;
}

inline std::string brief(const Json& value) { return value.dump().substr(0, 100); }

inline Difference match(const Json& pattern, const Json& value, const std::string& path = "$");

inline bool type_is(std::string_view type, const Json& v) {
  using Check = bool (*)(const Json&);
  static constexpr std::pair<std::string_view, Check> kTypes[] = {
      {"string", [](const Json& j) { return j.is_string(); }},
      {"number", [](const Json& j) { return j.is_number(); }},
      {"integer", [](const Json& j) { return j.is_number_integer(); }},
      {"boolean", [](const Json& j) { return j.is_boolean(); }},
      {"null", [](const Json& j) { return j.is_null(); }},
      {"object", [](const Json& j) { return j.is_object(); }},
      {"array", [](const Json& j) { return j.is_array(); }},
  };
  for (const auto& [name, check] : kTypes) {
    if (name == type) {
      return check(v);
    }
  }
  return false;
}

/// Python's `re.fullmatch` with `(?s)`: an unescaped `.` outside a class
/// also matches a newline.
inline bool regex_full_match(std::string pattern, const std::string& text) {
  bool dotall = false;
  if (pattern.starts_with("(?s)")) {
    dotall = true;
    pattern.erase(0, 4);
  }
  std::string translated;
  bool escaped = false;
  bool in_class = false;
  for (char c : pattern) {
    const bool any_char = dotall && c == '.' && !escaped && !in_class;
    translated += any_char ? std::string{"[\\s\\S]"} : std::string(1, c);
    in_class = escaped ? in_class : (c == '[' ? true : (c == ']' ? false : in_class));
    escaped = !escaped && c == '\\';
  }
  return std::regex_match(text, std::regex{translated, std::regex::ECMAScript});
}

inline Difference match_member(const std::string& key, const Json& sub, const Json& value, const std::string& path) {
  const std::string here = path + "." + key;
  if (sub.is_object() && sub.contains("$absent")) {
    return value.contains(key) ? Difference{here + ": must be absent"} : std::nullopt;
  }
  if (sub.is_object() && sub.contains("$optional")) {
    return value.contains(key) ? match(sub["$optional"], value[key], here) : std::nullopt;
  }
  if (!value.contains(key)) {
    return here + ": missing";
  }
  return match(sub, value[key], here);
}

inline Difference match_subset(const Json& pattern, const Json& value, const std::string& path) {
  if (!value.is_object()) {
    return path + ": expected an object, got " + brief(value);
  }
  for (const auto& [key, sub] : pattern.items()) {
    if (Difference d = match_member(key, sub, value, path)) {
      return d;
    }
  }
  return std::nullopt;
}

inline Difference match_array_forms(const Json& pattern, const Json& value, const std::string& path) {
  if (!value.is_array()) {
    return path + ": expected an array, got " + brief(value);
  }
  const Json prefix = pattern.value("$prefix", Json::array());
  if (value.size() < prefix.size()) {
    return path + ": expected at least " + std::to_string(prefix.size()) + " elements";
  }
  for (std::size_t i = 0; i < prefix.size(); ++i) {
    if (Difference d = match(prefix[i], value[i], path + "[" + std::to_string(i) + "]")) {
      return d;
    }
  }
  const auto any_matches = [&](const Json& sub) {
    for (const Json& item : value) {
      if (!match(sub, item, path)) {
        return true;
      }
    }
    return false;
  };
  for (const Json& sub : pattern.value("$contains", Json::array())) {
    if (!any_matches(sub)) {
      return path + ": no element matches " + brief(sub);
    }
  }
  for (const Json& sub : pattern.value("$excludes", Json::array())) {
    if (any_matches(sub)) {
      return path + ": an element must not match " + brief(sub);
    }
  }
  return std::nullopt;
}

inline Difference match_form(const Json& pattern, const Json& value, const std::string& path) {
  if (pattern.contains("$type")) {
    const std::string type = pattern["$type"].get<std::string>();
    return type_is(type, value) ? std::nullopt : Difference{path + ": expected " + type + ", got " + brief(value)};
  }
  if (pattern.contains("$subset")) {
    return match_subset(pattern["$subset"], value, path);
  }
  if (pattern.contains("$in")) {
    for (const Json& p : pattern["$in"]) {
      if (!match(p, value, path)) {
        return std::nullopt;
      }
    }
    return path + ": " + brief(value) + " is none of " + brief(pattern["$in"]);
  }
  if (pattern.contains("$regex")) {
    const bool ok = value.is_string() && regex_full_match(pattern["$regex"].get<std::string>(), value.get<std::string>());
    return ok ? std::nullopt : Difference{path + ": " + brief(value) + " does not match " + brief(pattern["$regex"])};
  }
  if (pattern.contains("$parity")) {
    return path + ": unresolved $parity (not used by fake-clock transcripts)";
  }
  return match_array_forms(pattern, value, path);
}

inline bool is_form(const Json& pattern) {
  if (!pattern.is_object()) {
    return false;
  }
  for (const char* key : {"$type", "$subset", "$in", "$regex", "$parity", "$prefix", "$contains", "$excludes"}) {
    if (pattern.contains(key)) {
      return true;
    }
  }
  return false;
}

inline Difference match_array(const Json& pattern, const Json& value, const std::string& path) {
  if (!value.is_array() || value.size() != pattern.size()) {
    return path + ": expected " + brief(pattern) + ", got " + brief(value);
  }
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    if (Difference d = match(pattern[i], value[i], path + "[" + std::to_string(i) + "]")) {
      return d;
    }
  }
  return std::nullopt;
}

inline Difference match_object(const Json& pattern, const Json& value, const std::string& path) {
  if (!value.is_object() || value.size() != pattern.size()) {
    return path + ": expected " + brief(pattern) + ", got " + brief(value);
  }
  for (const auto& [key, sub] : pattern.items()) {
    if (!value.contains(key)) {
      return path + ": members differ from " + brief(pattern);
    }
  }
  return match_subset(pattern, value, path);
}

/// Empty when `value` matches `pattern`, else where and why it does not.
inline Difference match(const Json& pattern, const Json& value, const std::string& path) {
  if (pattern.is_string() && pattern.get<std::string>() == "$any") {
    return std::nullopt;
  }
  if (is_form(pattern)) {
    return match_form(pattern, value, path);
  }
  if (pattern.is_object()) {
    return match_object(pattern, value, path);
  }
  if (pattern.is_array()) {
    return match_array(pattern, value, path);
  }
  const bool same_kind = (pattern.is_number() && value.is_number()) || pattern.type() == value.type();
  return same_kind && pattern == value ? std::nullopt
                                       : Difference{path + ": expected " + brief(pattern) + ", got " + brief(value)};
}

inline std::string method_of(const Json& m) { return m.contains("method") ? m.value("method", "") : ""; }

inline bool is_progress(const Json& m) { return method_of(m) == "notifications/progress"; }

/// The messages the `expect` steps match one to one: neither progress nor
/// an ignored method.
inline std::vector<Json> relevant(const std::vector<Json>& messages, const Json& ignore) {
  std::vector<Json> out;
  for (const Json& m : messages) {
    const std::string method = method_of(m);
    bool ignored = is_progress(m);
    for (const Json& name : ignore) {
      ignored = ignored || (!method.empty() && name == method);
    }
    if (!ignored) {
      out.push_back(m);
    }
  }
  return out;
}

inline Json token_of(const Json& m) { return m.contains("params") ? m["params"].value("progressToken", Json()) : Json(); }

/// Indices of the progress notifications carrying `token`.
inline std::vector<std::size_t> progress_positions(const Json& token, const std::vector<Json>& messages) {
  std::vector<std::size_t> positions;
  for (std::size_t i = 0; i < messages.size(); ++i) {
    if (is_progress(messages[i]) && token_of(messages[i]) == token) {
      positions.push_back(i);
    }
  }
  return positions;
}

inline bool count_in_range(const Json& spec, std::size_t found) {
  const auto count = static_cast<long long>(found);
  return count >= spec.value("min", 0LL) && (!spec.contains("max") || count <= spec["max"].get<long long>());
}

inline bool strictly_increasing(const std::vector<std::size_t>& positions, const std::vector<Json>& messages) {
  for (std::size_t k = 0; k < positions.size(); ++k) {
    const Json& value = messages[positions[k]]["params"].value("progress", Json());
    if (!value.is_number() || (k > 0 && value <= messages[positions[k - 1]]["params"]["progress"])) {
      return false;
    }
  }
  return true;
}

inline bool is_response_to(const Json& m, const Json& id) {
  return m.contains("id") && m["id"] == id && (m.contains("result") || m.contains("error"));
}

/// True when a notification at `positions` follows the response to `id`.
inline bool after_response(const std::vector<std::size_t>& positions, const std::vector<Json>& messages, const Json& id) {
  for (std::size_t i = 0; i < messages.size() && !positions.empty(); ++i) {
    if (is_response_to(messages[i], id) && positions.back() > i) {
      return true;
    }
  }
  return false;
}

inline Difference check_token(const Json& spec, const std::vector<Json>& messages) {
  const std::vector<std::size_t> positions = progress_positions(spec["token"], messages);
  const std::string name = "progress " + spec["token"].dump();
  if (!count_in_range(spec, positions.size())) {
    return name + ": " + std::to_string(positions.size()) + " notifications, outside min..max";
  }
  if (!strictly_increasing(positions, messages)) {
    return name + ": progress not strictly increasing";
  }
  if (after_response(positions, messages, spec["for"])) {
    return name + ": notification after the response to id " + spec["for"].dump();
  }
  return std::nullopt;
}

inline Difference check_progress(const std::vector<Json>& steps, const std::vector<Json>& messages) {
  Json tokens = Json::array();
  for (const Json& step : steps) {
    if (step.contains("expect_progress")) {
      tokens.push_back(step["expect_progress"]["token"]);
      if (Difference d = check_token(step["expect_progress"], messages)) {
        return d;
      }
    }
  }
  for (const Json& m : messages) {
    if (is_progress(m) && std::find(tokens.begin(), tokens.end(), token_of(m)) == tokens.end()) {
      return "progress for unexpected token " + token_of(m).dump();
    }
  }
  return std::nullopt;
}

inline Difference check_none(const std::vector<Json>& steps, const std::vector<Json>& messages) {
  for (const Json& step : steps) {
    if (!step.contains("expect_none")) {
      continue;
    }
    for (const Json& m : messages) {
      if (!match(step["expect_none"], m)) {
        return "message must not be sent: " + brief(m);
      }
    }
  }
  return std::nullopt;
}

/// The first difference between the transcript's expectation steps and the
/// masked output messages (empty: none).
inline Difference compare(const std::vector<Json>& steps, const std::vector<Json>& messages, const Json& ignore) {
  if (Difference d = check_progress(steps, messages)) {
    return d;
  }
  if (Difference d = check_none(steps, messages)) {
    return d;
  }
  const std::vector<Json> got = relevant(messages, ignore);
  std::size_t index = 0;
  for (const Json& step : steps) {
    if (!step.contains("expect")) {
      continue;
    }
    const std::string label = "expectation " + std::to_string(index + 1);
    if (index >= got.size()) {
      return label + ": no message; expected " + brief(step["expect"]);
    }
    if (Difference d = match(mask(step["expect"]), got[index])) {
      return label + ": " + *d;
    }
    ++index;
  }
  return index < got.size() ? Difference{"unexpected message " + std::to_string(index + 1) + ": " + brief(got[index])}
                            : std::nullopt;
}

}  // namespace hefesto::mcp::test::replay
