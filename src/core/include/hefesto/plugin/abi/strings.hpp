// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hf_str checks (capability plugin-api, Requirements "Stable C ABI" rule 4
// and "Plugin input limits"; design D5). Every string a plugin passes is
// checked before use: the length against its cap first (so a huge len is
// never scanned), then a null data pointer with a non-zero length, embedded
// NUL bytes and UTF-8 validity. Limits are the same in both magic-compat
// modes.
//
// Owner: ABI.

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"

namespace hefesto::plugin::abi {

/// Descriptor strings (names, ids, codes): 4 KiB.
inline constexpr std::size_t kMaxDescriptorString = 4 * 1024;
/// Help texts and diagnostic texts: 64 KiB.
inline constexpr std::size_t kMaxHelpText = 64 * 1024;
/// One string argument or command line: 1 MiB.
inline constexpr std::size_t kMaxStringArgument = 1024 * 1024;

/// Whether `bytes` is well-formed UTF-8 (no overlong forms, no surrogates,
/// nothing above U+10FFFF).
[[nodiscard]] bool valid_utf8(std::string_view bytes) noexcept;

/// The string `s` names, after the checks of the file comment:
/// PLUGIN-REG-004 when longer than `cap`, PLUGIN-REG-005 when malformed
/// (`what` names the field in the text). The view borrows the plugin's
/// memory: copy it before the callback returns.
[[nodiscard]] hefesto::diag::Outcome<std::string_view> check_str(hf_str s, std::size_t cap,
                                                                 std::string_view what = "string");

/// The hf_status for a check_str failure: HF_E_LIMIT for PLUGIN-REG-004,
/// HF_E_INVALID_ARG otherwise.
[[nodiscard]] hf_status status_of(const hefesto::diag::Diagnostic& failure) noexcept;

/// An hf_str over `text` (borrowed).
[[nodiscard]] inline hf_str to_hf_str(std::string_view text) noexcept {
  return hf_str{text.data(), text.size()};
}

}  // namespace hefesto::plugin::abi
