// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The ports of this build (openspec/changes/m13-tapeout-shuttle design.md
// D1 R3, D4, task 11.1): the sign-off checklist, seal-ring and fill
// adapters; without a session, the seal-ring and fill stubs.
//
// Owner: INTEGRATION.

#include <memory>

#include "hefesto/cmd/context.hpp"
#include "hefesto/tapeout/shuttle/ports/fill_adapter.hpp"
#include "hefesto/tapeout/shuttle/ports/sealring_adapter.hpp"
#include "hefesto/tapeout/shuttle/ports/shuttle_ports.hpp"
#include "hefesto/tapeout/shuttle/ports/signoff_adapter.hpp"

namespace hefesto::tapeout::shuttle {

ShuttlePorts default_ports() {
  return ShuttlePorts{std::make_shared<ChecklistSignoffPort>(), std::make_shared<StubSealRingPort>(),
                      std::make_shared<StubFillPort>()};
}

ShuttlePorts session_ports(cmd::CommandContext& ctx, editor::EditorState& editor,
                           const std::filesystem::path& ring_dir) {
  ChecklistPortOptions options;
  options.services = &ctx.services();
  options.magic_compat = ctx.project().compat.magic_compat;
  return ShuttlePorts{std::make_shared<ChecklistSignoffPort>(options),
                      std::make_shared<SealRingSessionPort>(ctx, editor, ring_dir),
                      std::make_shared<FillSessionPort>(ctx, editor, ring_dir.parent_path() / "shuttle-fill")};
}

}  // namespace hefesto::tapeout::shuttle
