// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-operations tasks.md 2.4):
// `hefesto-cli --check-system` reports OPS-NOTIMPL-001 and exits 2.
//
// Owner: SYSREQ (stub by SCAFFOLD).

#include "hefesto/ops/cmd/cli.hpp"
#include "hefesto/ops/not_implemented.hpp"

namespace hefesto::ops::cmd {

int run_check_system_cli(const CliIo& io) {
  io.sink.emit(not_implemented("hefesto-cli --check-system"));
  return kCliUsage;
}

}  // namespace hefesto::ops::cmd
