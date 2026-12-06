// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto/platform/signature.hpp on Linux: the pinned static libsodium
// (hefesto::sodium, cmake/Dependencies.cmake). The stream state holds a
// crypto_hash_sha256_state in place.

#include "hefesto/platform/signature.hpp"

#include <sodium.h>

#include <new>

namespace hefesto::platform {

namespace {

static_assert(sizeof(crypto_hash_sha256_state) <= 128, "Sha256Stream::state_ is too small");
static_assert(alignof(crypto_hash_sha256_state) <= 16, "Sha256Stream::state_ is under-aligned");
static_assert(crypto_sign_PUBLICKEYBYTES == 32 && crypto_sign_BYTES == 64);
static_assert(crypto_hash_sha256_BYTES == 32);

// sodium_init() picks the fastest implementations and is safe to call from
// several threads; the function-local static runs it once.
void ensure_init() noexcept {
  static const int status = sodium_init();
  static_cast<void>(status);
}

crypto_hash_sha256_state* state_of(std::array<std::byte, 128>& storage) noexcept {
  return std::launder(reinterpret_cast<crypto_hash_sha256_state*>(storage.data()));
}

}  // namespace

bool verify_ed25519(std::span<const std::uint8_t, 32> public_key, std::span<const std::uint8_t> message,
                    std::span<const std::uint8_t, 64> signature) noexcept {
  ensure_init();
  return crypto_sign_verify_detached(signature.data(), message.data(), message.size(), public_key.data()) == 0;
}

Sha256Digest sha256(std::span<const std::uint8_t> data) noexcept {
  ensure_init();
  Sha256Digest digest{};
  crypto_hash_sha256(digest.data(), data.data(), data.size());
  return digest;
}

Sha256Stream::Sha256Stream() noexcept {
  ensure_init();
  crypto_hash_sha256_init(::new (state_.data()) crypto_hash_sha256_state);
}

Sha256Stream::~Sha256Stream() = default;  // trivially destructible C struct

void Sha256Stream::update(std::span<const std::uint8_t> data) noexcept {
  crypto_hash_sha256_update(state_of(state_), data.data(), data.size());
}

Sha256Digest Sha256Stream::finish() noexcept {
  Sha256Digest digest{};
  crypto_hash_sha256_final(state_of(state_), digest.data());
  crypto_hash_sha256_init(state_of(state_));
  return digest;
}

}  // namespace hefesto::platform
