# Proposal: M13 tapeout sign-off checklist (tapeout-signoff-checklist)

> **Status: plan drafted 2026-12-02; decisions approved 2026-12-02; gate G0 passed 2026-12-02.** Q-TAPEOUT-53 to Q-TAPEOUT-69 are approved with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation") and carry `Resolution:` lines. The spec amendments they imply are in the living spec; `skip_specs: true` is set (design D1). Sections 2 onward of `tasks.md` may start.

## Why

The user wants to take a design to a fab sooner, so the M13 tapeout work is pulled forward (roadmap M13 "Tapeout"; P-15). The sign-off checklist is the piece that tells the user whether the exact file they will submit is ready for a PDK and a shuttle program. The shuttle packages (`m13-tapeout-shuttle`) consume it, and fill and density (`m13-tapeout-fill`) and seal rings (`m13-tapeout-sealring`) report through it. All four changes are planned in parallel; this one defines the interfaces the others plug into.

What exists today (main at 4a3c709a):
- **Spec.** `tapeout-signoff-checklist` has 15 requirements written from the program prechecks (tt-support-tools, mpw_precheck, wafer.space gf180mcu-precheck) and decisions P-15 and P-18. It cites Q-TAPEOUT-1 (resolved by P-18) and, through the KLayout position, Q-TAPEOUT-14 (resolved: private per-run PDK root). It did not settle input identity, staleness inputs, the run folder, waiver matching, the KLayout invocation, `.lyrdb` matching, input limits, the interfaces to fill, seal ring and LVS, the profile the checklist reads, the report details, the command, the panel or the pin-item inputs.
- **Engines it builds on.** Magic-compatible DRC with `drc listall why` (`drc/commands/reporting.hpp`), GDS read and write with the record reader `gds/stream/records.hpp`, the OASIS codec (`oasis/`), extraction, `antennacheck` (`antenna/`), LEF and DEF readers, the built-in LVS with its JSON report (`lvs/`, M9; round 8 in progress), the PDK manager with project pins (`pdk/manager.hpp`), the scripting layer and command registry, `platform::ProcessRunner` (no cancel or timeout), `nlohmann_json` (linked in the core), the CLI modes (`src/cli/options.cpp`).
- **Desktop.** The DRC panel already shows a disabled "Sign-off, arrives in M13" row (`drc_panel.cpp`, `drc_models.cpp`). There is no tapeout area, no XML reader and no `signoff` command.
- **Golden.** `tests/golden/TAPEOUT/CASES.md` plans SO-01..SO-16 for this capability; nothing authored or captured. The capture image has KLayout 0.30.0 (`tools/golden/pins.toml`, installed for the OASIS cases) and Magic 8.3.694.

## What Changes

- **Decisions (DECIDE, done).** Q-TAPEOUT-53 to -69 raised with options and recommendations and approved under the standing rule; the spec gains 10 ADDED requirements recording them (design D1).
- **Scaffold (SCAFFOLD).** A new `tapeout` core area shared with the three other M13 tapeout changes, created with additive edits only (design D3), and the `tapeout/signoff/` subtree with headers, stubs, diagnostic codes `TAPEOUT-SIGNOFF-*` and the `signoff` command registered.
- **Model (MODEL).** Item, result, severity and category types; an interim `ChecklistProfile` read from program-profile JSON field names until the shuttle change's profile model (Q-TAPEOUT-27) is on main, three generic profiles as data, and JSON loading (Q-TAPEOUT-65); run key, item fingerprints and stale detection (Q-TAPEOUT-53, -54); the default order and the stop rule; `ready` evaluation.
- **Structural items (STRUCT).** One streaming pass over the GDS records (or decoded OASIS elements) for items 1–5, 7, 8 and the record-based fill and seal ring presence (Q-TAPEOUT-58).
- **Layer items (LAYERS).** A minimal safe XML pull reader, the `.lyp` reader, the valid and forbidden layer item, the manufacturing grid table and the export-dependent findings (Q-TAPEOUT-59, -60).
- **Engine items (ENGINE).** The isolated sign-off session (Q-TAPEOUT-57), Magic DRC with the precheck's text report, antenna.
- **KLayout items (KLAYOUT).** `ExternalToolRunner`, the deck invocation, `.lyrdb` import, sidecars and report attachment (Q-TAPEOUT-61, -62).
- **Providers (PROVIDERS).** Provider interfaces for density, fill, seal ring, LVS and EM/IR, the record-based fallbacks, and the LVS adapter on the built-in `lvs` command (Q-TAPEOUT-64).
- **Pins (PINS), waivers (WAIVE), reports (REPORT).** The pin and power-pin items (Q-TAPEOUT-69); `signoff/waivers.json` (Q-TAPEOUT-56); the run folder, `results.json`, `.md`, `.xml` and `latest.json` (Q-TAPEOUT-55, -66).
- **Command and CLI (CMD), hosts (HOSTS).** The `signoff` command and `hefesto-cli --signoff` with exit codes (Q-TAPEOUT-67); the POSIX implementations of `ExternalToolRunner` in the CLI and the desktop.
- **Desktop (DESIGN, SHELL).** The Sign-off board first, then the panel, its toolkit-free view model, and the marker overlay (Q-TAPEOUT-68).
- **Golden, fuzz, performance, exit (GOLDEN, PERF, INTEGRATION).** TAPEOUT-SIGNOFF-01..22 with their references (design D12), fuzz targets for every reader (design D13), `signoff-bench` (design D14) and the exit table (design D16).

### Non-goals

- Fill generation, density rules and their report (`m13-tapeout-fill`), seal ring generation (`m13-tapeout-sealring`), program profiles, package export and the readiness summary (`m13-tapeout-shuttle`). This change only consumes their results.
- LVS itself (M9 round 8, `src/core/**/lvs/**`). This change calls the `lvs` command and reads its JSON file.
- Electromigration and IR drop (later M10 reliability change); the item exists and is `not-run` until a provider registers.
- A native interpreter of KLayout decks (Q-TAPEOUT-1 option 2), and any linking or bundling of KLayout (P-18).
- iPadOS screens (M14); the view model is built here.
- Submitting to a program (`tapeout-shuttle-packages` "Submission readiness summary": never).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tapeout-signoff-checklist`: ADDED "Sign-off input identity and freshness", "Sign-off run isolation and execution", "Export-dependent findings", "Checklist profiles", "Results from other capabilities", "KLayout deck invocation and report import", "Waiver store", "Run folders and report details", "Sign-off command and headless mode", "Sign-off panel", "Sign-off input safety and limits". Written straight into the living spec after approval (design D1); no existing requirement changed.

## Impact

- **Data:** `assets/tapeout/signoff/profiles/generic-{sky130,gf180mcu,ihp-sg13g2}.json`.
- **New code (core):** `src/core/{include/hefesto,src}/tapeout/signoff/{model,profile,run,structure,xml,layers,session,drc,antenna,klayout,providers,pins,waivers,report,cmd,view}/`; the `tapeout` area shell (`src/core/src/tapeout/{sources.cmake,codes.cpp}`), shared with the other M13 tapeout changes.
- **New code (hosts):** `src/cli/signoff_mode.{hpp,cpp}`, `src/cli/external_tool_runner_posix.{hpp,cpp}`; `src/shell/desktop/src/signoff_{panel,markers,tool_runner}*.cpp`.
- **Tests:** `tests/unit/tapeout/signoff/**`, `tests/fuzz/fuzz_signoff_*.cpp`, `tests/golden/TAPEOUT/TAPEOUT-SIGNOFF-*`.
- **Tooling:** `tools/golden/authoring/signoff_cases.py`, `tools/golden/compare/signoff_results.py`, the `signoff-ref` capture step, `bench/signoff/`.
- **Docs:** `docs/diagnostics/codes/tapeout.md` (Sign-off section), `docs/design/mockups/Signoff.dc.html`, `docs/design/m13-tapeout-signoff-ui-conformance.md`, `docs/contributing/signoff.md`, roadmap status, CHANGELOG.
- **Shared files, append-only (design D3):** `src/core/CMakeLists.txt` (`HEFESTO_CORE_AREAS`), `diag/codes.cpp`, `diag/area_codes.hpp`, `cmd/all_commands.cpp`, `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`, `src/cli/options.cpp`, `src/cli/app.cpp`, `menu_bar_model.cpp`, the DRC panel's sign-off row, the settings key table, `golden-capture.yml`, `perf.yml`, `tests/golden/TAPEOUT/CASES.md` (own rows), `docs/specs-index.md`, `README.md`, `docs/roadmap.md`, `CHANGELOG.md`, `THIRD_PARTY_NOTICES.md`.

## Dependencies

| Needs | From |
|---|---|
| Decisions approved, spec amended | DECIDE (section 1), gate G0 (passed) |
| DRC engine and `drc listall why`, GDS read and record reader, OASIS codec, extraction, antenna, LEF and DEF readers | M1–M7 (exist) |
| PDK manager and project pins; private per-run PDK root (Q-TAPEOUT-14) | M5/PDK work (pins exist); the per-run root is built here if absent (design D8) |
| Built-in LVS and its JSON file | M9 (exists, round 8 in parallel); adapter reads the documented JSON (design D6) |
| Density, fill status, seal ring | `m13-tapeout-fill`, `m13-tapeout-sealring` (parallel); record-based fallbacks and stubs until they register providers |
| Program profile model | `m13-tapeout-shuttle` (parallel) owns it (Q-TAPEOUT-27); MODEL reads it once on main, an interim type with the same field names until then, plus generic profiles (Q-TAPEOUT-65) |
| Consumers | `m13-tapeout-shuttle` (its `SignoffPort` adapter, Q-TAPEOUT-25, calls `run_signoff` on the written package file and maps `RunResult`); the M11 agent (the `signoff` command) |
