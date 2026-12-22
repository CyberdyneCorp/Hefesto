// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The SHA-256 compression function over whole 64-byte blocks (FIPS 180-4,
// section 6.2.2), portable and with the CPU's SHA-256 instructions (x86
// SHA extensions, Armv8 SHA2) where present. pdk::Sha256 hashes multi-GB
// sign-off inputs (m13-tapeout-signoff design D14), where the portable
// form is the bottleneck. Both forms give the same state by construction;
// a unit test compares them on random blocks.
//
// Owner: PDK (openspec/changes/m1-core-viewer/design.md, D2).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace hefesto::pdk::detail {

using Sha256State = std::array<std::uint32_t, 8>;
using Sha256BlockFunction = void (*)(Sha256State& state, const std::uint8_t* data, std::size_t blocks) noexcept;

/// Compresses `blocks` 64-byte blocks of `data` into `state`.
void sha256_blocks_portable(Sha256State& state, const std::uint8_t* data, std::size_t blocks) noexcept;

/// The form with the CPU's SHA-256 instructions, or nullptr when this CPU
/// (or this build's target) has none.
[[nodiscard]] Sha256BlockFunction sha256_blocks_hardware() noexcept;

/// The x86 form with the schedule in 128-bit registers and BMI2 rotations
/// (AVX and BMI2 CPUs without the SHA extensions), or nullptr.
[[nodiscard]] Sha256BlockFunction sha256_blocks_vector() noexcept;

/// The hardware form when there is one, else the vector form when there is
/// one, else the portable form (chosen once).
void sha256_blocks(Sha256State& state, const std::uint8_t* data, std::size_t blocks) noexcept;

}  // namespace hefesto::pdk::detail
