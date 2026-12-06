// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Process start-up of the operations services (openspec/changes/
// m13-operations design D4, D6): one call at the top of main() of
// hefesto-cli, the desktop and (round 2) hefesto-simd.
//
// Owner: SCAFFOLD (CRASH fills the crash part, CRYPTO the crypto part).

#pragma once

#include "hefesto/ops/ports.hpp"

namespace hefesto::platform_ops {

/// Installs the crypto service (hefesto/platform/signature.hpp when this
/// build has src/platform_crypto; nothing otherwise).
void install_crypto_port() noexcept;

/// Installs the POSIX system probe (OS name and version, architecture,
/// glibc version, physical memory) as ops::system_probe().
void install_system_probe() noexcept;

/// Installs the crypto service, builds the reports of earlier crashes from
/// their raw records (<app state>/CrashReports/pending/), and installs the
/// crash handler for this process; the record file is deleted at a clean
/// exit. Never throws and never stops the process from starting.
void install_process_services(ops::ProcessKind kind) noexcept;

}  // namespace hefesto::platform_ops
