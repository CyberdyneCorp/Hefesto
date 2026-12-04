// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `block import | update | detach | list | info | representation`
// (digital-flow-block-import "Block commands"; Q-DIGITAL-11). Scaffold:
// every subcommand answers CORE-NOTIMPL-012 (tasks.md 5.6 replaces them).
//
// Owner: BLOCK/IMPORT (core workstream).

#include "digital/cmd/subcommands.hpp"
#include "hefesto/digital/cmd/commands.hpp"
#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital::detail {

std::vector<Subcommand> block_store_subcommands() {
  return {
      {"import", "<source> [-macro <name>] [-view <file> <view id>]... [-name <n>]",
       not_implemented_handler("block", "import")},
      {"update", "<name> [-yes]", not_implemented_handler("block", "update")},
      {"detach", "<name> <new name>", not_implemented_handler("block", "detach")},
      {"list", "", not_implemented_handler("block", "list")},
      {"info", "<name>", not_implemented_handler("block", "info")},
      {"representation", "<name> abstract|full", not_implemented_handler("block", "representation")},
  };
}

}  // namespace hefesto::digital::detail

namespace hefesto::digital {

int run_cli_block_import(const CliBlockImportOptions& /*options*/, editor::EditorState& /*editor*/,
                         diag::DiagnosticSink& sink) {
  sink.emit(not_implemented("hefesto-cli --block-import"));
  return 1;
}

}  // namespace hefesto::digital
