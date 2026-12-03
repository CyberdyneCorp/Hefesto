// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-NNN codes, included by src/core/src/tapeout/codes.cpp
// inside its HEFESTO_TAPEOUT_CODE table. Assembles one fragment per
// subdirectory, each included only when it exists, in the fixed ranges of
// openspec/changes/m13-tapeout-signoff/design.md D3 so that workstreams
// never collide:
//   MODEL 001-099      model/codes.inc (model/, profile/, run/)
//   STRUCT 100-199     structure/codes.inc
//   LAYERS 200-249     xml/codes.inc, layers/codes.inc
//   ENGINE 250-299     session/codes.inc, drc/codes.inc, antenna/codes.inc
//   KLAYOUT 300-399    klayout/codes.inc
//   PROVIDERS 400-449  providers/codes.inc
//   PINS 450-499       pins/codes.inc
//   WAIVE 500-549      waivers/codes.inc
//   REPORT 550-599     report/codes.inc
//   CMD 600-649        cmd/codes.inc
//   VIEW 650-699       view/codes.inc
// A fragment line reads
//   HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-001", error, "One-line summary.")
// No include guard: this is a table fragment.
// Owner: SCAFFOLD. Never edit: every subdirectory already has its block.

#if __has_include("tapeout/signoff/model/codes.inc")
#include "tapeout/signoff/model/codes.inc"
#endif
#if __has_include("tapeout/signoff/profile/codes.inc")
#include "tapeout/signoff/profile/codes.inc"
#endif
#if __has_include("tapeout/signoff/run/codes.inc")
#include "tapeout/signoff/run/codes.inc"
#endif
#if __has_include("tapeout/signoff/structure/codes.inc")
#include "tapeout/signoff/structure/codes.inc"
#endif
#if __has_include("tapeout/signoff/xml/codes.inc")
#include "tapeout/signoff/xml/codes.inc"
#endif
#if __has_include("tapeout/signoff/layers/codes.inc")
#include "tapeout/signoff/layers/codes.inc"
#endif
#if __has_include("tapeout/signoff/session/codes.inc")
#include "tapeout/signoff/session/codes.inc"
#endif
#if __has_include("tapeout/signoff/drc/codes.inc")
#include "tapeout/signoff/drc/codes.inc"
#endif
#if __has_include("tapeout/signoff/antenna/codes.inc")
#include "tapeout/signoff/antenna/codes.inc"
#endif
#if __has_include("tapeout/signoff/klayout/codes.inc")
#include "tapeout/signoff/klayout/codes.inc"
#endif
#if __has_include("tapeout/signoff/providers/codes.inc")
#include "tapeout/signoff/providers/codes.inc"
#endif
#if __has_include("tapeout/signoff/pins/codes.inc")
#include "tapeout/signoff/pins/codes.inc"
#endif
#if __has_include("tapeout/signoff/waivers/codes.inc")
#include "tapeout/signoff/waivers/codes.inc"
#endif
#if __has_include("tapeout/signoff/report/codes.inc")
#include "tapeout/signoff/report/codes.inc"
#endif
#if __has_include("tapeout/signoff/cmd/codes.inc")
#include "tapeout/signoff/cmd/codes.inc"
#endif
#if __has_include("tapeout/signoff/view/codes.inc")
#include "tapeout/signoff/view/codes.inc"
#endif
