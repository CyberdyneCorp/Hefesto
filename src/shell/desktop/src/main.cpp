// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "hefesto/platform_ops/services.hpp"
#include "hefesto/shell/shell.hpp"

int main(int argc, char** argv) {
  // m13-operations design D6 (Q-TAPEOUT-129): crash handler, reports of earlier crashes, crypto service.
  hefesto::platform_ops::install_process_services(hefesto::ops::ProcessKind::desktop);
  return hefesto::shell::run(argc, argv);
}
