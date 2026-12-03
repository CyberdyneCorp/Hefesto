// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SHUTTLE-* codes (capability tapeout-shuttle-packages;
// openspec/changes/m13-tapeout-shuttle/design.md D3), included by
// tapeout/codes.cpp. Number ranges, one per workstream, so parallel work
// never collides:
//   001-099  SCAFFOLD (ports, stubs)      this file
//   100-199  PROFILE                      tapeout/shuttle/profile/codes.inc
//   200-299  META                         tapeout/shuttle/meta/codes.inc
//   300-399  PACKAGE                      tapeout/shuttle/package/codes.inc
//   400-499  CMD                          tapeout/shuttle/cmd/codes.inc
// Each fragment is compiled in only once it exists. Document every code in
// docs/diagnostics/codes/tapeout.md (section SHUTTLE) and regenerate its table
// with `hefesto-cli --diagnostic-codes=tapeout`.
//
// Owner: SCAFFOLD (this file and the 001-099 rows).

HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-001", error, "The profile requires a seal ring, the seal-ring generator is not available in this build and no cell matches the profile's seal-ring pattern; export stops unless `-draft` is given.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-002", error, "The profile requires fill, the fill generator is not available in this build and no cell matches the profile's fill pattern; export stops unless `-draft` is given.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SHUTTLE-003", warning, "The sign-off checklist is not available in this build; every profile check is `not-run` and the package is not ready.")

#if __has_include("tapeout/shuttle/profile/codes.inc")
#include "tapeout/shuttle/profile/codes.inc"
#endif
#if __has_include("tapeout/shuttle/meta/codes.inc")
#include "tapeout/shuttle/meta/codes.inc"
#endif
#if __has_include("tapeout/shuttle/package/codes.inc")
#include "tapeout/shuttle/package/codes.inc"
#endif
#if __has_include("tapeout/shuttle/cmd/codes.inc")
#include "tapeout/shuttle/cmd/codes.inc"
#endif
