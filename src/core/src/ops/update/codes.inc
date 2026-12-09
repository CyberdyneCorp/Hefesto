// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// OPS-UPDATE-* codes (capability hefesto-product-operations "Desktop update
// channels", "Update manifest and verification", "Operations input
// limits"; openspec/changes/m13-operations design D9, D18), included by
// ops/codes.cpp. Document every code in docs/diagnostics/codes/ops.md
// (section UPDATE).
//
// Owner: UPDATE.

HEFESTO_OPS_CODE("OPS-UPDATE-001", error, "The update manifest is larger than 64 KiB (limit: update manifest); it is refused and no update is offered.")
HEFESTO_OPS_CODE("OPS-UPDATE-002", error, "The update signature file is larger than 512 bytes (limit: signature file) or is not one line `<key id> <base64 Ed25519 signature>`; the manifest is refused.")
HEFESTO_OPS_CODE("OPS-UPDATE-003", error, "The update signature names a key id that is not in this build's key ring; the manifest is refused.")
HEFESTO_OPS_CODE("OPS-UPDATE-004", error, "The update signature does not verify over the manifest bytes; the manifest is refused before it is parsed.")
HEFESTO_OPS_CODE("OPS-UPDATE-005", error, "The update manifest is not valid JSON or nests deeper than 8 levels (limit: update manifest JSON depth); it is refused.")
HEFESTO_OPS_CODE("OPS-UPDATE-006", error, "The update manifest lists more than 32 artifacts (limit: update manifest artifacts); it is refused.")
HEFESTO_OPS_CODE("OPS-UPDATE-007", error, "The update manifest breaks the hefesto-update/1 schema (a missing or extra field, a non-https URL, a version that is not SemVer 2.0, an unknown platform or kind, a size of 0, a SHA-256 that is not 64 hexadecimal digits); it is refused.")
HEFESTO_OPS_CODE("OPS-UPDATE-008", info, "No update: the manifest's version is not newer than the installed version (rollback refused).")
HEFESTO_OPS_CODE("OPS-UPDATE-009", warning, "The update manifest was published before the last accepted manifest of its channel (freeze refused); no update is offered.")
HEFESTO_OPS_CODE("OPS-UPDATE-010", info, "No update for this computer: the manifest has no artifact for this platform, architecture and package kind, or the OS is older than its minimum.")
HEFESTO_OPS_CODE("OPS-UPDATE-011", error, "The downloaded update does not match the signed size or SHA-256 (tampered update); it is discarded.")
HEFESTO_OPS_CODE("OPS-UPDATE-012", error, "This build has no signature verification service; update manifests cannot be verified and are refused.")
HEFESTO_OPS_CODE("OPS-UPDATE-013", error, "Usage: updates check [<manifest file>] | status | channel [stable|beta].")
HEFESTO_OPS_CODE("OPS-UPDATE-014", warning, "The update state file is unreadable or malformed; freshness is checked against no earlier manifest.")
HEFESTO_OPS_CODE("OPS-UPDATE-015", error, "The update manifest is for another channel than the one requested; it is refused.")
