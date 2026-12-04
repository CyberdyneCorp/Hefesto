// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// parse_json: nlohmann's SAX parser with the Q-AGENT-23 limits enforced as
// it reads (design D6), numbers that are not integers kept as their source
// text (Q-AGENT-15), duplicate keys refused.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include <cstddef>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/json/json.hpp"

namespace hefesto::mcp {

namespace {

// One open array or object: where its values go and what it has counted.
struct Frame {
  Json* value = nullptr;
  std::size_t count = 0;            // elements or members so far
  std::set<std::string, std::less<>> keys;  // objects: the keys seen
  std::string pending_key;          // objects: the key of the next value
};

class LimitedSax {
 public:
  using number_integer_t = Json::number_integer_t;
  using number_unsigned_t = Json::number_unsigned_t;
  using number_float_t = Json::number_float_t;
  using string_t = Json::string_t;
  using binary_t = Json::binary_t;

  explicit LimitedSax(const JsonLimits& limits) : limits_(limits) {}

  bool null() { return add(Json(nullptr)); }
  bool boolean(bool value) { return add(Json(value)); }
  bool number_integer(number_integer_t value) { return add(Json(value)); }
  bool number_unsigned(number_unsigned_t value) { return add(Json(value)); }
  bool number_float(number_float_t /*value*/, const string_t& text) { return add(number_from_text(text)); }
  bool string(string_t& value) {
    if (value.size() > limits_.max_string) {
      return fail(codes::kTooLarge, "a string is longer than " + std::to_string(limits_.max_string) + " bytes");
    }
    return add(Json(std::move(value)));
  }
  bool binary(binary_t& /*value*/) { return fail(codes::kParseError, "binary values are not JSON"); }

  bool start_object(std::size_t /*size*/) { return open(Json::object()); }
  bool end_object() { return close(); }
  bool start_array(std::size_t /*size*/) { return open(Json::array()); }
  bool end_array() { return close(); }

  bool key(string_t& name) {
    Frame& frame = stack_.back();
    if (name.size() > limits_.max_string) {
      return fail(codes::kTooLarge, "an object key is longer than " + std::to_string(limits_.max_string) + " bytes");
    }
    if (++frame.count > limits_.max_members) {
      return fail(codes::kTooLarge, "an object has more than " + std::to_string(limits_.max_members) + " members");
    }
    if (!frame.keys.insert(name).second) {
      return fail(codes::kInvalidRequest, "duplicate object key \"" + name + "\"");
    }
    frame.pending_key = std::move(name);
    return true;
  }

  bool parse_error(std::size_t position, const std::string& /*token*/, const nlohmann::detail::exception& error) {
    if (!error_) {
      error_ = diag::make(codes::kParseError,
                          "Parse error at byte " + std::to_string(position) + ": " + std::string{error.what()});
    }
    return false;
  }

  [[nodiscard]] diag::Outcome<Json> result() && {
    if (error_) {
      return std::move(*error_);
    }
    return std::move(root_);
  }

 private:
  // Places `value` in the innermost open container (or as the root) and
  // returns where it now lives.
  Json* place(Json value) {
    if (stack_.empty()) {
      root_ = std::move(value);
      return &root_;
    }
    Frame& frame = stack_.back();
    if (frame.value->is_array()) {
      frame.value->push_back(std::move(value));
      return &frame.value->back();
    }
    Json& slot = (*frame.value)[frame.pending_key];
    slot = std::move(value);
    return &slot;
  }

  bool counted_in_array() {
    if (stack_.empty() || !stack_.back().value->is_array()) {
      return true;
    }
    if (++stack_.back().count > limits_.max_array) {
      return fail(codes::kTooLarge, "an array has more than " + std::to_string(limits_.max_array) + " elements");
    }
    return true;
  }

  bool add(Json value) {
    if (!counted_in_array()) {
      return false;
    }
    place(std::move(value));
    return true;
  }

  bool open(Json container) {
    if (stack_.size() + 1 > limits_.max_depth) {
      return fail(codes::kTooDeep, "JSON nesting is deeper than " + std::to_string(limits_.max_depth) + " levels");
    }
    if (!counted_in_array()) {
      return false;
    }
    Json* slot = place(std::move(container));
    stack_.push_back(Frame{slot, 0, {}, {}});
    return true;
  }

  bool close() {
    stack_.pop_back();
    return true;
  }

  bool fail(std::string_view code, std::string text) {
    if (!error_) {
      error_ = diag::make(code, std::move(text));
    }
    return false;
  }

  const JsonLimits& limits_;
  Json root_;
  std::vector<Frame> stack_;
  std::optional<diag::Diagnostic> error_;
};

}  // namespace

diag::Outcome<Json> parse_json(std::string_view text, const JsonLimits& limits) {
  if (text.size() > limits.max_message) {
    return diag::make(codes::kMessageTooLong,
                      "The message is longer than " + std::to_string(limits.max_message) + " bytes.");
  }
  LimitedSax sax{limits};
  const bool ok = Json::sax_parse(text.begin(), text.end(), &sax, nlohmann::detail::input_format_t::json,
                                  /*strict=*/true, /*ignore_comments=*/false);
  diag::Outcome<Json> result = std::move(sax).result();
  if (!ok && result.ok()) {
    return diag::make(codes::kParseError, "Parse error.");
  }
  return result;
}

}  // namespace hefesto::mcp
