// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Ed25519 signature verification and SHA-256 digests, the crypto service of
// update manifests and plugin packages (Q-TAPEOUT-154; m13-operations design
// D4 and D7). Implemented by CryptoKit on macOS (src/cryptokit_bridge.swift)
// and by the pinned static libsodium on Linux (src/signature_sodium.cpp).
//
// The core may include this header (target hefesto::platform_crypto_headers)
// but never links an implementation: executables and tests link
// hefesto::platform_crypto. Only verification is offered; signing happens
// outside the product (tools/ops/sign_manifest.py, the release job).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hefesto::platform {

/// SHA-256 digest bytes.
using Sha256Digest = std::array<std::uint8_t, 32>;

/// True when `signature` is a valid Ed25519 signature (RFC 8032, pure
/// Ed25519, no context) of `message` under `public_key`. False for an invalid
/// key encoding, a malformed signature or a mismatch; never throws.
[[nodiscard]] bool verify_ed25519(std::span<const std::uint8_t, 32> public_key,
                                  std::span<const std::uint8_t> message,
                                  std::span<const std::uint8_t, 64> signature) noexcept;

/// SHA-256 of `data` in one call.
[[nodiscard]] Sha256Digest sha256(std::span<const std::uint8_t> data) noexcept;

/// Incremental SHA-256 for data that arrives in pieces (an artifact being
/// downloaded). `finish()` returns the digest of everything given to
/// `update()` since construction or the previous `finish()`, and starts a new
/// digest. Neither copyable nor movable: the state may hold a platform handle.
class Sha256Stream {
 public:
  Sha256Stream() noexcept;
  ~Sha256Stream();
  Sha256Stream(const Sha256Stream&) = delete;
  Sha256Stream& operator=(const Sha256Stream&) = delete;
  Sha256Stream(Sha256Stream&&) = delete;
  Sha256Stream& operator=(Sha256Stream&&) = delete;

  void update(std::span<const std::uint8_t> data) noexcept;
  [[nodiscard]] Sha256Digest finish() noexcept;

 private:
  // libsodium's crypto_hash_sha256_state (104 bytes) on Linux; one handle to
  // the CryptoKit hasher on macOS.
  alignas(16) std::array<std::byte, 128> state_{};
};

}  // namespace hefesto::platform
