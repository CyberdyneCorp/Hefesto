// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Bounded JSON parsing for program profiles (Q-TAPEOUT-24); see limit_parser.hpp.
//
// Owner: PROFILE.

#include "tapeout/shuttle/profile/limit_parser.hpp"

#include <cstddef>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/tapeout/shuttle/profile/codes.hpp"

namespace hefesto::tapeout::shuttle::detail {

namespace {

using json = nlohmann::json;
namespace codes = profile_codes;

/// Forwards SAX events to nlohmann's DOM builder after checking the limits.
/// Every callback returns false to stop the parse at the first violation.
class LimitHandler {
 public:
  LimitHandler(json& root, const ProfileLimits& limits) : dom_(root, false), limits_(limits) {}

  // NOLINTBEGIN(readability-identifier-naming): nlohmann's SAX interface names
  bool null() { return item() && dom_.null(); }
  bool boolean(bool value) { return item() && dom_.boolean(value); }
  bool number_integer(json::number_integer_t value) { return item() && dom_.number_integer(value); }
  bool number_unsigned(json::number_unsigned_t value) { return item() && dom_.number_unsigned(value); }
  bool number_float(json::number_float_t value, const json::string_t& text) {
    return item() && dom_.number_float(value, text);
  }
  bool string(json::string_t& value) { return item() && text(value) && dom_.string(value); }
  bool binary(json::binary_t& value) { return item() && dom_.binary(value); }
  bool start_object(std::size_t size) { return item() && open(false) && dom_.start_object(size); }
  bool key(json::string_t& name) { return text(name) && unique(name) && dom_.key(name); }
  bool end_object() {
    frames_.pop_back();
    return dom_.end_object();
  }
  bool start_array(std::size_t size) { return item() && open(true) && dom_.start_array(size); }
  bool end_array() {
    frames_.pop_back();
    return dom_.end_array();
  }
  bool parse_error(std::size_t position, const std::string& token, const nlohmann::detail::exception& /*error*/) {
    constexpr std::size_t kShownToken = 32;
    std::string shown = token.substr(0, kShownToken);
    if (token.size() > kShownToken) {
      shown += "...";
    }
    return fail(codes::kSyntax, "profile is not valid JSON: syntax error at byte " + std::to_string(position) +
                                    " near '" + shown + "'");
  }
  // NOLINTEND(readability-identifier-naming)

  [[nodiscard]] std::optional<diag::Diagnostic>& error() noexcept { return error_; }

 private:
  struct Frame {
    bool array = false;
    std::size_t items = 0;
    std::set<std::string> keys;  // an object's member names so far
  };

  /// Refuses a member name already used in the innermost object
  /// (Q-TAPEOUT-108): nlohmann's DOM builder would keep the last value.
  bool unique(const json::string_t& name) {
    if (frames_.empty() || frames_.back().keys.insert(name).second) {
      return true;
    }
    return fail(codes::kDuplicate, "profile key \"" + name + "\" appears more than once in one object");
  }

  /// Counts one value inside the innermost array.
  bool item() {
    if (frames_.empty() || !frames_.back().array) {
      return true;
    }
    if (++frames_.back().items <= limits_.max_array_items) {
      return true;
    }
    return fail(codes::kArrayLimit, "profile array limit exceeded: an array has more than " +
                                        std::to_string(limits_.max_array_items) + " items");
  }

  bool open(bool array) {
    if (frames_.size() >= limits_.max_depth) {
      return fail(codes::kDepthLimit,
                  "profile depth limit exceeded: nesting deeper than " + std::to_string(limits_.max_depth));
    }
    frames_.push_back(Frame{array, 0, {}});
    return true;
  }

  bool text(const json::string_t& value) {
    if (value.size() <= limits_.max_string_bytes) {
      return true;
    }
    return fail(codes::kStringLimit, "profile string limit exceeded: a string or key is longer than " +
                                         std::to_string(limits_.max_string_bytes) + " bytes");
  }

  bool fail(std::string_view code, std::string text) {
    if (!error_) {
      error_ = diag::make(code, std::move(text));
    }
    return false;
  }

  nlohmann::detail::json_sax_dom_parser<json> dom_;
  const ProfileLimits& limits_;
  std::vector<Frame> frames_;
  std::optional<diag::Diagnostic> error_;
};

}  // namespace

std::optional<diag::Diagnostic> parse_bounded(std::string_view text, const ProfileLimits& limits, json& out) {
  if (text.size() > limits.max_bytes) {
    return diag::make(codes::kSizeLimit, "profile size limit exceeded: " + std::to_string(text.size()) +
                                             " bytes, at most " + std::to_string(limits.max_bytes));
  }
  json root;
  LimitHandler handler(root, limits);
  const bool ok = json::sax_parse(text, &handler, json::input_format_t::json, true, false);
  if (!ok || handler.error()) {
    if (handler.error()) {
      return std::move(*handler.error());
    }
    return diag::make(codes::kSyntax, "profile is not valid JSON");
  }
  out = std::move(root);
  return std::nullopt;
}

}  // namespace hefesto::tapeout::shuttle::detail
