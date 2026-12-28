# Tasks

How this plan runs:
- **Section 1 is done.** Task 1.3 (gate G0) synced the deltas on 2026-12-27 (4 capabilities: 3 added, 9 modified requirements) and dropped the delta folder. Every decision the specs cite was approved on 2026-12-25 under the user's standing rule (follow the recommendation); Q-RELIABILITY-21 (legal) and -28 (outside persons) stay open and block nothing. Task 1.3 syncs the deltas into the living specs; it is gate G0.
- Gates and rounds follow design D1: R1 (scaffold, rules, networks, solver, golden authoring and captures, boards), R2 (IR runs, device-current maps, EM runs), R3 (co-simulation, views, sign-off item, desktop screens, the 3D binding), R4 (perf, fuzz runs, exit). Tasks whose verification replays a CI capture wait for G1-NET, G1-SPICE or G2-COSIM.
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them. Shared files and hooks R1 and R2 get additive edits in their own commit.
- Unit tests carry `[cap:<capability>][req:<exact requirement heading>]`; every requirement of the four capabilities gets at least one (REL-IR-13 and REL-VIS-09 are deferred to M14, Q-RELIABILITY-25).
- Every function stays at cognitive complexity 15 or below in the core (25 for the rule validator's field switch) and 8–12 in view models, measured with the cognitive-complexity skill; irreducible functions are flagged in the pull request.
- Unimplemented paths return the change's `CORE-NOTIMPL` code (design D17) until their workstream lands; none remains at exit.
- Golden references from Magic and the reference ngspice are captured in CI only (`golden-capture.yml`), never locally.
- Every file or user input read gets a limit (design D16) and a fuzz target or a fuzzed path.

## 1. DECIDE (R0; gate G0)

- [x] 1.1 Resolve Q-RELIABILITY-1..12 and D-39, and raise Q-RELIABILITY-13..29, recorded as approved 2026-12-25 under the user's standing rule (Q-RELIABILITY-22 also as a pre-approved input-limit row); leave Q-RELIABILITY-21 (legal) and -28 (outside persons) open; amend P-21's solver sentence. Verify `check_milestone_readiness.py --milestone M10` lists no `reliability-*` entry.
- [x] 1.2 Write `docs/decisions/m10-reliability-decision-table.md`, the spec deltas (`reliability-em-rules` one ADDED; `reliability-em-check` two MODIFIED; `reliability-ir-drop` five MODIFIED, one ADDED; `reliability-visualization` two MODIFIED, one ADDED) and the new rows of `tests/golden/RELIABILITY/CASES.md`. Verify `openspec validate --all --strict`.
- [x] 1.3 Gate G0: sync the deltas into `openspec/specs/` (openspec sync), set `skip_specs: true`, regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict` and `python3 scripts/gen_specs_index.py`.

## 2. SCAFFOLD (R1; after G0)

- [ ] 2.1 The `reliability` core area: `src/core/{include/hefesto,src}/reliability/{rules,network,solver,ir,devcur,em,store,vis,cmd,signoff}/` with the interfaces of design D4 as area-contract headers, `sources.cmake`, `codes.cpp` with the codes of D17, `reliability` in `HEFESTO_CORE_AREAS` and the test area list, the `CodeArea` row, `docs/diagnostics/codes/reliability.md`, the next free `CORE-NOTIMPL` row (re-checked against main and against m10-diff-collab), in its own commit. Verify the build on the three CI legs and `scripts/check_core_includes.py`.
  - Round note (2026-12-27, R1): landed (`reliability/{rules,network,solver,ir,devcur,em,store,vis,cmd,signoff}`, `codes.cpp` with one `codes.inc` per module, `docs/diagnostics/codes/reliability.md`, `CORE-NOTIMPL-016`: 015 is reserved by the m12-plowing plan and m10-diff-collab had not taken one). Built with warnings as errors on macOS arm64; `check_core_includes.py` 0 forbidden includes; the code-table and docs tests pass. Open: the build on the three CI legs (the PR's CI run).
- [x] 2.2 Register `irdrop`, `emcheck` and `emrules` (one line in `cmd/all_commands.cpp`) answering the `CORE-NOTIMPL` code; `help` for each; the abbreviation test that no existing command becomes ambiguous, both modes. Verify the help and abbreviation tests.
  - Round note (2026-12-27, R1): `irdrop` and `emcheck` answer `CORE-NOTIMPL-016`; the three commands are in the `*script` table, exact names only (Q-RELIABILITY-32); `tests/unit/reliability/cmd/scaffold_test.cpp` checks help and that every prefix of every existing command name resolves as before in both lookup modes.

## 3. RULES (R1; after 2)

- [x] 3.1 Rule-file reader and validation (`REL-EMR-001..009`, the limits of Q-RELIABILITY-22), type resolution against the technology (`REL-EMR-008`). Verify "Overlapping width ranges", "Unknown layer name" and REL-EMR-04, -05.
  - Round note (2026-12-27, R1): `rules/reader.cpp`, `rules/resolve.cpp`; the scenarios in `rules_test.cpp`, REL-EMR-04 and -05 replayed from their committed inputs by `golden_inputs_test.cpp`. `maxInclusive` defaults to true (Q-RELIABILITY-31).
- [ ] 3.2 Rule source precedence (project file, selected adapter, PDK store, other adapters; `REL-EMR-020`). Verify "Project override wins", "sky130 without user data", REL-EMR-03, -08.
  - Round note (2026-12-27, R1): `select_rules` implements the order (project, selected adapter, PDK store unless `unavailable`, other adapters by plugin id); "Project override wins", "sky130 without user data" and REL-EMR-08 pass. Open: REL-EMR-03 runs `emcheck -supplies` (EM, round 2); the PDK adapter sources join when the plugin host offers rule files.
- [x] 3.3 Limit lookup and temperature interpolation (`REL-EMR-010`, `-011`). Verify "Narrow IHP metal1 uses the absolute limit", "Wide IHP metal2 scales with width", "Width boundary", "gf180 interpolation at 100 °C", "Below the table", "Above the table", REL-EMR-06, -07.
  - Round note (2026-12-27, R1): `rules/lookup.cpp`; REL-EMR-06 and -07 are unit tests on the bundled files.
- [ ] 3.4 Bundled files for sg13g2, gf180mcuA–D, sky130A/B with provenance and `note`s (Q-RELIABILITY-2, -3, -5, -12); the resistor-terminal and fill rule (Q-RELIABILITY-4). Verify "TopVia2 per-cut limit", "gf180mcuD top metal", "gf180mcuD lower metal", "Resistor-terminal metal uses the parent's limit", REL-EMR-01, -02, -10.
  - Round note (2026-12-27, R1): the seven bundled files are in `assets/reliability/` and embedded in the core; "TopVia2 per-cut limit", "gf180mcuD top metal", "gf180mcuD lower metal", REL-EMR-01 and -02 pass; resistor-terminal types take the parent's rules by Q-RELIABILITY-30 and fill types get none. Open: "Resistor-terminal metal uses the parent's limit" and REL-EMR-10 also need the item status `pass` (EM 8.4, round 2); the contact type lists are pending REL-EMR-09 (3.5).
- [ ] 3.5 REL-EMR-09 in CI: every bundled rule type exists in the pinned Magic technology file of its PDK. Verify the CI job on Linux.
  - Round note (2026-12-27, R1): not started: the CI job that checks the bundled type lists against the pinned Magic technology files. Until then an absent name gives REL-EMR-008 only.
- [x] 3.6 `emrules show|validate|export` with shortest round-trip numbers. Verify "Show rule" and REL-EMR-01 byte-exact.
  - Round note (2026-12-27, R1): `emrules show|validate|export` in `reliability/cmd/commands.cpp`; the effective file is the project's `reliability/em-rules.json`, else the bundled file of the technology's name. REL-EMR-01 is checked line for line.

## 4. NETWORK (R1; after 2)

- [ ] 4.1 Hook R1 in `extresist/network`: `record_rectangles` and `source_rect`, inert when clear. Verify "Resistor rectangles recorded" and the M7 extresist golden replay unchanged (both modes).
  - Round note (2026-12-27, R1): hook R1 landed (`BuildInput::record_rectangles`, `NetResistor::source_rect`); "Resistor rectangles recorded" passes with the two tiles stacked vertically (horizontally abutting tiles of one type and height are one tile in Magic's planes, so the scenario's literal geometry gives one resistor; flagged in the PR for the spec owner), and a test shows the flag-clear network unchanged; the extresist unit tests pass. Open: the M7 extresist golden replay in both modes (CI; `hefesto-cli` does not build locally with the macOS 26 SDK's deprecation of `posix_spawn_file_actions_addchdir_np` under warnings as errors, a main-branch issue).
- [x] 4.2 `build_network` for supply and signal nets with the analysis configuration, Ω and µm conversion, load points from device annotation, black-box port loads (Q-RELIABILITY-7). Verify "Reduction disabled" and a black-box test.
  - Round note (2026-12-27, R1): `reliability/network/build.cpp`: geometry mode (no construction-time reductions), no `reduce()`, the start as a drive point; device S/D terminals and black-box ports as load points. Node capacitance is not filled yet (it needs the capacitance distribution of `reduce()`; IR dynamic runs, round 2).
- [ ] 4.3 The network cache keyed by cell, net, staleness digest and extract style; invalidation on edit. Verify a cache test across an edit.
  - Round note (2026-12-27, R1): `NetworkCache` keyed by (cell, net, digest, style) with `invalidate_cell` and a test. Open: hooking the invalidation to the session's edit notifications comes with the IR runs (round 2), so the "across an edit" test is a stand-in.
- [ ] 4.4 After G1-NET: REL-IR-06 and REL-IR-18 (resistor counts, values, widths, cut counts against Magic's `.res.ext` with simplification off). Verify the replay on the three CI legs.

## 5. SOLVER (R1; after 2)

- [ ] 5.1 Vendor Eigen 3.4.0 unmodified under `third_party/eigen/` with its MPL-2.0 licence; a CMake interface target defining `EIGEN_MPL2_ONLY` and `EIGEN_DONT_PARALLELIZE`; a compile test including every header the solver uses. If `SimplicialLLT` or `AMDOrdering` refuses the MPL-2.0-only mode, implement the fallback of Q-RELIABILITY-20 for that module only and record it in design.md. Verify "Only MPL-2.0 code" on the three CI legs.
  - Round note (2026-12-27, R1): Eigen 3.4.0 vendored unmodified (`third_party/eigen/`, `pin.json`); `hefesto::eigen` defines `EIGEN_MPL2_ONLY` and `EIGEN_DONT_PARALLELIZE`. `SimplicialLLT`, `AMDOrdering`, `ConjugateGradient` and `IncompleteCholesky` compile in that mode (in 3.4.0 the LDL- and CSparse-derived files are MPL-2.0), so no fallback was needed. Open: the three CI legs.
- [x] 5.2 Merging, sources, floating components (`REL-IR-002`, `-003`), canonical assembly. Verify "Floating island" and an assembly-order test.
- [x] 5.3 Cholesky and CG paths, the memory estimate and budget (`REL-IR-005`, `-020`) with an injectable budget. Verify "Source resistance", a forced-CG test, an injected 64 MiB budget test (the desktop stand-in for REL-IR-13).
- [x] 5.4 Transient stepping (backward Euler, trapezoidal) with factor reuse. Verify "RC step response with backward Euler".
- [ ] 5.5 Determinism: `-ffp-contract=off` on the solver sources, one thread, REL-IR-11 byte-identical across 1, 4 and 8 executor threads; cross-platform 1e-9. Verify REL-IR-11 on the three CI legs.
  - Round note (2026-12-27, R1): one thread and `-ffp-contract=off` (core-wide); repeated solves and permuted inputs are bit-identical in the unit tests. Open: REL-IR-11 needs IR run folders (round 2) and the three CI legs.
- [ ] 5.6 After G1-SPICE: REL-IR-01..05 and -10 against the reference ngspice within the "Accuracy targets" tolerances. Verify the replay.

## 6. IR (R2; after 4, 5)

- [ ] 6.1 Supply definitions from ports, setup file and options (`REL-IR-001`). Verify "Ports as sources".
- [ ] 6.2 Load sources `sim` (window average, `REL-IR-004`), `estimate`, `table` (with its limits), the `estimated` qualifier. Verify "Missing currents", "Window average", "Oversized current table", REL-IR-09.
- [ ] 6.3 Static and dynamic runs, maximum drop and time, decimated series, branch currents. Verify "Two-node ladder", "Ladder branch currents".
- [ ] 6.4 Budgets and `REL-IR-010` ordering, per-supply summaries. Verify "Budget violation", REL-IR-03.
- [ ] 6.5 Run storage: UTC ids with escaping and suffix, `run.json` with the staleness record, the setup file, `irdrop-nodes.csv`, `irdrop-devices.csv`, `geometry.csv`, app-storage fallback (Q-RELIABILITY-17..19). Verify "Stored IR run", "Two runs in the same second", "Stale after an edit and a save".
- [ ] 6.6 The `irdrop` command (background, progress, cancel, run id) and `hefesto-cli` exit codes with `--fail-on-violation`. Verify "Headless static run", REL-IR-14.
- [ ] 6.7 After G1-SPICE: REL-IR-07 and REL-IR-17 (INV-CHAIN static and dynamic on sg13g2, gf180mcuD, sky130A). Verify the replay.

## 7. DEVCUR (R2; after 2)

- [ ] 7.1 Device-current map reader (with its limit) and lookup by model; "save currents" saves exactly the mapped vectors. Verify unit tests with a hand-written map.
- [ ] 7.2 Bundled maps for sky130A/B, sg13g2, gf180mcuA–D; REL-IR-15 in CI (every mapped vector present in a reference ngspice run of INV-CHAIN, signs as documented). Verify "Currents of a wrapped PDK device" and REL-IR-15.

## 8. EM (R2; after 3, 4, 6)

- [ ] 8.1 Items for selected nets (wire and cut, fill excluded, `no-resistance`). Verify "Via item with two cuts", "Fill is not an item", REL-EM-07.
- [ ] 8.2 Branch current sources: `irdrop`, `cosim` first for signal nets, `redistribute` with `REL-EM-004` (Q-RELIABILITY-10). Verify "Charging current through a wire", "Co-simulation preferred for a signal net", REL-EM-08.
- [ ] 8.3 Exact piecewise-linear metrics, per-cut values, direction (`REL-EM-002`). Verify "Metrics of a bidirectional waveform", "DC current", REL-EM-01, -02.
- [ ] 8.4 Limit comparison and item status. Verify "IHP metal2 pass and warn", "IHP via1 violation", "gf180 bidirectional current uses peakdir", REL-EM-03..05.
- [ ] 8.5 Grouping and ordering of `REL-EM-010/011/020/021`. Verify "Series segments grouped", REL-EM-06.
- [ ] 8.6 `em-items.csv` (exact row format, order), `run.json` counts and `limitations`. Verify "Row format", "Limitations in the report", REL-EM-04 byte-exact, REL-EM-10.
- [ ] 8.7 Determinism across thread counts and platforms. Verify "Thread count independence", REL-EM-11.
- [ ] 8.8 The `emcheck` command with setup-file defaults and `--fail-on-violation`. Verify "No rules", "Setup file supplies the temperature", REL-EM-13.
- [ ] 8.9 After G1-SPICE: REL-EM-14 and -15 (INV-CHAIN EM on sg13g2 and gf180mcuD); REL-EM-16 (sky130A, every item `unchecked`). Verify the replay.

## 9. COSIM (R3; after 6)

- [ ] 9.1 Hook R2 in `sim/deck` (`DutPostProcessor`, null by default). Verify the SIM deck goldens replay unchanged.
- [ ] 9.2 The grid writer and `irdrop -source cosim -prepare` (`REL-IR-006` for an unsuitable base job), node-voltage reading without a solve. Verify "Prepared co-simulation" with a replayed result.
- [ ] 9.3 After G2-COSIM: REL-IR-08 and -16 (the 10 % method target on the reference designs), REL-EM-09 (redistribute against cosim). Verify the replay and record the measured gaps in the decision table.

## 10. VIS core (R3; after 6, 8)

- [ ] 10.1 `read_run` and `datasets()` (values copied, qualifiers, ranges, limits), node regions from `geometry.csv` (Q-RELIABILITY-14, -27). Verify "Values come from the run", "Wire split between its two nodes".
- [ ] 10.2 2D heat-map scene: colour maps shared with the 3D view, hatch for unchecked, opacity, legend, 8×8-pixel worst markers. Verify "Violation visible when zoomed out", "Overlay not saved", REL-VIS-01..03.
- [ ] 10.3 Time scrubbing model shared with the waveform cursor; "worst time". Verify "Jump to worst time", REL-VIS-05.
- [ ] 10.4 Violation browser model (sort, filter, step, counts, stale). Verify "Select violation" at view-model level, REL-VIS-06.
- [ ] 10.5 Review notes with the settings display name (Q-RELIABILITY-24). Verify "Note carried to a new run", "No display name", REL-VIS-07.
- [ ] 10.6 Cross-probe targets (current trace, schematic net, layout selection, diagnostics). Verify "Show current waveform", "No schematic", REL-VIS-08.
- [ ] 10.7 PNG export of the heat map with legend through `display/export/`; plugin overlay registration when the host exists. Verify an export test and a registration test with a fake host.

## 11. SIGNOFF (R3; after 8)

- [ ] 11.1 The optional checklist item registered into `tapeout/signoff`, results from the newest runs with `is_stale`, qualifiers, waivers. Verify "Stale after edit", REL-EM-12.

## 12. GOLDEN (R1–R3)

- [x] 12.1 `tools/golden/authoring/reliability_cases.py`: LAD, MESH10, the strap cells, INV-CHAIN on sg13g2, gf180mcuD and sky130A (Q-RELIABILITY-26), the rule-file and table inputs. Verify two runs give the same bytes.
- [x] 12.2 `tools/golden/compare/rel_csv.py` (exact on one platform, 1e-9 across platforms, status equality away from thresholds). Verify its own tests.
- [ ] 12.3 The RELIABILITY steps of `golden-capture.yml`; G1-NET: REL-IR-06, -18 from Magic 8.3.694 in CI. Verify the capture run id and three identical captures.
  - Round note (2026-12-27, R1): the capture step is written (`--gate G1-NET`). Open: the capture run id and three identical captures.
- [ ] 12.4 G1-SPICE: the reference ngspice captures (REL-IR-01..05, -07, -10, -15, -17; the INV-CHAIN jobs with currents saved) in CI. Verify the capture run id.
  - Round note (2026-12-27, R1): the capture step is written (`--gate G1-SPICE`). Open: the capture run id. Before a capture commits `expected/` for a case whose replay test is still pending, the case needs a `deviations.toml` deferral.
- [ ] 12.5 G2-COSIM: the prepared co-simulation decks run by the reference ngspice (REL-IR-08, -16; REL-EM-09) in CI. Verify the capture run id.

## 13. DESIGN and SHELL (R1, R3)

- [x] 13.1 Boards `docs/design/mockups/ReliabilityRun.dc.html`, `ReliabilityBrowser.dc.html`, `ReliabilityHeatMap.dc.html` and the conformance page. Verify the design review (delegable sign-off).
  - Round note (2026-12-27, R1): three boards and `docs/design/m10-reliability-ui-conformance.md`; the design review is recorded as a delegated sign-off.
- [ ] 13.2 The Reliability menu and window (Q-RELIABILITY-23). Verify "Heat map from the menu", "No run yet" at view-model level.
- [ ] 13.3 IR and EM dialogs and the setup editor, running the commands on the job host; the runs list with stale badges. Verify view-model tests and a CI window test on Linux.
- [ ] 13.4 EM rules panel (effective file, source, curves, project override, the sky130 gap message and import). Verify "UI explains the gap".
- [ ] 13.5 The 2D heat map on the canvas and the time cursor link. Verify a headless image test and REL-VIS-02's pixel probe.
- [ ] 13.6 The violation browser panel, notes and cross-probe menu. Verify view-model tests.
- [ ] 13.7 The 3D binding: the reliability branch of the field-source factory through `DatasetFieldSource`, the Dataset stepper, stale and missing notices; tick the IR/EM half of m10-3d-view task 15.4. Verify "Via colored in 3D", "Same values in 2D and 3D", "Stale run in 3D", REL-VIS-04, -10, and a CI window test "3D tab with the EM overlay".

## 14. PERF (R4)

- [ ] 14.1 `bench/reliability/` (synthetic 10^6-node grid, a 10^6-tile supply net, the sky130A `user_project_wrapper` grid) and the `reliability-bench` job with recorded runner baselines (Q-RELIABILITY-29). Verify "Supply network construction" and REL-IR-12 on the runner; the M3 Pro run is the user's item.

## 15. FUZZ (R1–R4)

- [ ] 15.1 `fuzz_em_rules`, `fuzz_device_currents`, `fuzz_current_table`, `fuzz_rel_setup`, `fuzz_rel_run_files` (run.json and the CSVs), `fuzz_review_notes`. Verify each builds and runs in the fuzz CI smoke.
  - Round note (2026-12-27, R1): `fuzz_em_rules` with a seed corpus; the five other targets join the list when their sources land (`tests/fuzz/CMakeLists.txt`). Open: the fuzz CI smoke run, and the other five targets (rounds 2-3).
- [ ] 15.2 Ten minutes per target in fuzz-nightly with no finding. Verify the nightly run id.

## 16. INTEGRATION (R4; exit, design D19)

- [ ] 16.1 Retire this change's `CORE-NOTIMPL` row. Verify grep and the scaffold test.
- [x] 16.2 `THIRD_PARTY_NOTICES.md` Eigen row; `check_third_party_notices.py`. Verify 0 problems.
  - Round note (2026-12-27, R1): done early with the Eigen vendoring: the notices row and section; `check_third_party_notices.py` 0 problems.
- [ ] 16.3 `scripts/check_requirement_coverage.py`: REL-IR-13 and REL-VIS-09 listed as deferred to M14 (Q-RELIABILITY-25). Verify the coverage report.
- [ ] 16.4 `docs/contributing/reliability.md`, roadmap M10 status, CHANGELOG, README. Verify review.
- [ ] 16.5 Fill the D19 exit table in `docs/roadmap.md` with run ids; list the user's items (manual runs on Linux and macOS, the M3 Pro bench) and the two open rows. Verify `check_requirement_coverage.py` and `openspec validate --all --strict`.
- [ ] 16.6 Archive the change after the exit table is met.
