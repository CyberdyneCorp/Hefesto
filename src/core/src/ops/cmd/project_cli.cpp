// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-operations tasks.md 2.4):
// `hefesto-cli --new-project` reports OPS-NOTIMPL-001 and exits 2.
//
// Owner: PROJECT (stub by SCAFFOLD).

#include "hefesto/ops/cmd/project.hpp"
#include "hefesto/ops/not_implemented.hpp"

namespace hefesto::ops::cmd {

int run_new_project_cli(const CliNewProjectOptions& /*options*/, const CliIo& io) {
  io.sink.emit(not_implemented("hefesto-cli --new-project"));
  return kCliUsage;
}

}  // namespace hefesto::ops::cmd
