// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of the telemetry contract (OPS-NOTIMPL-001 until round 2).
//
// Owner: TELEMETRY (stub by SCAFFOLD).

#include "hefesto/ops/not_implemented.hpp"
#include "hefesto/ops/telemetry/telemetry.hpp"

namespace hefesto::ops::telemetry {

diag::Outcome<std::string> to_json(const Record& /*record*/) {
  return not_implemented("telemetry records");
}

}  // namespace hefesto::ops::telemetry
