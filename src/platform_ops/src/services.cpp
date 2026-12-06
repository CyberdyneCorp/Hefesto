// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Start-up of the operations services (design D4, D6).
//
// Owner: SCAFFOLD (crash part by CRASH, crypto part by CRYPTO).

#include "hefesto/platform_ops/services.hpp"

#include <chrono>
#include <cstdlib>

#include "hefesto/ops/crash/report.hpp"
#include "hefesto/ops/crash/store.hpp"
#include "hefesto/ops/ports.hpp"
#include "hefesto/ops/state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform_ops/crash_handler.hpp"
#include "hefesto/platform_ops/symbolizer.hpp"
#include "hefesto/version.hpp"

#if defined(HEFESTO_OPS_HAVE_PLATFORM_CRYPTO)
#include "hefesto/platform/signature.hpp"
#endif

namespace hefesto::platform_ops {

namespace {

#if defined(HEFESTO_OPS_HAVE_PLATFORM_CRYPTO)
bool verify(std::span<const std::uint8_t, 32> key, std::span<const std::uint8_t> message,
            std::span<const std::uint8_t, 64> signature) noexcept {
  return platform::verify_ed25519(key, message, signature);
}

std::array<std::uint8_t, 32> digest(std::span<const std::uint8_t> data) noexcept {
  return platform::sha256(data);
}
#endif

/// The reports of earlier crashes, built from their raw records at this
/// launch (Q-TAPEOUT-129); their diagnostics are dropped here (the desktop
/// shows the pending reports themselves).
void build_pending_reports(const platform::Path& state) {
  ops::crash::BuildInfo build = ops::crash::this_build();
  if (const ops::SystemProbe* probe = ops::system_probe()) {
    build.os_name = probe->os_name();
    build.os_version = probe->os_version();
    build.arch = probe->arch();
  }
  platform::LocalFileSystem fs;
  ops::crash::Store store{fs, ops::crash_reports_dir(state)};
  store.set_in_use([](const platform::Path& path) { return record_in_use(path); });
  (void)store.process_pending(build, *make_dladdr_symbolizer(), current_report_id());
  (void)store.prune(std::chrono::system_clock::now());
}

}  // namespace

void install_crypto_port() noexcept {
#if defined(HEFESTO_OPS_HAVE_PLATFORM_CRYPTO)
  ops::set_crypto_port(ops::CryptoPort{&verify, &digest});
#endif
}

void install_process_services(ops::ProcessKind kind) noexcept {
  install_crypto_port();
  install_system_probe();
  try {
    const platform::Path state = ops::state_dir();
    build_pending_reports(state);
    install_crash_handler(kind, ops::CrashConfig{ops::crash_pending_dir(state), {}, std::string{version()}});
    ops::set_module_refresh(&refresh_modules);
    std::atexit([] { uninstall_crash_handler(); });
  } catch (...) {
    // Operations services never stop the process from starting.
  }
}

}  // namespace hefesto::platform_ops
