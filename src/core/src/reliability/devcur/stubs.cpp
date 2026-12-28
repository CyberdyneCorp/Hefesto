// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of reliability/devcur: CORE-NOTIMPL-017 until the workstream
// lands it.
//
// Owner: DEVCUR (stubs by SCAFFOLD).

#include "hefesto/reliability/devcur/devcur.hpp"

#include "hefesto/reliability/not_implemented.hpp"

namespace hefesto::reliability {

diag::Outcome<DeviceCurrentMap> parse_device_current_map(std::string_view /*text*/, const Limits& /*limits*/) {
  return not_implemented("device-current maps");
}

}  // namespace hefesto::reliability
