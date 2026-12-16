// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: ABI (created by SCAFFOLD; later rounds append their module).

#include "hefesto/plugin/abi/host_installers.hpp"

namespace hefesto::plugin::abi {

void install_all_host_functions(HostFunctionTable& table) {
  abi::install_host_functions(table);
  diag::install_host_functions(table);
  manifest::install_host_functions(table);
  registry::install_host_functions(table);
  loader::install_host_functions(table);
  perm::install_host_functions(table);
  bridge::install_host_functions(table);
  cmd::install_host_functions(table);
  io::install_host_functions(table);
  snapshot::install_host_functions(table);
  thread::install_host_functions(table);
}

}  // namespace hefesto::plugin::abi
