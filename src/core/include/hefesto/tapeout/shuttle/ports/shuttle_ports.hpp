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

#include <filesystem>
#include <memory>

#include "hefesto/tapeout/shuttle/ports/fill_port.hpp"
#include "hefesto/tapeout/shuttle/ports/sealring_port.hpp"
#include "hefesto/tapeout/shuttle/ports/signoff_port.hpp"

namespace hefesto::cmd {
class CommandContext;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::shuttle {

struct ShuttlePorts {
  std::shared_ptr<SignoffPort> signoff;
  std::shared_ptr<SealRingPort> seal_ring;
  std::shared_ptr<FillPort> fill;
};

/// StubSignoffPort, StubSealRingPort and StubFillPort.
[[nodiscard]] ShuttlePorts stub_ports();

/// The ports of this build without a session (hefesto-cli --shuttle): the
/// sign-off checklist adapter (ChecklistSignoffPort, task 11.1) without the
/// session items, and the seal-ring and fill stubs.
[[nodiscard]] ShuttlePorts default_ports();

/// The ports of a running command (`shuttle export`, the wizard): the
/// sign-off checklist adapter with the session's services, the seal-ring
/// adapter on the session (SealRingSessionPort, writing the ring under
/// `ring_dir`), and the fill stub: m13-tapeout-fill's generation is not on
/// main, so FillPort stays the stub, which can never make a package ready
/// (task 11.1, Q-TAPEOUT-332).
[[nodiscard]] ShuttlePorts session_ports(cmd::CommandContext& ctx, editor::EditorState& editor,
                                         const std::filesystem::path& ring_dir);

}  // namespace hefesto::tapeout::shuttle
