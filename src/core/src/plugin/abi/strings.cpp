// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: ABI (openspec/changes/m13-plugins design D5).

#include "hefesto/plugin/abi/strings.hpp"

#include <cstdint>

#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/abi/struct_reader.hpp"

namespace hefesto::plugin::abi {

namespace {

/// The length of the sequence starting with `lead` and the smallest code
/// point it may encode; 0 for an invalid lead byte.
struct Lead {
  std::size_t length;
  std::uint32_t min;
  std::uint32_t bits;
};

Lead lead_of(unsigned char c) noexcept {
  if (c < 0x80) {
    return {1, 0, c};
  }
  if ((c & 0xE0U) == 0xC0U) {
    return {2, 0x80, c & 0x1FU};
  }
  if ((c & 0xF0U) == 0xE0U) {
    return {3, 0x800, c & 0x0FU};
  }
  if ((c & 0xF8U) == 0xF0U) {
    return {4, 0x10000, c & 0x07U};
  }
  return {0, 0, 0};
}

/// Decodes one sequence at bytes[i]; returns its length, 0 when invalid.
std::size_t sequence_length(std::string_view bytes, std::size_t i) noexcept {
  const Lead lead = lead_of(static_cast<unsigned char>(bytes[i]));
  if (lead.length == 0 || i + lead.length > bytes.size()) {
    return 0;
  }
  std::uint32_t cp = lead.bits;
  for (std::size_t k = 1; k < lead.length; ++k) {
    const auto c = static_cast<unsigned char>(bytes[i + k]);
    if ((c & 0xC0U) != 0x80U) {
      return 0;
    }
    cp = (cp << 6U) | (c & 0x3FU);
  }
  const bool surrogate = cp >= 0xD800 && cp <= 0xDFFF;
  if (cp < lead.min || cp > 0x10FFFF || surrogate) {
    return 0;
  }
  return lead.length;
}

hefesto::diag::Diagnostic malformed(std::string_view what, std::string_view why) {
  return hefesto::diag::make(codes::kRegMalformed, std::string{what} + ": " + std::string{why});
}

}  // namespace

bool valid_utf8(std::string_view bytes) noexcept {
  std::size_t i = 0;
  while (i < bytes.size()) {
    const std::size_t n = sequence_length(bytes, i);
    if (n == 0) {
      return false;
    }
    i += n;
  }
  return true;
}

hefesto::diag::Outcome<std::string_view> check_str(hf_str s, std::size_t cap, std::string_view what) {
  if (s.len > cap) {
    return hefesto::diag::make(codes::kRegLimit, std::string{what} + ": " + std::to_string(s.len) +
                                                     " bytes is more than the limit of " + std::to_string(cap));
  }
  if (s.len == 0) {
    return std::string_view{};
  }
  if (s.data == nullptr) {
    return malformed(what, "null data with a non-zero length");
  }
  const std::size_t length = s.len;  // LP64: no cast (GCC -Wuseless-cast)
  const std::string_view view{s.data, length};
  if (view.find('\0') != std::string_view::npos) {
    return malformed(what, "embedded NUL byte");
  }
  if (!valid_utf8(view)) {
    return malformed(what, "not valid UTF-8");
  }
  return view;
}

hefesto::diag::Diagnostic malformed_array(std::string_view what, std::string_view why) {
  return malformed(what, why);
}

hf_status status_of(const hefesto::diag::Diagnostic& failure) noexcept {
  return failure.code == codes::kRegLimit ? HF_E_LIMIT : HF_E_INVALID_ARG;
}

}  // namespace hefesto::plugin::abi
