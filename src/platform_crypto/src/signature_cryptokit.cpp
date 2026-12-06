// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto/platform/signature.hpp on macOS: forwards to the CryptoKit bridge
// (cryptokit_bridge.swift). The stream state holds one opaque handle.

#include "hefesto/platform/signature.hpp"

#include <cstring>

extern "C" {
int hefesto_ck_verify_ed25519(const std::uint8_t* public_key, const std::uint8_t* message,
                              std::ptrdiff_t message_count, const std::uint8_t* signature);
void hefesto_ck_sha256(const std::uint8_t* data, std::ptrdiff_t count, std::uint8_t* out);
void* hefesto_ck_sha256_new();
void hefesto_ck_sha256_update(void* handle, const std::uint8_t* data, std::ptrdiff_t count);
void hefesto_ck_sha256_finish(void* handle, std::uint8_t* out);
void hefesto_ck_sha256_free(void* handle);
}

namespace hefesto::platform {

namespace {

std::ptrdiff_t count_of(std::span<const std::uint8_t> data) noexcept {
  return static_cast<std::ptrdiff_t>(data.size());
}

void* handle_of(const std::array<std::byte, 128>& state) noexcept {
  void* handle = nullptr;
  std::memcpy(&handle, state.data(), sizeof handle);
  return handle;
}

}  // namespace

bool verify_ed25519(std::span<const std::uint8_t, 32> public_key, std::span<const std::uint8_t> message,
                    std::span<const std::uint8_t, 64> signature) noexcept {
  return hefesto_ck_verify_ed25519(public_key.data(), message.data(), count_of(message), signature.data()) == 1;
}

Sha256Digest sha256(std::span<const std::uint8_t> data) noexcept {
  Sha256Digest digest{};
  hefesto_ck_sha256(data.data(), count_of(data), digest.data());
  return digest;
}

Sha256Stream::Sha256Stream() noexcept {
  void* handle = hefesto_ck_sha256_new();
  std::memcpy(state_.data(), &handle, sizeof handle);
}

Sha256Stream::~Sha256Stream() { hefesto_ck_sha256_free(handle_of(state_)); }

void Sha256Stream::update(std::span<const std::uint8_t> data) noexcept {
  hefesto_ck_sha256_update(handle_of(state_), data.data(), count_of(data));
}

Sha256Digest Sha256Stream::finish() noexcept {
  Sha256Digest digest{};
  hefesto_ck_sha256_finish(handle_of(state_), digest.data());
  return digest;
}

}  // namespace hefesto::platform
