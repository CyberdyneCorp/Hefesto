// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/manifest: the host functions this module implements, installed into
// each plugin's table by abi::install_all_host_functions
// (hefesto/plugin/abi/host_installers.hpp). Until the module sets a slot
// with table.set<HF_FN_...>(...), the slot answers HF_E_UNSUPPORTED and
// CORE-NOTIMPL-014. Owner: MANIFEST; created as a no-op by SCAFFOLD.

#include "hefesto/plugin/abi/host_installers.hpp"

namespace hefesto::plugin::manifest {

void install_host_functions(abi::HostFunctionTable& /*table*/) {}

}  // namespace hefesto::plugin::manifest
