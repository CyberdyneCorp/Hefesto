// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: RUN.

#include "digital/run/json_detail.hpp"

#include <algorithm>

#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/limits.hpp"

namespace hefesto::digital::run::detail {

diag::Diagnostic limit_reached(std::string_view what, std::string_view limit, std::uint64_t value) {
  return diag::make(codes::kRunLimit, std::string{what} + ": the limit of " + std::to_string(value) + " " +
                                          std::string{limit} + " was reached; reading stopped.");
}

std::size_t nesting_depth(std::string_view text) noexcept {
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

diag::Outcome<Json> parse_json(std::string_view text, std::size_t max_depth, std::string_view code,
                               std::string_view what) {
  if (nesting_depth(text) > max_depth) {
    return limit_reached(what, "levels of nesting", max_depth);
  }
  Json parsed = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (parsed.is_discarded()) {
    return diag::make(code, std::string{what} + " is not valid JSON.");
  }
  return parsed;
}

diag::Outcome<Json> read_json_file(platform::FileSystem& fs, const platform::Path& path, std::uint64_t max_bytes,
                                   std::size_t max_depth, std::string_view code) {
  const auto size = fs.size(path);
  if (!size) {
    return size.error();
  }
  if (size.value() > max_bytes) {
    return limit_reached(path.string(), "bytes", max_bytes);
  }
  const auto text = fs.read_at_most(path, to_size(max_bytes) + 1);
  if (!text) {
    return text.error();
  }
  if (text.value().size() > max_bytes) {
    return limit_reached(path.string(), "bytes", max_bytes);
  }
  return parse_json(text.value(), max_depth, code, path.string());
}

std::string pretty(const Json& value) {
  return value.dump(2, ' ', false, Json::error_handler_t::replace) + "\n";
}

std::string compact(const Json& value) {
  return value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

std::string string_member(const Json& object, std::string_view key) {
  if (!object.is_object()) {
    return {};
  }
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

}  // namespace hefesto::digital::run::detail
