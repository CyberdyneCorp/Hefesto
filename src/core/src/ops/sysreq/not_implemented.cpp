// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of the system-requirements contract (OPS-NOTIMPL-001 until
// round 2).
//
// Owner: SYSREQ (stub by SCAFFOLD).

#include "hefesto/ops/not_implemented.hpp"
#include "hefesto/ops/sysreq/sysreq.hpp"

namespace hefesto::ops::sysreq {

diag::Outcome<Table> read_table(std::string_view /*json*/) {
  return not_implemented("system-requirements table");
}

SystemReport check_system(const SystemProbe& /*probe*/, const Table& /*table*/) {
  return {};
}

std::string format(const SystemReport& /*report*/) {
  return {};
}

}  // namespace hefesto::ops::sysreq
