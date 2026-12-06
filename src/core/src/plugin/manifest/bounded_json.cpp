// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Bounded JSON reading for plugin.json (bounded_json.hpp).
// Owner: MANIFEST (m13-plugins design D3).

#include "plugin/manifest/bounded_json.hpp"

#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/plugin/manifest/codes.hpp"

namespace hefesto::plugin::manifest::detail {

namespace {

using json = nlohmann::ordered_json;

constexpr std::string_view kWholeFile = "plugin.json";

/// Forwards SAX events to nlohmann's DOM builder after checking the caps;
/// every callback returns false to stop at the first violation.
class CapHandler {
 public:
  CapHandler(json& root, const JsonCaps& caps) : dom_(root, false), caps_(caps) {}

  // NOLINTBEGIN(readability-identifier-naming): nlohmann's SAX interface names
  bool null() { return dom_.null(); }
  bool boolean(bool value) { return dom_.boolean(value); }
  bool number_integer(json::number_integer_t value) { return dom_.number_integer(value); }
  bool number_unsigned(json::number_unsigned_t value) { return dom_.number_unsigned(value); }
  bool number_float(json::number_float_t value, const json::string_t& text) { return dom_.number_float(value, text); }
  bool string(json::string_t& value) { return text(value) && dom_.string(value); }
  bool binary(json::binary_t& value) { return dom_.binary(value); }
  bool start_object(std::size_t size) { return open(false) && dom_.start_object(size); }
  bool key(json::string_t& name) {
    if (frames_.size() == 1) {
      top_key_ = name;
    }
    return text(name) && unique(name) && dom_.key(name);
  }
  bool end_object() {
    frames_.pop_back();
    return dom_.end_object();
  }
  bool start_array(std::size_t size) { return open(true) && dom_.start_array(size); }
  bool end_array() {
    frames_.pop_back();
    return dom_.end_array();
  }
  bool parse_error(std::size_t position, const std::string& /*token*/, const nlohmann::detail::exception& /*e*/) {
    return fail(kWholeFile, "not valid UTF-8 JSON (syntax error at byte " + std::to_string(position) + ")");
  }
  // NOLINTEND(readability-identifier-naming)

  [[nodiscard]] std::optional<hefesto::diag::Diagnostic>& error() noexcept { return error_; }

 private:
  struct Frame {
    bool array = false;
    std::set<std::string, std::less<>> keys;
  };

  // The key a failure is reported under: the top-level key being read, or
  // the duplicate key itself at the top level.
  [[nodiscard]] std::string_view where() const { return top_key_.empty() ? kWholeFile : std::string_view{top_key_}; }

  bool unique(const json::string_t& name) {
    if (frames_.empty() || frames_.back().keys.insert(name).second) {
      return true;
    }
    const std::string_view key = frames_.size() == 1 ? std::string_view{name} : where();
    return fail(key, "duplicate key \"" + name + "\"");
  }

  bool open(bool array) {
    if (frames_.size() >= caps_.max_depth) {
      return fail(where(), "JSON nesting deeper than " + std::to_string(caps_.max_depth));
    }
    frames_.push_back(Frame{array, {}});
    return true;
  }

  bool text(const json::string_t& value) {
    if (value.size() <= caps_.max_string_bytes) {
      return true;
    }
    return fail(where(), "a string longer than " + std::to_string(caps_.max_string_bytes) + " bytes");
  }

  bool fail(std::string_view key, std::string reason) {
    if (!error_) {
      error_ = bad_key(key, reason);
    }
    return false;
  }

  nlohmann::detail::json_sax_dom_parser<json> dom_;
  const JsonCaps& caps_;
  std::vector<Frame> frames_;
  std::string top_key_;
  std::optional<hefesto::diag::Diagnostic> error_;
};

}  // namespace

hefesto::diag::Diagnostic bad_key(std::string_view key, std::string_view reason) {
  return hefesto::diag::make(codes::kManifestInvalid, "plugin manifest key `" + std::string{key} + "`: " + std::string{reason});
}

hefesto::diag::Outcome<json> read_bounded_json(std::string_view bytes, const JsonCaps& caps) {
  if (bytes.size() > caps.max_bytes) {
    return bad_key(kWholeFile, "file of " + std::to_string(bytes.size()) + " bytes; at most " +
                                   std::to_string(caps.max_bytes));
  }
  json root;
  CapHandler handler(root, caps);
  const bool ok = json::sax_parse(bytes, &handler, json::input_format_t::json, true, false);
  if (handler.error()) {
    return std::move(*handler.error());
  }
  if (!ok) {
    return bad_key(kWholeFile, "not valid UTF-8 JSON");
  }
  return root;
}

}  // namespace hefesto::plugin::manifest::detail
