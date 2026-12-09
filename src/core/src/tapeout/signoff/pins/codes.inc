// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// TAPEOUT-SIGNOFF-450..499: pin and power-pin items (pins/), included by
// tapeout/signoff/codes.inc (openspec/changes/m13-tapeout-signoff/design.md
// D3, D10, Q-TAPEOUT-69). Documented in docs/diagnostics/codes/tapeout.md
// "Sign-off" > "PINS". No include guard: a table fragment.
//
// Owner: PINS.

HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-450", info, "The pin item is not-applicable because the profile has no pin template, or the power-pin item because the profile names no power pins.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-451", error, "required file not provided: the profile needs a LEF or Verilog file that the run request does not give.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-452", error, "A pin template DEF, LEF or Verilog file cannot be read or parsed.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-453", error, "Pin <name> not found in the LEF: a pin of the template is missing.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-454", error, "Port <name> has different dimensions in the LEF and the template: another layer or rectangle.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-455", error, "The LEF has a signal pin the template does not have.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-456", error, "A pin shape of the LEF is not on an allowed pin layer of the profile.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-457", error, "A required power or ground pin is not a port of the Verilog top module.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-458", error, "A required power or ground pin is not a pin of the LEF.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-459", error, "<pin> does not have a corresponding 'USE GROUND ;' (or 'USE POWER ;') in the LEF.")
HEFESTO_TAPEOUT_CODE("TAPEOUT-SIGNOFF-460", error, "A LEF or DEF pin input is over a limit: larger than 256 MiB, or more than 1 048 576 pins and pin shapes (Q-TAPEOUT-249).")
