// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading versioned structs from a plugin (capability plugin-api,
// Requirement "Stable C ABI" rule 3; design D5): the one place that applies
// "read only fields within struct_size; fields beyond take their default".
// read_struct<T> copies min(struct_size, sizeof(T)) bytes into a zeroed T,
// so a plugin built against an older, shorter struct gets zero for every
// field it does not know (scenario "Older plugin, newer struct"), and a
// plugin's longer, newer struct is cut to what this host knows. The copy is
// byte-wise (std::memcpy), so a misaligned plugin pointer is fine.
//
// Owner: ABI.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>
#include <type_traits>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"

namespace hefesto::plugin::abi {

/// A boundary struct: trivially copyable, starting with uint32_t struct_size.
template <class T>
concept VersionedStruct = std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T> &&
                          std::is_same_v<decltype(T::struct_size), std::uint32_t> && offsetof(T, struct_size) == 0;

/// The struct_size a plugin wrote at `p` (unaligned read).
[[nodiscard]] inline std::uint32_t peek_struct_size(const void* p) noexcept {
  std::uint32_t size = 0;
  std::memcpy(&size, p, sizeof size);
  return size;
}

/// The struct at `p` within its struct_size, zero beyond; nullopt for a null
/// pointer or a struct_size too small to hold struct_size itself.
template <VersionedStruct T>
[[nodiscard]] std::optional<T> read_struct(const void* p) noexcept {
  if (p == nullptr) {
    return std::nullopt;
  }
  const std::uint32_t size = peek_struct_size(p);
  if (size < sizeof(std::uint32_t)) {
    return std::nullopt;
  }
  T out{};
  std::memcpy(&out, p, size < sizeof(T) ? size : sizeof(T));
  return out;
}

/// Whether field `F` (a member pointer's offset and size) lies entirely
/// within a struct the plugin wrote with `struct_size` bytes.
[[nodiscard]] constexpr bool field_within(std::uint32_t struct_size, std::size_t offset, std::size_t size) noexcept {
  return offset + size <= struct_size;
}

/// `count` structs starting at `first`, read with the stride of the first
/// element's struct_size; every element must carry the same struct_size.
/// PLUGIN-REG-005 (`what` names the array) for a null pointer with a
/// non-zero count, a stride below 4 bytes, or differing sizes. The caller
/// caps `count` first.
template <VersionedStruct T>
[[nodiscard]] hefesto::diag::Outcome<std::vector<T>> read_struct_array(const void* first, std::uint64_t count,
                                                                       std::string_view what);

[[nodiscard]] hefesto::diag::Diagnostic malformed_array(std::string_view what, std::string_view why);

template <VersionedStruct T>
hefesto::diag::Outcome<std::vector<T>> read_struct_array(const void* first, std::uint64_t count,
                                                         std::string_view what) {
  std::vector<T> out;
  if (count == 0) {
    return out;
  }
  if (first == nullptr) {
    return malformed_array(what, "null pointer with a non-zero count");
  }
  const std::uint32_t stride = peek_struct_size(first);
  if (stride < sizeof(std::uint32_t)) {
    return malformed_array(what, "struct_size below 4 bytes");
  }
  out.reserve(static_cast<std::size_t>(count));
  const auto* bytes = static_cast<const unsigned char*>(first);
  for (std::uint64_t i = 0; i < count; ++i) {
    const void* element = bytes + static_cast<std::size_t>(i) * stride;
    if (peek_struct_size(element) != stride) {
      return malformed_array(what, "elements with differing struct_size");
    }
    out.push_back(*read_struct<T>(element));
  }
  return out;
}

}  // namespace hefesto::plugin::abi
