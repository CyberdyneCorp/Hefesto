// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD (scaffold: the system probe only; CRASH and CRYPTO fill
// the rest).

#include "hefesto/platform_ops/services.hpp"

namespace hefesto::platform_ops {

void install_crypto_port() noexcept {}

void install_process_services(ops::ProcessKind /*kind*/) noexcept {
  install_crypto_port();
  install_system_probe();
}

}  // namespace hefesto::platform_ops
