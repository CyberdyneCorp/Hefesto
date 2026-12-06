// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// OPS-CRASH-* codes (capability hefesto-product-operations "Opt-in crash
// reporting", "Crash report storage and preview", "Operations input
// limits"; openspec/changes/m13-operations design D6, D18), included by
// ops/codes.cpp. Document every code in docs/diagnostics/codes/ops.md
// (section CRASH).
//
// Owner: CRASH.

HEFESTO_OPS_CODE("OPS-CRASH-001", warning, "A crash raw record is not exactly 16384 bytes (limit: the fixed record size); it is discarded.")
HEFESTO_OPS_CODE("OPS-CRASH-002", warning, "A crash raw record does not start with the record magic; it is discarded.")
HEFESTO_OPS_CODE("OPS-CRASH-003", warning, "A crash raw record has an unsupported version, process or count (over 128 frames, 64 modules or 32 codes); it is discarded.")
HEFESTO_OPS_CODE("OPS-CRASH-004", warning, "A crash report would be larger than 256 KiB (limit: crash report JSON); it is not written and the raw record is kept for one more launch.")
HEFESTO_OPS_CODE("OPS-CRASH-005", error, "No pending crash report has this id (ids are 32 lower-case hexadecimal digits).")
HEFESTO_OPS_CODE("OPS-CRASH-006", info, "More than 20 crash reports are pending (limit: pending reports); the oldest are deleted.")
HEFESTO_OPS_CODE("OPS-CRASH-007", warning, "The sent-report log is larger than 1 MiB (limit: sent-report log); it is pruned to 90 days and then truncated to its newest lines.")
HEFESTO_OPS_CODE("OPS-CRASH-008", error, "The crash report folder cannot be read or written.")
HEFESTO_OPS_CODE("OPS-CRASH-009", error, "Usage: crashreport list | show <id> | send <id> | delete <id>|all.")
