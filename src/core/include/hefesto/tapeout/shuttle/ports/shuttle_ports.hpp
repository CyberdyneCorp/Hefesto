// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ShuttlePorts: the sign-off, seal-ring and fill ports one export uses
// (openspec/changes/m13-tapeout-shuttle/design.md D4). The command and the
// wizard take them from the session, so tests inject scripted ports
// (ports/scripted_ports.hpp). stub_ports() is what a build without the
// parallel changes' adapters uses; it can never make a package ready.
//
// Owner: SCAFFOLD; INTEGRATION replaces the stubs with adapters in
// default_ports() once each parallel change is on main (design D1, R3).

#pragma once

#include <memory>

#include "hefesto/tapeout/shuttle/ports/fill_port.hpp"
#include "hefesto/tapeout/shuttle/ports/sealring_port.hpp"
#include "hefesto/tapeout/shuttle/ports/signoff_port.hpp"

namespace hefesto::tapeout::shuttle {

struct ShuttlePorts {
  std::shared_ptr<SignoffPort> signoff;
  std::shared_ptr<SealRingPort> seal_ring;
  std::shared_ptr<FillPort> fill;
};

/// StubSignoffPort, StubSealRingPort and StubFillPort.
[[nodiscard]] ShuttlePorts stub_ports();

/// The ports of this build: the adapters that have landed, stubs for the
/// rest. Today every port is a stub.
[[nodiscard]] ShuttlePorts default_ports();

}  // namespace hefesto::tapeout::shuttle
