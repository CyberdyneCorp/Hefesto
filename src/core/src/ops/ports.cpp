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
std::atomic<RefreshModules> g_refresh_modules{nullptr};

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

void set_module_refresh(RefreshModules refresh) noexcept {
  g_refresh_modules.store(refresh, std::memory_order_release);
}

void refresh_crash_modules() noexcept {
  if (const RefreshModules refresh = g_refresh_modules.load(std::memory_order_acquire)) {
    refresh();
  }
}

}  // namespace hefesto::ops
