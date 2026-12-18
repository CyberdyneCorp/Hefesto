// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/script: script plugins implement no host function of their own;
// their Tcl commands call the table the other modules fill
// (hefesto/plugin/script/script_plugin.hpp). Kept as the module's no-op
// installer of the scaffold contract. Owner: SCRIPT.

#include "hefesto/plugin/script/script_plugin.hpp"

namespace hefesto::plugin::script {

void install_host_functions(abi::HostFunctionTable& /*table*/) {}

}  // namespace hefesto::plugin::script
