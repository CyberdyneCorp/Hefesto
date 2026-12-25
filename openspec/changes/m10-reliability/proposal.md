# Proposal: M10 reliability (reliability-em-rules, reliability-ir-drop, reliability-em-check, reliability-visualization)

> **Status: plan drafted 2026-12-25; decisions approved 2026-12-25 except two items left open.** The twelve rows the four specs cited (Q-RELIABILITY-1..12, unresolved until now), audit decision D-39 and fifteen of the seventeen rows this plan raised (Q-RELIABILITY-13..29) were approved with the recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"); Q-RELIABILITY-22 is also an input-limit row, pre-approved with its recommended values. Two rows are not signed: Q-RELIABILITY-21 (the legal review of MPL-2.0 Eigen in the App Store build) and Q-RELIABILITY-28 (asking SkyWater, IHP and GlobalFoundries to confirm or publish limits, which needs outside people). Neither is cited by a spec, so neither blocks the work. The answers are carried as spec deltas under `specs/`; task 1.3 syncs them into the living specs at gate G0. `docs/decisions/m10-reliability-decision-table.md` lists every row with its round and workstream.

## Why

Roadmap M10 lists "Reliability: electromigration and IR-drop analysis from extresist networks and simulation currents, shown as 2D and 3D heat maps" (decision P-21). It is the last unplanned M10 workstream with collaboration and diff, and two finished workstreams wait for it:
- the 3D view's task 15.4 binds "the IR-drop and EM datasets from `reliability-visualization`" through `view3d::overlay::DatasetFieldSource`, which has no producer, so the 3D part of the M10 exit (m10-3d-view task 14.3) cannot close;
- the sign-off checklist (M13, `tapeout-signoff-checklist`) has an optional "Electromigration and IR drop" item with nothing behind it.

What exists today (origin/main 0619ebb52):
- **Specs.** `reliability-em-rules` (9 requirements), `reliability-ir-drop` (12), `reliability-em-check` (10), `reliability-visualization` (8); golden inventory `tests/golden/RELIABILITY/CASES.md` with REL-EMR-01..09, REL-IR-01..14, REL-EM-01..13, REL-VIS-01..09, none authored or captured. `check_milestone_readiness.py --milestone M10` listed Q-RELIABILITY-1..8 and -10..12 as blocking.
- **extresist (M7).** `extresist::Network` (`extresist/network/network.hpp`): nodes, resistors with type, width and centerline (no source rectangle), devices, node capacitance; construction with reductions selectable, as Magic.
- **Simulation (M9).** Jobs, stored vectors, net-name maps with rnode entries, `sim::OverlayFeed` with resistor-edge currents and measured segment widths (M9 R7); "save currents" saves device currents through `all+currents`; deck preparation in `sim/deck/` (`layout_dut.cpp`).
- **3D view (M10).** `view3d::overlay::FieldSource`, `FieldSet`, `field_scene` with `em.ratio` threshold bands, `heat_map`, legends, and `DatasetFieldSource` as the binding point; the 3D tab's IR drop and Electromigration entries exist and are disabled.
- **2D.** `canvas_overlay.cpp` draws DRC and highlight overlays; the waveform viewer has a time cursor; `display/export/` writes PNG (D-37).
- **Sign-off (M13).** `tapeout/signoff/` checklist with staleness and waivers.
- **Nothing under `reliability/`.** No area, codes, commands, rule files, solver or screens; no Eigen in the tree.

## What Changes

- **Decisions (done).** Q-RELIABILITY-1..12 resolved (most as the specs already say), D-39 approved (Eigen, unmodified, MPL-2.0 only, single-threaded), Q-RELIABILITY-13..29 raised: resistor rectangles, node regions, device-current maps, co-simulation preparation, run ids, staleness, setup files, the Eigen build and fallback, limits, menus, note authors, the iPadOS split, reference designs, the 3D binding, the construction target; two left open (legal, outside persons). P-21's solver sentence amended.
- **SCAFFOLD.** The `reliability` core area (`REL-*` codes from the specs), `irdrop`, `emcheck` and `emrules` registered, the next free `CORE-NOTIMPL` code.
- **RULES.** The rule-file reader and validation, precedence, limit lookup, temperature interpolation, bundled files for sg13g2, gf180mcuA–D and sky130A/B (`unavailable`), the resistor-terminal and fill rule, `emrules`.
- **NETWORK.** Analysis networks from the extresist construction with reductions off, source rectangles (hook R1), caching and staleness.
- **SOLVER.** Eigen vendored and built MPL-2.0-only; canonical assembly, Cholesky and CG, memory estimate, determinism across threads and platforms.
- **IR.** Supplies, load sources (`sim` with the device-current maps, `cosim` with job preparation through hook R2, `estimate`, `table`), static and dynamic analysis, branch currents, budgets, storage, setup files, `irdrop` and `hefesto-cli`.
- **EM.** Items, current sources (the `cosim`-first rule for signal nets), metrics, limit comparison, grouping, `em-items.csv`, limitations, `emcheck`, the sign-off checklist item.
- **VIS.** One dataset reader for 2D and 3D, node regions, the 2D heat map with bins and legend, the 3D binding through `DatasetFieldSource` (closing the IR/EM half of m10-3d-view task 15.4), time scrubbing shared with the waveform viewer, the violation browser, review notes, cross-probing, PNG export, plugin overlay data.
- **GOLDEN.** REL cases authored by a script; CI captures from Magic 8.3.694 (`extresist` with simplification off, for the network) and from the reference ngspice (solver, device currents, co-simulation, INV-CHAIN on three PDKs); hand oracles for the arithmetic.
- **DESIGN, SHELL.** Boards first, then the Reliability menu and window, the IR and EM dialogs, the runs list, the violation browser, the heat map and the time cursor.
- **PERF, FUZZ, INTEGRATION.** `reliability-bench` (solve and construction targets), fuzz targets for every reader, notices for Eigen, the exit check.

### Non-goals

- Lifetime prediction, self-heating, Blech credit and current crowding (P-21, Q-RELIABILITY-11).
- Inventing EM limits for sky130 (Q-RELIABILITY-1).
- Importing OpenROAD PSM results for hardened macros, and macro currents in the block manifest (Q-RELIABILITY-7 (b); a later desktop change).
- A separate double-precision grid extractor (Q-RELIABILITY-6 (c)), unless the construction target is missed.
- Device-level EM (poly-resistor bodies; Q-RELIABILITY-2).
- The iPadOS screens and the simulator cases REL-IR-13 and REL-VIS-09 (M14; Q-RELIABILITY-25). The core is built for iPadOS and its budget logic tested on desktop.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `reliability-em-rules`: ADDED "Resistor-terminal and fill types" (Q-RELIABILITY-4).
- `reliability-em-check`: MODIFIED "Branch current sources" and "The emcheck command" (`cosim` first for signal nets, Q-RELIABILITY-10; setup-file defaults, Q-RELIABILITY-19).
- `reliability-ir-drop`: MODIFIED "Power-grid network extraction" (resistor rectangles, Q-RELIABILITY-13), "Load current sources" (device-current maps, co-simulation preparation; Q-RELIABILITY-15, -16), "Grid solver" (Eigen, D-39, Q-RELIABILITY-20), "Reliability run storage" (run ids, staleness record, setup file; Q-RELIABILITY-17..19), "Performance and memory" (construction target, Q-RELIABILITY-29); ADDED "Reliability input limits" (Q-RELIABILITY-22).
- `reliability-visualization`: MODIFIED "Overlay datasets" (node regions, one reader for 2D and 3D; Q-RELIABILITY-14, -27) and "Review notes" (author, Q-RELIABILITY-24); ADDED "Desktop reliability entry points" (Q-RELIABILITY-23).

`hefesto-3d-visualization` needs no delta: its "Parasitic and field overlays" already sends the IR-drop and EM datasets to this capability. `hefesto-licensing` gains the Eigen entry with the legal review (Q-RELIABILITY-21), not in this change.

## Impact

- **New code (core):** `src/core/{include/hefesto,src}/reliability/{rules,network,solver,ir,em,devcur,store,vis,cmd}/`, `reliability/codes.cpp`; `tests/unit/reliability/`; `tests/fuzz/fuzz_{em_rules,device_currents,current_table,rel_setup,rel_run_files,review_notes}.cpp`.
- **Third party:** `third_party/eigen/` (Eigen 3.4.0 headers, unmodified, MPL-2.0 licence file), a `THIRD_PARTY_NOTICES.md` row.
- **Data:** `assets/reliability/{sg13g2,gf180mcuA,gf180mcuB,gf180mcuC,gf180mcuD,sky130A,sky130B}/{em-rules,device-currents}.json`.
- **New code (CLI):** `irdrop`, `emcheck`, `emrules` through `hefesto-cli -c` and `--fail-on-violation`.
- **New code (desktop):** `src/shell/desktop/src/reliability_*.cpp` and headers; view-model tests in `tests/unit/reliability/shell/`.
- **Golden:** `tests/golden/RELIABILITY/` (cases, fixtures), `tools/golden/authoring/reliability_cases.py`, `tools/golden/compare/rel_csv.py`, the RELIABILITY steps in `golden-capture.yml`.
- **Shared files (additive):** `src/core/CMakeLists.txt`, `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`, `diag/codes.cpp`, `cmd/all_commands.cpp`, hook R1 in `extresist/network` (resistor rectangles), hook R2 in `sim/deck` (DUT post-processor), the 3D tab's field-source factory (`view3d_overlay.cpp`), the sign-off checklist registry (`tapeout/signoff`), the plugin overlay registry, `menu_bar_model.cpp`, `canvas_overlay.cpp`, the waveform cursor, `perf.yml`, `THIRD_PARTY_NOTICES.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`.
- **Docs:** `docs/diagnostics/codes/reliability.md`, `docs/design/mockups/Reliability{Run,Browser,HeatMap}.dc.html`, `docs/design/m10-reliability-ui-conformance.md`, `docs/contributing/reliability.md`.

## Dependencies

| Needs | From |
|---|---|
| Decisions approved | done 2026-12-25 (Q-RELIABILITY-21 and -28 open, not blocking) |
| Spec deltas synced | task 1.3 (G0) |
| extresist network construction | M7 (exists) |
| Jobs, vectors, net-name maps, `OverlayFeed`, deck preparation | M9 (exist) |
| 3D field overlays, `DatasetFieldSource` | m10-3d-view round 8 (exists) |
| PNG view export | m10-plot-route (exists) |
| Sign-off checklist | M13 `tapeout/signoff` (exists) |
| Plugin overlay registry | M13 plugins (in progress; the datasets register when it exists) |
| Consumers | m10-3d-view task 15.4 and its exit; `tapeout-signoff-checklist`; the MCP server through the command API |
