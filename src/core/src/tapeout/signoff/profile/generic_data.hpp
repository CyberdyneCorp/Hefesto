// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: the generic profiles' JSON text, embedded at configure time by
// tapeout/signoff/profile/sources.cmake.
//
// Owner: MODEL.

#pragma once

#include <array>
#include <string_view>

namespace hefesto::tapeout::signoff::detail {

struct GenericProfileText {
  std::string_view family;  // sky130, gf180mcu, ihp-sg13g2
  std::string_view json;
};

[[nodiscard]] const std::array<GenericProfileText, 3>& generic_profile_texts() noexcept;

}  // namespace hefesto::tapeout::signoff::detail
