// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD.

#include "hefesto/ops/ports.hpp"

#include <atomic>

namespace hefesto::ops {

namespace {

std::atomic<CryptoPort::VerifyEd25519> g_verify{nullptr};
std::atomic<CryptoPort::Sha256> g_sha256{nullptr};
std::atomic<const SystemProbe*> g_probe{nullptr};

}  // namespace

std::string_view process_name(ProcessKind kind) noexcept {
  switch (kind) {
    case ProcessKind::desktop:
      return "hefesto";
    case ProcessKind::cli:
      return "hefesto-cli";
    case ProcessKind::simd:
      return "hefesto-simd";
  }
  return "hefesto";
}

CryptoPort crypto_port() noexcept {
  return CryptoPort{g_verify.load(std::memory_order_acquire), g_sha256.load(std::memory_order_acquire)};
}

void set_crypto_port(CryptoPort port) noexcept {
  g_verify.store(port.verify_ed25519, std::memory_order_release);
  g_sha256.store(port.sha256, std::memory_order_release);
}

const SystemProbe* system_probe() noexcept {
  return g_probe.load(std::memory_order_acquire);
}

void set_system_probe(const SystemProbe* probe) noexcept {
  g_probe.store(probe, std::memory_order_release);
}

}  // namespace hefesto::ops
