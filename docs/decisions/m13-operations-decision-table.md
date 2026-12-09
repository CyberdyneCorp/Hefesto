# M13 decision table: operations, onboarding and packaging

The change `openspec/changes/m13-operations` (capabilities `hefesto-product-operations`, `hefesto-onboarding-and-help` and the M13 packaging deliverable of `hefesto-build-and-distribution`) found no open question cited by either spec. It raised Q-TAPEOUT-125 to -155 for every behaviour the specs left undecided. This table lists each decision, the option approved, where it is implemented and the requirement it settles.

| Group | Count |
|---|---|
| Entries cited by the specs before the plan | 0 |
| New entries raised by the plan (Q-TAPEOUT-125 to -155) | 31 |
| Personal items (not decided here) | 6 |

**Status: approved 2026-12-06.** Every row was approved on 2026-12-06 with its recommended option, under the user's standing rule of 2026-12-02 ("follow the recommendation"); Q-TAPEOUT-148 and -153 under the standing rule for crafted-input resource limits in both modes, with the recommended values. Each entry carries `Status: approved 2026-12-06 (...)` and a `- Resolution:` line in `docs/decisions/open-questions/TAPEOUT.md`. `python3 scripts/check_milestone_readiness.py --milestone M13` reports no `hefesto-product-operations` or `hefesto-onboarding-and-help` entry (checked 2026-12-06; the seven Q-PLUGIN entries it reports belong to the plugin plan).

Rounds and workstreams are those of design D1 and D3: R1 = SCAFFOLD, CRYPTO, CONSENT, CRASH (local), UPDATE (model and verification), PROJECT (wizard, first templates), DESIGN, SHELL (sheet, privacy pane, wizard), PACKAGING (unsigned artifacts), GOLDEN (OPS-TPL), FUZZ; R2 = NET, CRASH (prompt, sending), TELEMETRY, UPDATE (check, download, install), SYSREQ, PROJECT (std-cell, shuttle templates), HELP (metadata), SHELL, PACKAGING (signing gated, smoke matrix); R3 = EXAMPLES, TUTORIAL, HELP (commands, browser), SHELL, PACKAGING (publish), PERF; R4 = INTEGRATION.

## Decisions

| Row | Topic | Approved option | Status | Implemented by | Spec requirement |
|---|---|---|---|---|---|
| Q-TAPEOUT-125 | Code area and ownership | (a) area `ops`, `platform_ops`, `ops_*`/`onboarding_*` screens, `packaging/`, `package.yml` | approved 2026-12-06 (standing rule) | R1 SCAFFOLD (2.1–2.3) | — |
| Q-TAPEOUT-126 | Consent and update settings | (a) four keys; user layer; site may only restrict; never in a project or synced | approved 2026-12-06 (standing rule) | R1 SCAFFOLD (2.4), CONSENT (4.1) | Operations settings and consent |
| Q-TAPEOUT-127 | First-launch sheet | (a) sheet with defaults and categories; no request before it is answered or closed | approved 2026-12-06 (standing rule) | R1 CONSENT (4.1), SHELL (15.1) | Operations settings and consent |
| Q-TAPEOUT-128 | Crash report format | (a) `hefesto-crash/1` JSON, allow-listed fields, codes without messages | approved 2026-12-06 (standing rule) | R1 CRASH (5.3) | Crash report storage and preview; Opt-in crash reporting |
| Q-TAPEOUT-129 | Crash capture | (a) in-process async-signal-safe handler, chained and re-raised, report built at next launch; `hefesto`, `hefesto-cli`, `hefesto-simd` | approved 2026-12-06 (standing rule) | R1 CRASH (5.2); R2 (5.8) | Crash report storage and preview |
| Q-TAPEOUT-130 | Storage and retention | (a) app state folder, 20 pending, sent ids kept 90 days | approved 2026-12-06 (standing rule) | R1 CRASH (5.4) | Crash report storage and preview |
| Q-TAPEOUT-131 | Next-launch prompt, CLI | (a) Show Report / Send Once / Always Send / Don't Send; CLI subcommands, no prompt | approved 2026-12-06 (standing rule) | R1 CRASH (5.5); R2 (5.7), SHELL (15.4) | Crash report storage and preview; Opt-in crash reporting |
| Q-TAPEOUT-132 | "No design data" | (a) allow-list by construction plus planted-secret tests | approved 2026-12-06 (standing rule) | R1 CRASH (5.6); R2 TELEMETRY (6.1) | Opt-in crash reporting; Opt-in usage telemetry |
| Q-TAPEOUT-133 | Telemetry records | (a) daily aggregate records, `user-defined` bucket, no install id, 64 records / 1 MiB | approved 2026-12-06 (standing rule) | R2 TELEMETRY (6.1–6.2) | Telemetry record format and queue |
| Q-TAPEOUT-134 | Viewer, disable, delete | (a) exact-bytes viewer; disable offers delete; separate delete button | approved 2026-12-06 (standing rule) | R2 TELEMETRY (6.2), SHELL (15.4) | Telemetry record format and queue; Opt-in usage telemetry |
| Q-TAPEOUT-135 | Endpoints and offline tests | (a) endpoint settings, empty compiled defaults outside release, loopback-only test builds, local fake server | approved 2026-12-06 (standing rule) | R1 SCAFFOLD (2.5); R2 NET (7.1–7.3) | Operations endpoints and offline operation |
| Q-TAPEOUT-136 | Update manifest | (a) `hefesto-update/1` per channel with a detached Ed25519 signature line, verified before parsing | approved 2026-12-06 (standing rule) | R1 UPDATE (8.1) | Update manifest and verification; Desktop update channels |
| Q-TAPEOUT-137 | Keys | (a) embedded key ring; test key only with `HEFESTO_OPS_TEST_KEYS=ON`; rotation through an update | approved 2026-12-06 (standing rule) | R1 CRYPTO (3.4); R1 PACKAGING (16.4) | Update manifest and verification |
| Q-TAPEOUT-138 | Update policy | (a) daily and on-demand checks; rollback and freeze refusal; no download before confirmation | approved 2026-12-06 (standing rule) | R1 UPDATE (8.2); R2 (8.5–8.6) | Update manifest and verification |
| Q-TAPEOUT-139 | Install mechanism | (a) macOS staged swap with code-signature check; AppImage full download and swap; `.deb` notice | approved 2026-12-06 (standing rule) | R1 UPDATE (8.3); R2 (8.6), PACKAGING (16.6) | Desktop update channels |
| Q-TAPEOUT-140 | Linux build environment | (a) AlmaLinux 8 by digest, `gcc-toolset-13`, host Vulkan/X11/Wayland/glibc, smoke matrix | approved 2026-12-06 (standing rule) | R1 PACKAGING (16.2, 16.4); R2 (16.6) | Release packaging pipeline |
| Q-TAPEOUT-141 | Native package | (a) `.deb` from the same tree | approved 2026-12-06 (standing rule) | R1 PACKAGING (16.2); R2 (16.6) | Release packaging pipeline; Packaging per platform |
| Q-TAPEOUT-142 | TLS in Linux packages | (a) static OpenSSL 3.0 LTS, host trust store | approved 2026-12-06 (standing rule) | R1 PACKAGING (16.2) | Release packaging pipeline |
| Q-TAPEOUT-143 | macOS bundle | (a) pinned MoltenVK and Vulkan-Loader in the bundle, ICD file in Resources, helpers in the bundle | approved 2026-12-06 (standing rule) | R1 PACKAGING (16.3) | Release packaging pipeline; Packaging per platform |
| Q-TAPEOUT-144 | Signing without secrets | (a) signing and notarization only with every secret; otherwise `-unsigned` artifacts and a notice | approved 2026-12-06 (standing rule) | R1 PACKAGING (16.4); R2 (16.5) | Release packaging pipeline |
| Q-TAPEOUT-145 | Build and publish triggers | (a) PR, dispatch and tag builds; manual publish behind environment `release` (the user) | approved 2026-12-06 (standing rule) | R1 PACKAGING (16.4); R3 (16.9) | Release packaging pipeline |
| Q-TAPEOUT-146 | System requirement checks | (a) one table, core check, rendered page with a CI check; installers use native checks | approved 2026-12-06 (standing rule) | R2 SYSREQ (9.1–9.3), SHELL (15.6) | Minimum system requirements |
| Q-TAPEOUT-147 | Wizard and `project new` | (a) five steps, name rule, atomic creation, `project new` and `--new-project` | approved 2026-12-06 (standing rule) | R1 PROJECT (10.3), SHELL (15.3) | New-project wizard; New-project command and atomic creation |
| Q-TAPEOUT-148 | Template format and limits | (a) `hefesto-template/1`, three placeholders, data only, the limits | approved 2026-12-06 (standing rule for input limits) | R1 PROJECT (10.1–10.2), FUZZ (18.1) | Template format and limits |
| Q-TAPEOUT-149 | Template set | (a) four kinds × sky130A, gf180mcuD, ihp-sg13g2; shuttle templates per built-in profile | approved 2026-12-06 (standing rule) | R1 PROJECT (10.4); R2 (10.5–10.6) | Templates and example designs |
| Q-TAPEOUT-150 | Example designs | (a) inverter, current mirror, 5T OTA per PDK; Magic, netgen and KLayout gating in CI | approved 2026-12-06 (standing rule) | R3 EXAMPLES (11.1–11.2) | Templates and example designs |
| Q-TAPEOUT-151 | Tutorials | (a) `hefesto-tutorial/1`, checks on editor state, scmos and sky130A, limits | approved 2026-12-06 (standing rule) | R3 TUTORIAL (12.1–12.3) | Interactive tutorials; Tutorial format |
| Q-TAPEOUT-152 | Command help | (a) `CommandHelp` attached at registration; Magic `help` unchanged in compat ON; `help -full`; coverage test | approved 2026-12-06 (standing rule) | R2 HELP (13.1–13.2); R3 (13.3–13.4), SHELL (15.7) | Command help; Command help in magic-compat mode |
| Q-TAPEOUT-153 | Operations input limits | (a) the limits table, both modes | approved 2026-12-06 (standing rule for input limits) | R1 CRASH (5.1), UPDATE (8.1), FUZZ (18.1); R2 (6.2, 9.1, 18.2) | Operations input limits |
| Q-TAPEOUT-154 | Shared Ed25519/SHA-256 service | (a) `src/platform_crypto/`, first lander creates, the other reuses | approved 2026-12-06 (standing rule) | R1 CRYPTO (3.1–3.3) | — (D-13, `hefesto-licensing`) |
| Q-TAPEOUT-155 | iPadOS parts | (a) deferred to M14; models reusable | approved 2026-12-06 (standing rule) | R4 INTEGRATION (20.1) | iPadOS updates; the iPad parts of the others |
| Q-TAPEOUT-239 | Who may change consent from a command | (a) `preferences`; consent changes only from origin gui or cli (OPS-CONSENT-006) | proposed 2026-12-06 (review of round 1) | R1 CONSENT (fix pass) | Operations settings and consent |
| Q-TAPEOUT-240 | Tcl names of the operations commands | (a) ON: `magic::` only; OFF: also global (round 1 ships global in both modes) | proposed 2026-12-06 (review of round 1) | open item for the script area | — |
| Q-TAPEOUT-241 | Name of the update command | (a) `updates`; `update` keeps Magic's meaning | proposed 2026-12-06 | R1 UPDATE (8.4) | Desktop update channels |
| Q-TAPEOUT-242 | Site layer values, malformed site file, other layers | (a) site may force any more restrictive value; malformed file fails closed; other layers ignored with OPS-CONSENT-001 | proposed 2026-12-06 | R1 CONSENT (4.1) | Operations settings and consent |
| Q-TAPEOUT-243 | State folder override | (a) `HEFESTO_STATE_DIR` in every build | proposed 2026-12-06 | R1 SCAFFOLD | — |
| Q-TAPEOUT-244 | Agent provider option of `project new` | (a) `-agent <provider>`, `[a-z][a-z0-9-]{0,31}` | proposed 2026-12-06 (review of round 1) | R1 PROJECT (fix pass) | New-project command and atomic creation |

## Personal items (pending; never marked approved here)

| Item | Owner | State |
|---|---|---|
| Apple Developer ID Application certificate and App Store Connect notary API key, added as repository secrets (Q-TAPEOUT-144) | the user | pending; jobs produce unsigned artifacts until then |
| Ed25519 release signing key: generate offline, keep private, add the public key to `assets/ops/release-keys.json` and the private key as `HEFESTO_UPDATE_SIGNING_KEY` (Q-TAPEOUT-137) | the user | pending |
| Production crash, telemetry and update-feed endpoints and their hosting (Q-TAPEOUT-135) | the user | pending; empty endpoints send nothing |
| Privacy policy text and the data-category wording shown in the first-launch sheet (legal review) | the user | pending |
| Outside privacy review of the crash and telemetry design before Desktop 1.0 | the user | pending |
| Required reviewer of the GitHub environment `release` (Q-TAPEOUT-145) | the user | pending |

The design sign-off of the Operations and Onboarding boards (task 14.3) is delegable under the user's rule of 2026-12-04 and is recorded in `docs/design/m13-operations-ui-conformance.md` when the boards are drawn.
