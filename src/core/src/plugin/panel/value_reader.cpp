// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// See value_reader.hpp. Owner: PANEL.

#include "plugin/panel/value_reader.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/abi/struct_reader.hpp"

namespace hefesto::plugin::detail {

namespace {

constexpr std::uint32_t kMinValueSize = offsetof(hf_value, kind) + sizeof(std::int32_t);

std::string_view kind_name(std::int32_t kind) noexcept {
  switch (kind) {
    case HF_VALUE_NONE:
      return "none";
    case HF_VALUE_INT:
      return "int";
    case HF_VALUE_DOUBLE:
      return "double";
    case HF_VALUE_STRING:
      return "string";
    case HF_VALUE_BOOL:
      return "bool";
    case HF_VALUE_LIST:
      return "list";
    default:
      return "unknown kind";
  }
}

void expect_kind(const hf_value& value, std::int32_t kind, std::string_view what) {
  if (value.kind != kind) {
    refuse_malformed(std::string{what} + " must be a " + std::string{kind_name(kind)} + ", not a " +
                     std::string{kind_name(value.kind)});
  }
}

std::string_view raw_view(const hf_value& value, std::string_view what, std::size_t cap) {
  expect_kind(value, HF_VALUE_STRING, what);
  if (value.s.len > cap) {
    refuse_limit(std::string{what} + " is longer than " + std::to_string(cap) + " bytes");
  }
  if (value.s.data == nullptr && value.s.len != 0) {
    refuse_malformed(std::string{what} + " is a null pointer with a length");
  }
  return value.s.len == 0 ? std::string_view{} : std::string_view{value.s.data, value.s.len};
}

}  // namespace

void refuse_malformed(std::string text) {
  throw Refusal{false, std::move(text)};
}

void refuse_limit(std::string text) {
  throw Refusal{true, std::move(text)};
}

hf_value read_value(const hf_value* raw, std::string_view what) {
  const auto value = abi::read_struct<hf_value>(raw);
  if (!value || value->struct_size < kMinValueSize) {
    refuse_malformed(std::string{what} + " is a null value or its struct_size is too small");
  }
  return *value;
}

ListView::ListView(const hf_value& list, std::string_view what, std::uint64_t cap) : what_{what} {
  expect_kind(list, HF_VALUE_LIST, what);
  if (list.count > cap) {
    refuse_limit(what_ + " has " + std::to_string(list.count) + " items; at most " + std::to_string(cap));
  }
  count_ = list.count;
  if (count_ == 0) {
    return;
  }
  if (list.items == nullptr) {
    refuse_malformed(what_ + " is a null list with a count");
  }
  bytes_ = reinterpret_cast<const unsigned char*>(list.items);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  stride_ = abi::peek_struct_size(list.items);
  if (stride_ < kMinValueSize) {
    refuse_malformed(what_ + ": the struct_size of its first item is too small");
  }
}

hf_value ListView::operator[](std::uint64_t index) const {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-bounds-pointer-arithmetic)
  const auto* item = reinterpret_cast<const hf_value*>(bytes_ + index * stride_);
  const hf_value value = read_value(item, what_);
  if (value.struct_size != stride_) {
    refuse_malformed(what_ + ": its items carry different struct_size values");
  }
  return value;
}

PropertyList::PropertyList(const hf_value& list, std::string_view what, std::span<const std::string_view> allowed)
    : what_{what} {
  const ListView items{list, what, UINT64_MAX};
  if (items.size() == 0 || items.size() % 2 == 0 || items.size() > 1 + 2 * std::uint64_t{allowed.size()}) {
    refuse_malformed(what_ + " must be [head key value ...] with a value for every key");
  }
  head_ = text_of(items[0], what_ + " head", abi::kMaxDescriptorString);
  for (std::uint64_t k = 1; k < items.size(); k += 2) {
    std::string key = text_of(items[k], what_ + " key", abi::kMaxDescriptorString);
    if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
      refuse_malformed(what_ + " has an unknown key `" + key + "`");
    }
    if (find(key) != nullptr) {
      refuse_malformed(what_ + " has the key `" + key + "` twice");
    }
    pairs_.emplace_back(std::move(key), items[k + 1]);
  }
}

const hf_value* PropertyList::find(std::string_view key) const noexcept {
  for (const auto& [k, v] : pairs_) {
    if (k == key) {
      return &v;
    }
  }
  return nullptr;
}

const hf_value& PropertyList::require(std::string_view key) const {
  const hf_value* value = find(key);
  if (value == nullptr) {
    refuse_malformed(what_ + " has no key `" + std::string{key} + "`");
  }
  return *value;
}

std::string PropertyList::key_name(std::string_view key) const {
  return what_ + " key `" + std::string{key} + "`";
}

std::string text_of(const hf_value& value, std::string_view what, std::size_t cap) {
  const std::string_view view = raw_view(value, what, cap);
  if (!abi::valid_utf8(view) || view.find('\0') != std::string_view::npos) {
    refuse_malformed(std::string{what} + " is not UTF-8 text without NUL");
  }
  return std::string{view};
}

std::string bytes_of(const hf_value& value, std::string_view what, std::size_t cap) {
  return std::string{raw_view(value, what, cap)};
}

std::int64_t int_of(const hf_value& value, std::string_view what) {
  expect_kind(value, HF_VALUE_INT, what);
  return value.i;
}

double number_of(const hf_value& value, std::string_view what) {
  if (value.kind == HF_VALUE_INT) {
    return static_cast<double>(value.i);
  }
  expect_kind(value, HF_VALUE_DOUBLE, what);
  return value.d;
}

double finite_of(const hf_value& value, std::string_view what) {
  const double d = number_of(value, what);
  if (!std::isfinite(d)) {
    refuse_malformed(std::string{what} + " is not a finite number");
  }
  return d;
}

bool bool_of(const hf_value& value, std::string_view what) {
  expect_kind(value, HF_VALUE_BOOL, what);
  if (value.i != 0 && value.i != 1) {
    refuse_malformed(std::string{what} + " is a bool other than 0 or 1");
  }
  return value.i == 1;
}

}  // namespace hefesto::plugin::detail
