// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// OPS-CONSENT-* codes (capability hefesto-product-operations "Operations
// settings and consent"; openspec/changes/m13-operations design D5),
// included by ops/codes.cpp. Document every code in
// docs/diagnostics/codes/ops.md (section CONSENT).
//
// Owner: CONSENT.

HEFESTO_OPS_CODE("OPS-CONSENT-001", warning, "An operations setting (privacy.*, updates.*, ops.*-endpoint) is set in a project file or on the command line; only the user preferences set it, so the value is ignored.")
HEFESTO_OPS_CODE("OPS-CONSENT-002", warning, "An operations setting has a value outside its allowed set; the default (or the site restriction) is used.")
HEFESTO_OPS_CODE("OPS-CONSENT-003", warning, "The first-launch state file is unreadable or malformed; the Privacy and updates sheet counts as not answered and no network request is made.")
HEFESTO_OPS_CODE("OPS-CONSENT-004", warning, "The site (administrator) settings file is malformed or larger than 64 KiB; every operations setting is restricted to never/off until it is fixed.")
HEFESTO_OPS_CODE("OPS-CONSENT-005", error, "Usage: preferences set <key> <value> | firstlaunch done | preview crash-report|telemetry|update-check (only the four consent settings, with an allowed value).")
HEFESTO_OPS_CODE("OPS-CONSENT-006", error, "An operations consent change (preferences set, preferences firstlaunch done, updates channel <name>) came from a script, plugin or agent; only the user's own action in the desktop or at the command prompt changes consent, so nothing is saved.")
