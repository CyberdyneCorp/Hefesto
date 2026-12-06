// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/diag: host->emit_diagnostic (Q-PLUGIN-17; openspec/changes/
// m13-plugins design D12). Owner: ABI.

#include "hefesto/plugin/abi/host_installers.hpp"

namespace hefesto::plugin::diag {

namespace {

hf_status emit_diagnostic_impl(hf_ctx ctx, const hf_diagnostic* diagnostic) {
  return abi::slot_of(ctx)->emitter.emit(diagnostic);
}

}  // namespace

void install_host_functions(abi::HostFunctionTable& table) {
  table.set<HF_FN_EMIT_DIAGNOSTIC>(&emit_diagnostic_impl);
}

}  // namespace hefesto::plugin::diag
