// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading untrusted hf_value trees (capability plugin-api, requirements
// "Panels and views", "Overlays", "Plugin input limits"): the panel tree
// and the overlay dataset are both written by the plugin as property
// lists, a LIST whose first item is a STRING head followed by key/value
// pairs ([head key1 value1 key2 value2 ...]). Every value is read within
// its struct_size, list items with the stride of the first item's
// struct_size (hefesto/plugin.h rules 3 and 4). A refusal is thrown as a
// Refusal and turned into a Diagnostic by catch_refusal at the module's
// entry point, so the readers stay linear. Internal to plugin/panel and
// plugin/overlay. Owner: PANEL (openspec/changes/m13-plugins design D20).

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"

namespace hefesto::plugin::detail {

/// The two codes a module refuses with: a malformed value, a value past a cap.
struct RefusalCodes {
  std::string_view malformed;
  std::string_view limit;
};

/// A refusal raised while reading; `limit` selects RefusalCodes::limit.
struct Refusal {
  bool limit = false;
  std::string text;
};

[[noreturn]] void refuse_malformed(std::string text);
[[noreturn]] void refuse_limit(std::string text);

/// One plugin hf_value copied within its struct_size; a null pointer or a
/// struct_size below the `kind` field is malformed.
[[nodiscard]] hf_value read_value(const hf_value* raw, std::string_view what);

/// The items of a LIST value (`what` names it), at most `cap` of them
/// (refuse_limit past it, before any item is read).
class ListView {
 public:
  ListView(const hf_value& list, std::string_view what, std::uint64_t cap);
  [[nodiscard]] std::uint64_t size() const noexcept { return count_; }
  [[nodiscard]] hf_value operator[](std::uint64_t index) const;

 private:
  const unsigned char* bytes_ = nullptr;
  std::uint32_t stride_ = 0;
  std::uint64_t count_ = 0;
  std::string what_;
};

/// A property list [head key value ...]: the head and its pairs, keys unique
/// and checked against `allowed`; take() marks a key used.
class PropertyList {
 public:
  PropertyList(const hf_value& list, std::string_view what, std::span<const std::string_view> allowed);
  [[nodiscard]] const std::string& head() const noexcept { return head_; }
  [[nodiscard]] const std::string& what() const noexcept { return what_; }
  /// The value of `key`, or nullptr when absent.
  [[nodiscard]] const hf_value* find(std::string_view key) const noexcept;
  /// The value of `key`; malformed when absent.
  [[nodiscard]] const hf_value& require(std::string_view key) const;
  /// `<what> key \`<key>\`` for messages.
  [[nodiscard]] std::string key_name(std::string_view key) const;

 private:
  std::string what_;
  std::string head_;
  std::vector<std::pair<std::string, hf_value>> pairs_;
};

/// A STRING value as UTF-8 text without NUL, at most `cap` bytes.
[[nodiscard]] std::string text_of(const hf_value& value, std::string_view what, std::size_t cap);
/// A STRING value as raw bytes (no UTF-8 check; Q-PLUGIN-61), at most `cap`.
[[nodiscard]] std::string bytes_of(const hf_value& value, std::string_view what, std::size_t cap);
[[nodiscard]] std::int64_t int_of(const hf_value& value, std::string_view what);
/// An INT or DOUBLE value as a double.
[[nodiscard]] double number_of(const hf_value& value, std::string_view what);
/// number_of, refused when not finite.
[[nodiscard]] double finite_of(const hf_value& value, std::string_view what);
[[nodiscard]] bool bool_of(const hf_value& value, std::string_view what);

/// Runs `read` and turns a Refusal into `codes`' Diagnostic.
template <class T, class Read>
[[nodiscard]] hefesto::diag::Outcome<T> catch_refusal(const RefusalCodes& codes, Read&& read) {
  try {
    return std::forward<Read>(read)();
  } catch (const Refusal& r) {
    return hefesto::diag::make(r.limit ? codes.limit : codes.malformed, r.text);
  }
}

}  // namespace hefesto::plugin::detail
