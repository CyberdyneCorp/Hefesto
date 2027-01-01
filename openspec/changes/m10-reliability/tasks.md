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

- [x] 2.1 The `reliability` core area: `src/core/{include/hefesto,src}/reliability/{rules,network,solver,ir,devcur,em,store,vis,cmd,signoff}/` with the interfaces of design D4 as area-contract headers, `sources.cmake`, `codes.cpp` with the codes of D17, `reliability` in `HEFESTO_CORE_AREAS` and the test area list, the `CodeArea` row, `docs/diagnostics/codes/reliability.md`, the next free `CORE-NOTIMPL` row (re-checked against main and against m10-diff-collab), in its own commit. Verify the build on the three CI legs and `scripts/check_core_includes.py`.
  - Round note (2026-12-27, R1): landed (`reliability/{rules,network,solver,ir,devcur,em,store,vis,cmd,signoff}`, `codes.cpp` with one `codes.inc` per module, `docs/diagnostics/codes/reliability.md`, `CORE-NOTIMPL-017`: 015 is reserved by the m12-plowing plan and 016 by m10-diff-collab's round 1). Built with warnings as errors on macOS arm64; `check_core_includes.py` 0 forbidden includes; the code-table and docs tests pass. Open: the build on the three CI legs (the PR's CI run).
  - Round note (2026-12-28, R2): the open item was the CI legs: CI run 52211659949 of PR #242 (the R1 merge): linux-x64 gcc-11/gcc-latest/clang-14/clang-latest, linux-arm64 gcc/clang, macos-arm64 latest and Xcode-oldest, ASan and TSan legs all pass.
- [x] 2.2 Register `irdrop`, `emcheck` and `emrules` (one line in `cmd/all_commands.cpp`) answering the `CORE-NOTIMPL` code; `help` for each; the abbreviation test that no existing command becomes ambiguous, both modes. Verify the help and abbreviation tests.
  - Round note (2026-12-27, R1): `irdrop` and `emcheck` answer `CORE-NOTIMPL-017`; the three commands are in the `*script` table, exact names only (Q-RELIABILITY-32); `tests/unit/reliability/cmd/scaffold_test.cpp` checks help and that every prefix of every existing command name resolves as before in both lookup modes.

## 3. RULES (R1; after 2)

- [x] 3.1 Rule-file reader and validation (`REL-EMR-001..009`, the limits of Q-RELIABILITY-22), type resolution against the technology (`REL-EMR-008`). Verify "Overlapping width ranges", "Unknown layer name" and REL-EMR-04, -05.
  - Round note (2026-12-27, R1): `rules/reader.cpp`, `rules/resolve.cpp`; the scenarios in `rules_test.cpp`, REL-EMR-04 and -05 replayed from their committed inputs by `golden_inputs_test.cpp`. `maxInclusive` defaults to true (Q-RELIABILITY-31).
- [x] 3.2 Rule source precedence (project file, selected adapter, PDK store, other adapters; `REL-EMR-020`). Verify "Project override wins", "sky130 without user data", REL-EMR-03, -08.
  - Round note (2026-12-27, R1): `select_rules` implements the order (project, selected adapter, PDK store unless `unavailable`, other adapters by plugin id); "Project override wins", "sky130 without user data" and REL-EMR-08 pass. Open: REL-EMR-03 runs `emcheck -supplies` (EM, round 2); the PDK adapter sources join when the plugin host offers rule files.
  - Round note (2026-12-28, R2): REL-EMR-03 passes: `emcheck -supplies` on a technology named sky130A with no project file gives REL-EMR-020 naming sky130A and every row `unchecked` (`tests/unit/reliability/cmd/runs_test.cpp` "REL-EMR-03", "No rules"). The PDK adapter sources still join when the plugin host offers rule files.
- [x] 3.3 Limit lookup and temperature interpolation (`REL-EMR-010`, `-011`). Verify "Narrow IHP metal1 uses the absolute limit", "Wide IHP metal2 scales with width", "Width boundary", "gf180 interpolation at 100 °C", "Below the table", "Above the table", REL-EMR-06, -07.
  - Round note (2026-12-27, R1): `rules/lookup.cpp`; REL-EMR-06 and -07 are unit tests on the bundled files.
- [x] 3.4 Bundled files for sg13g2, gf180mcuA–D, sky130A/B with provenance and `note`s (Q-RELIABILITY-2, -3, -5, -12); the resistor-terminal and fill rule (Q-RELIABILITY-4). Verify "TopVia2 per-cut limit", "gf180mcuD top metal", "gf180mcuD lower metal", "Resistor-terminal metal uses the parent's limit", REL-EMR-01, -02, -10.
  - Round note (2026-12-27, R1): the seven bundled files are in `assets/reliability/` and embedded in the core; "TopVia2 per-cut limit", "gf180mcuD top metal", "gf180mcuD lower metal", REL-EMR-01 and -02 pass; resistor-terminal types take the parent's rules by Q-RELIABILITY-30 and fill types get none. Open: "Resistor-terminal metal uses the parent's limit" and REL-EMR-10 also need the item status `pass` (EM 8.4, round 2); the contact type lists are pending REL-EMR-09 (3.5).
  - Round note (2026-12-28, R2): the item status part is in: "Resistor-terminal metal uses the parent's limit: the item is pass (REL-EMR-10)" checks the rmetal2 item through `check_item` (JMAXM2, 2 mA, ratio 0.75, `pass`) in `tests/unit/reliability/em/em_test.cpp`. The contact type lists stay best knowledge until REL-EMR-09 (3.5).
- [ ] 3.5 REL-EMR-09 in CI: every bundled rule type exists in the pinned Magic technology file of its PDK. Verify the CI job on Linux.
  - Round note (2026-12-27, R1): not started: the CI job that checks the bundled type lists against the pinned Magic technology files. Until then an absent name gives REL-EMR-008 only.
- [x] 3.6 `emrules show|validate|export` with shortest round-trip numbers. Verify "Show rule" and REL-EMR-01 byte-exact.
  - Round note (2026-12-27, R1): `emrules show|validate|export` in `reliability/cmd/commands.cpp`; the effective file is the project's `reliability/em-rules.json`, else the bundled file of the technology's name. REL-EMR-01 is checked line for line.

## 4. NETWORK (R1; after 2)

- [ ] 4.1 Hook R1 in `extresist/network`: `record_rectangles` and `source_rect`, inert when clear. Verify "Resistor rectangles recorded" and the M7 extresist golden replay unchanged (both modes).
  - Round note (2026-12-27, R1): hook R1 landed (`BuildInput::record_rectangles`, `NetResistor::source_rect`); "Resistor rectangles recorded" passes with the two tiles stacked vertically (horizontally abutting tiles of one type and height are one tile in Magic's planes, so the scenario's literal geometry gives one resistor; flagged in the PR for the spec owner), and a test shows the flag-clear network unchanged; the extresist unit tests pass. Open: the M7 extresist golden replay in both modes (CI; `hefesto-cli` does not build locally with the macOS 26 SDK's deprecation of `posix_spawn_file_actions_addchdir_np` under warnings as errors, a main-branch issue).
  - Round note (2026-12-31, R4): the extresist goldens replay with magic-compat ON (NL-RES-01..08, NL-RESNET-01..15, NL-SIM-05: 22 pass; NL-RES-02 and NL-RES-03 are the documented Q-NETLIST-69 deviations). Open: the replay runs with magic-compat ON only, so nothing has checked the OFF mode against a golden.
- [x] 4.2 `build_network` for supply and signal nets with the analysis configuration, Ω and µm conversion, load points from device annotation, black-box port loads (Q-RELIABILITY-7). Verify "Reduction disabled" and a black-box test.
  - Round note (2026-12-27, R1): `reliability/network/build.cpp`: geometry mode (no construction-time reductions), no `reduce()`, the start as a drive point; device S/D terminals and black-box ports as load points. Node capacitance is not filled yet (it needs the capacitance distribution of `reduce()`; IR dynamic runs, round 2).
- [x] 4.3 The network cache keyed by cell, net, staleness digest and extract style; invalidation on edit. Verify a cache test across an edit.
  - Round note (2026-12-27, R1): `NetworkCache` keyed by (cell, net, digest, style) with `invalidate_cell` and a test. Open: hooking the invalidation to the session's edit notifications comes with the IR runs (round 2), so the "across an edit" test is a stand-in.
  - Round note (2026-12-28, R2): still open: IR and EM runs build their networks on every run (no cache use yet), so nothing can go stale through the cache; wiring `NetworkCache` to the session's edit notifications is left for the views (R3), where networks are reused.
  - Round note (2026-12-29, R3): `session::net_network` uses the session's cache (`editor.reliability.networks`), keyed by cell, net, extract style and a digest of the hierarchy's saved files, the `.ext` files read and the source points (Q-RELIABILITY-39); an unsaved edit drops the cell's networks and bypasses the cache; one network per (cell, net, style). "the network cache is reused by later runs and dropped across an edit" (`tests/unit/reliability/cmd/background_test.cpp`) passes locally (macOS arm64): hits on a rerun, an edit gives a larger network and no hit, save and re-extraction cache the new state.
- [ ] 4.4 After G1-NET: REL-IR-06 and REL-IR-18 (resistor counts, values, widths, cut counts against Magic's `.res.ext` with simplification off). Verify the replay on the three CI legs.

## 5. SOLVER (R1; after 2)

- [x] 5.1 Vendor Eigen 3.4.0 unmodified under `third_party/eigen/` with its MPL-2.0 licence; a CMake interface target defining `EIGEN_MPL2_ONLY` and `EIGEN_DONT_PARALLELIZE`; a compile test including every header the solver uses. If `SimplicialLLT` or `AMDOrdering` refuses the MPL-2.0-only mode, implement the fallback of Q-RELIABILITY-20 for that module only and record it in design.md. Verify "Only MPL-2.0 code" on the three CI legs.
  - Round note (2026-12-27, R1): Eigen 3.4.0 vendored unmodified (`third_party/eigen/`, `pin.json`); `hefesto::eigen` defines `EIGEN_MPL2_ONLY` and `EIGEN_DONT_PARALLELIZE`. `SimplicialLLT`, `AMDOrdering`, `ConjugateGradient` and `IncompleteCholesky` compile in that mode (in 3.4.0 the LDL- and CSparse-derived files are MPL-2.0), so no fallback was needed. Open: the three CI legs.
  - Round note (2026-12-28, R2): the open item was the CI legs: CI run 52211659949 of PR #242 (the R1 merge): linux-x64 gcc-11/gcc-latest/clang-14/clang-latest, linux-arm64 gcc/clang, macos-arm64 latest and Xcode-oldest, ASan and TSan legs all pass.
- [x] 5.2 Merging, sources, floating components (`REL-IR-002`, `-003`), canonical assembly. Verify "Floating island" and an assembly-order test.
- [x] 5.3 Cholesky and CG paths, the memory estimate and budget (`REL-IR-005`, `-020`) with an injectable budget. Verify "Source resistance", a forced-CG test, an injected 64 MiB budget test (the desktop stand-in for REL-IR-13).
- [x] 5.4 Transient stepping (backward Euler, trapezoidal) with factor reuse. Verify "RC step response with backward Euler".
- [ ] 5.5 Determinism: `-ffp-contract=off` on the solver sources, one thread, REL-IR-11 byte-identical across 1, 4 and 8 executor threads; cross-platform 1e-9. Verify REL-IR-11 on the three CI legs.
  - Round note (2026-12-27, R1): one thread and `-ffp-contract=off` (core-wide); repeated solves and permuted inputs are bit-identical in the unit tests. Open: REL-IR-11 needs IR run folders (round 2) and the three CI legs.
  - Round note (2026-12-28, R2): still open: IR runs are single-threaded end to end (no executor use), and REL-IR-11 needs the MESH10 run folders compared on the three CI legs; not verified locally.
  - Round note (2026-12-29, R3): `irdrop` runs on the session's task executor; REL-IR-11 (`tests/unit/reliability/cmd/background_test.cpp`: a 10 × 10 ndiff mesh, corner source, ten loads) compares `irdrop-nodes.csv`, `irdrop-devices.csv` and `geometry.csv` with 1, 4 and 8 executor threads and passes locally (macOS arm64). Open: the three CI legs and the cross-platform 1e-9 comparison.
  - Round note (2026-12-31, R4): unchanged code; REL-IR-11 passes here too (Linux x64, GCC). Open: the three CI legs and the cross-platform 1e-9 comparison.
- [ ] 5.6 After G1-SPICE: REL-IR-01..05 and -10 against the reference ngspice within the "Accuracy targets" tolerances. Verify the replay.

## 6. IR (R2; after 4, 5)

- [x] 6.1 Supply definitions from ports, setup file and options (`REL-IR-001`). Verify "Ports as sources".
  - Round note (2026-12-28, R2): `ir/supply.cpp` (`cell_ports`, `resolve_supplies`); "Ports as sources" and the REL-IR-001 / option-precedence test in `tests/unit/reliability/ir/ir_test.cpp`. User-placed points come from the setup file (µm and a layer).
- [x] 6.2 Load sources `sim` (window average, `REL-IR-004`), `estimate`, `table` (with its limits), the `estimated` qualifier. Verify "Missing currents", "Window average", "Oversized current table", REL-IR-09.
  - Round note (2026-12-28, R2): `ir/loads.cpp`: `sim` through the device-current map (`xdut.` + lower-case instance name; device names by Q-RELIABILITY-33), `estimate` (MOSFETs by W, others equally, negative on ground nets), `table` (REL-LIMIT-003, REL-IR-007), window average. "Missing currents", "Window average", "Oversized current table" and REL-IR-09 pass. `cosim` answers CORE-NOTIMPL-017 until COSIM (R3).
- [x] 6.3 Static and dynamic runs, maximum drop and time, decimated series, branch currents. Verify "Two-node ladder", "Ladder branch currents".
  - Round note (2026-12-28, R2): `ir/analysis.cpp`: static and dynamic (BE/trap, fixed step or the job's samples, REL-LIMIT-007 before solving), per-node maximum drop and first time, branch currents per resistor, `decimate_min_max`. "Two-node ladder" and "Ladder branch currents" pass at the IR level (the solver-level ones are R1's). Open: node capacitance from the network's capacitance distribution is not filled (setup-file decaps only), and the decimated series is not stored until the overlay dataset (VIS, R3).
- [x] 6.4 Budgets and `REL-IR-010` ordering, per-supply summaries. Verify "Budget violation", REL-IR-03.
  - Round note (2026-12-28, R2): budgets (5 % static, 10 % dynamic, ground nets against the largest power V_nom, `-budget`/setup overrides), REL-IR-010 over the whole run by drop then device, REL-IR-011 summaries. "Budget violation" and REL-IR-03 pass.
- [x] 6.5 Run storage: UTC ids with escaping and suffix, `run.json` with the staleness record, the setup file, `irdrop-nodes.csv`, `irdrop-devices.csv`, `geometry.csv`, app-storage fallback (Q-RELIABILITY-17..19). Verify "Stored IR run", "Two runs in the same second", "Stale after an edit and a save".
  - Round note (2026-12-28, R2): `store/` (ids, `%XX`, suffixes, `run.json` with the staleness record and the run's request, the three CSV files, `geometry.csv`, setup file read and write, `run_root` with the app-storage fallback REL-STORE-002, `read_run`, `list_runs`) and `run_is_stale` in `ir/run.cpp`. "Stored IR run", "Two runs in the same second" and "Stale after an edit and a save" (also on a restarted session) pass in `tests/unit/reliability/cmd/runs_test.cpp`. A cell's saved file is the one `load` resolves through the search path.
- [ ] 6.6 The `irdrop` command (background, progress, cancel, run id) and `hefesto-cli` exit codes with `--fail-on-violation`. Verify "Headless static run", REL-IR-14.
  - Round note (2026-12-28, R2): `irdrop` parses every option of the synopsis and `--fail-on-violation` (exit status 1 with violations, 2 when the run fails; left alone without it), runs, stores and prints `irdrop: run <id> stored in <folder>`, returning the id. "Headless static run" passes in a script session (`tests/unit/reliability/cmd/runs_test.cpp`). Open: running in the background with progress and cancellation (the job host), and REL-IR-14 itself (`hefesto-cli -T sg13g2`, a PDK run in CI).
  - Round note (2026-12-29, R3): background, progress and cancellation landed (`reliability/cmd/background.cpp`): the work runs on the task executor while the command thread waits on the `RunHost`; progress lines per phase; a cancelled run answers REL-CMD-004 with nothing stored; a second run gets REL-CMD-005 (Q-RELIABILITY-40); a headless session prints only the final line (Q-RELIABILITY-38). Tests in `tests/unit/reliability/cmd/background_test.cpp`. Open: REL-IR-14 (`hefesto-cli` with the captured job `j7`, G1-SPICE).
  - Round note (2026-12-31, R4): nothing left to build; REL-IR-14 needs `hefesto-cli` with the captured job `j7` (G1-SPICE).
- [ ] 6.7 After G1-SPICE: REL-IR-07 and REL-IR-17 (INV-CHAIN static and dynamic on sg13g2, gf180mcuD, sky130A). Verify the replay.

## 7. DEVCUR (R2; after 2)

- [x] 7.1 Device-current map reader (with its limit) and lookup by model; "save currents" saves exactly the mapped vectors. Verify unit tests with a hand-written map.
  - Round note (2026-12-28, R2): `devcur/map.cpp` (schema 1, `element`, terminal `vector` templates with `{inst}`/`{element}`, `sign` `into`/`out`; REL-LIMIT-002, REL-DEVCUR-001), `saved_current_vectors` for "save currents"; hand-written map tests in `tests/unit/reliability/devcur/devcur_test.cpp`. A project `reliability/device-currents.json` is read first (Q-RELIABILITY-37). Hooking "save currents" into the SIM save modes belongs with the bundled maps (7.2).
- [ ] 7.2 Bundled maps for sky130A/B, sg13g2, gf180mcuA–D; REL-IR-15 in CI (every mapped vector present in a reference ngspice run of INV-CHAIN, signs as documented). Verify "Currents of a wrapped PDK device" and REL-IR-15.
  - Round note (2026-12-31, R4): bundled maps for sky130A/B, sg13g2 and gf180mcuA-D (`src/core/src/reliability/devcur/`), embedded; "Currents of a wrapped PDK device" passes. Source and drain both take the drain current (gate and bulk charging currents are neglected), so a rail's average current is right and its instantaneous current is approximate. The gf180mcu and sg13g2 vector names and the PMOS signs were written without a simulator run. Open: REL-IR-15 in CI, which checks exactly these.

## 8. EM (R2; after 3, 4, 6)

- [x] 8.1 Items for selected nets (wire and cut, fill excluded, `no-resistance`). Verify "Via item with two cuts", "Fill is not an item", REL-EM-07.
  - Round note (2026-12-28, R2): `em/metrics.cpp` (`build_items` in canonical order, fill by name, Q-RELIABILITY-34; zero-resistance cuts `no-resistance`). "Via item with two cuts", "Fill is not an item" and REL-EM-07 pass.
- [x] 8.2 Branch current sources: `irdrop`, `cosim` first for signal nets, `redistribute` with `REL-EM-004` (Q-RELIABILITY-10). Verify "Charging current through a wire", "Co-simulation preferred for a signal net", REL-EM-08.
  - Round note (2026-12-28, R2): `em/redistribute.cpp` and `em/run.cpp`: `irdrop` replays the newest non-stale IR run's request (Q-RELIABILITY-36), `cosim` reads `<net>.g<k>` node vectors when the job holds them, else `redistribute` (`approximate`). "Charging current through a wire", REL-EM-08 and "Co-simulation preferred for a signal net" (function level and on a session job) pass. Node capacitance is 0 until the network carries it (6.3).
- [x] 8.3 Exact piecewise-linear metrics, per-cut values, direction (`REL-EM-002`). Verify "Metrics of a bidirectional waveform", "DC current", REL-EM-01, -02.
  - Round note (2026-12-28, R2): exact piecewise-linear metrics, per-cut division, direction. "Metrics of a bidirectional waveform" (REL-EM-01) and "DC current" (REL-EM-02) pass.
- [x] 8.4 Limit comparison and item status. Verify "IHP metal2 pass and warn", "IHP via1 violation", "gf180 bidirectional current uses peakdir", REL-EM-03..05.
  - Round note (2026-12-28, R2): `em/check.cpp` (`check_item`, via then contact for cuts). "IHP metal2 pass and warn" (REL-EM-03), "IHP via1 violation" (REL-EM-04), "gf180 bidirectional current uses peakdir" (REL-EM-05) pass.
- [x] 8.5 Grouping and ordering of `REL-EM-010/011/020/021`. Verify "Series segments grouped", REL-EM-06.
  - Round note (2026-12-28, R2): union-find per (net, type) over shared end nodes; REL-EM-010/011/020/021 ordered by ratio, net, box y, x. "Series segments grouped" (REL-EM-06) passes.
- [ ] 8.6 `em-items.csv` (exact row format, order), `run.json` counts and `limitations`. Verify "Row format", "Limitations in the report", REL-EM-04 byte-exact, REL-EM-10.
  - Round note (2026-12-28, R2): `render_em_csv` (row format, sort order; unchecked rows carry their reason in `rule_id`, Q-RELIABILITY-35) and `run.json` per-net counts and `limitations`. "Row format", REL-EM-04 byte-exact and "Limitations in the report" pass. Open: REL-EM-10 (INV-CHAIN supplies from REL-IR-07, G1-SPICE).
  - Round note (2026-12-31, R4): nothing left to build; open: REL-EM-10 (INV-CHAIN, G1-SPICE).
- [ ] 8.7 Determinism across thread counts and platforms. Verify "Thread count independence", REL-EM-11.
  - Round note (2026-12-28, R2): items are checked one after another and rows written after a stable sort, so no output depends on threads; open: REL-EM-11 (INV-CHAIN, G1-SPICE) and the platform comparison in CI.
  - Round note (2026-12-29, R3): item metrics are computed by index range on the executor (`em/parallel.cpp`) and limits compared in item order; "Thread count independence" (`tests/unit/reliability/cmd/background_test.cpp`) compares `em-items.csv` and the diagnostics with 1 and 8 threads on a 24 × 24 mesh and passes locally. Open: REL-EM-11 (G1-SPICE).
  - Round note (2026-12-31, R4): nothing left to build; open: REL-EM-11 (G1-SPICE) and the platform comparison in CI.
- [ ] 8.8 The `emcheck` command with setup-file defaults and `--fail-on-violation`. Verify "No rules", "Setup file supplies the temperature", REL-EM-13.
  - Round note (2026-12-28, R2): `emcheck` with every option of the synopsis, setup-file temperature, `--fail-on-violation` (exit status 1 with a `fail` item). "No rules" and "Setup file supplies the temperature" pass, and a failing design sets status 1 in a script session. Open: REL-EM-13 through `hefesto-cli` (the golden run).
  - Round note (2026-12-29, R3): `emcheck` runs in the background like `irdrop` (6.6) and takes its window from the setup file when `-window` is not given. Open: REL-EM-13 through `hefesto-cli`.
  - Round note (2026-12-31, R4): nothing left to build; open: REL-EM-13 through `hefesto-cli` (needs the captured run).
- [ ] 8.9 After G1-SPICE: REL-EM-14 and -15 (INV-CHAIN EM on sg13g2 and gf180mcuD); REL-EM-16 (sky130A, every item `unchecked`). Verify the replay.

## 9. COSIM (R3; after 6)

- [ ] 9.1 Hook R2 in `sim/deck` (`DutPostProcessor`, null by default). Verify the SIM deck goldens replay unchanged.
  - Round note (2026-12-29, R3): `sim::DeckContext::dut_post_processor` (empty by default) is called by `compose_layout` before composition; `tests/unit/sim/deck/dut_post_processor_test.cpp` checks that an identity post-processor gives the same deck bytes and a replacing one changes the DUT text and adds map entries; the SIM deck, sim, sim command, netlist and schematic simulation unit tests pass locally. Open: the deck goldens replayed in CI.
  - Round note (2026-12-31, R4): hook R2 has its first user (9.2) and the deck unit tests pass. Open: the SIM deck goldens need the embedded engine, so every SIM case is skipped here; CI replays them.
- [x] 9.2 The grid writer and `irdrop -source cosim -prepare` (`REL-IR-006` for an unsuitable base job), node-voltage reading without a solve. Verify "Prepared co-simulation" with a replayed result.
  - Round note (2026-12-29, R3): node-voltage reading without a solve landed: `irdrop -source cosim -job <id>` reads `xdut.<net>.g<k>` per node and solves nothing (`solver: none` in `run.json`); `emcheck` shares the reader (`session::cosim_node_volts`); tested in `background_test.cpp`. Open: the grid writer and `-prepare` (answers CORE-NOTIMPL-017), which need device entries in the net-name map to match load points to the DUT's device cards (Q-RELIABILITY-33 (c)); then REL-IR-006 and "Prepared co-simulation".
  - Round note (2026-12-31, R4): the grid writer (`src/core/src/reliability/ir/cosim.cpp`): in the DUT of the base job's testbench every supply net becomes its analysis network (`Rgrid_<net>_<k>` between `<net>.g<a>` and `<net>.g<b>`, `Rsrc_`/`Vsrc_<net>_<k>` from the port to the source nodes), device source and drain words move to their load points' nodes, and the net-name map gains the grid nodes. `irdrop -source cosim -prepare -job <base>` submits it through the session's job manager (`sim::submit_testbench`, `sim::wait_for_job`), waits with progress and cancellation, and the run then reads the new job. REL-IR-006 when the base job is neither a transient nor an operating point, or has no testbench of the session, no layout DUT of the cell, or its netlist does not match the network. "Prepared co-simulation" passes with a replayed result (a stand-in engine that answers the grid node voltages) in `tests/unit/reliability/ir/cosim_test.cpp`; a real ngspice run is REL-IR-08 (9.3).
- [ ] 9.3 After G2-COSIM: REL-IR-08 and -16 (the 10 % method target on the reference designs), REL-EM-09 (redistribute against cosim). Verify the replay and record the measured gaps in the decision table.

## 10. VIS core (R3; after 6, 8)

- [x] 10.1 `read_run` and `datasets()` (values copied, qualifiers, ranges, limits), node regions from `geometry.csv` (Q-RELIABILITY-14, -27). Verify "Values come from the run", "Wire split between its two nodes".
  - Round note (2026-12-31, R4): `vis/run_files.hpp` (readers of the four CSV files with the row limit) and `vis/datasets.cpp`; "Values come from the run" (REL-VIS-01 on a unit fixture) and "Wire split between its two nodes" pass. Open: `ir.current` has no regions and says why: no run file stores branch currents (Q-RELIABILITY-41, proposed).
  - Round note (2026-12-31, R4 follow-up): `ir.current` reads `irdrop-branches.csv` or the series at the cursor (Q-RELIABILITY-41, approved); a run without them says so.
- [x] 10.2 2D heat-map scene: colour maps shared with the 3D view, hatch for unchecked, opacity, legend, 8×8-pixel worst markers. Verify "Violation visible when zoomed out", "Overlay not saved", REL-VIS-01..03.
  - Round note (2026-12-31, R4): `vis/heat_map.cpp`: a draw-list scene (colours of the 3D view's bands, hatch, opacity, legend, worst marker per 8 x 8 pixel bin). "Violation visible when zoomed out" (REL-VIS-02), "Overlay not saved" (REL-VIS-03) and REL-VIS-01 pass at model level on unit fixtures; the pixel probe of the running application is 13.x.
- [x] 10.3 Time scrubbing model shared with the waveform cursor; "worst time". Verify "Jump to worst time", REL-VIS-05.
  - Round note (2026-12-31, R4): `vis/time_cursor.cpp`; "Jump to worst time" (REL-VIS-05) passes at model level. Open: the overlay values at the cursor's time, which no run file stores (Q-RELIABILITY-41, proposed); `TimeCursor::values_follow()` is false until then.
  - Round note (2026-12-31, R4 follow-up): the IR overlays follow the cursor when the run stores its series (`DatasetOptions::time_s`, `TimeCursor::value_time()`).
- [x] 10.4 Violation browser model (sort, filter, step, counts, stale). Verify "Select violation" at view-model level, REL-VIS-06.
  - Round note (2026-12-31, R4): `vis/browser.cpp`; "Select violation" and REL-VIS-06 pass at view-model level.
- [x] 10.5 Review notes with the settings display name (Q-RELIABILITY-24). Verify "Note carried to a new run", "No display name", REL-VIS-07.
  - Round note (2026-12-31, R4): `vis/notes.cpp` (`review.json`, keyed by net, layer, rule and box); "Note carried to a new run" (REL-VIS-07) and "No display name" pass. Open: the settings key of the display name does not exist yet, so callers pass the author and the default is empty.
  - Round note (2026-12-31, R4 follow-up): the setting `reliability.review-author` (Q-RELIABILITY-42, approved), user layer only, empty by default. No command or settings screen edits it yet; it is read from `preferences.json`.
- [x] 10.6 Cross-probe targets (current trace, schematic net, layout selection, diagnostics). Verify "Show current waveform", "No schematic", REL-VIS-08.
  - Round note (2026-12-31, R4): `vis/cross_probe.cpp`; "Show current waveform", "No schematic" and REL-VIS-08 pass, with REL-VIS-004 for a target that cannot be resolved. Open: the current trace of runs that are not `cosim`, whose series no run file stores (Q-RELIABILITY-41, proposed).
  - Round note (2026-12-31, R4 follow-up): "show current" also uses the series of the EM run or of its IR run, and the constant current of a static IR run.
- [x] 10.7 PNG export of the heat map with legend through `display/export/`; plugin overlay registration when the host exists. Verify an export test and a registration test with a fake host.
  - Round note (2026-12-31, R4): `vis/export.cpp` over `display/export/` (an optional overlay of `export_png`), and `vis/plugin_overlay.cpp`; the export test and the registration test (the plugin host's overlay store) pass.

## 11. SIGNOFF (R3; after 8)

- [x] 11.1 The optional checklist item registered into `tapeout/signoff`, results from the newest runs with `is_stale`, qualifiers, waivers. Verify "Stale after edit", REL-EM-12.
  - Round note (2026-12-31, R4): `signoff/item.cpp` (`ReliabilityItemProvider`), registered by the `signoff run` command when it runs in a session with an editor; "Stale after edit" and REL-EM-12 pass, and `signoff run` reports the item. Not registered in the desktop's sign-off panel, whose runs are on a worker thread, nor in the headless sign-off mode of `hefesto-cli`, which has no session: there the item still says it is not available.
  - Round note (2026-12-31, R4 follow-up): `hefesto-cli --signoff` compares the stored runs with the saved layout (Q-RELIABILITY-43, proposed); the Sign-off panel uses a copy of the session's design taken when the run starts. The panel's model is tested; its one hook in `src/shell/desktop/src/signoff_panel.cpp` was not compiled here (no Vulkan SDK). The provider now also looks in the app-storage folder that `irdrop` and `emcheck` use.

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
  - Round note (2026-12-28, R2): `fuzz_device_currents`, `fuzz_current_table`, `fuzz_rel_setup` (read, write, read again must agree) and `fuzz_rel_run_files` (`run.json` read-back) with seed corpora; their seed replays pass locally. Open: `fuzz_review_notes` (VIS, R3) and the fuzz CI smoke of the new targets.
  - Round note (2026-12-31, R4): `fuzz_review_notes`, and `fuzz_rel_run_files` now reads the four CSV files and drives the views; seed corpora for both. All six build here with the replay driver and their seeds pass (`fuzz-seeds.*`). Open: the fuzz CI smoke.
- [ ] 15.2 Ten minutes per target in fuzz-nightly with no finding. Verify the nightly run id.

## 16. INTEGRATION (R4; exit, design D19)

- [ ] 16.1 Retire this change's `CORE-NOTIMPL` row. Verify grep and the scaffold test.
- [x] 16.2 `THIRD_PARTY_NOTICES.md` Eigen row; `check_third_party_notices.py`. Verify 0 problems.
  - Round note (2026-12-27, R1): done early with the Eigen vendoring: the notices row and section; `check_third_party_notices.py` 0 problems.
- [ ] 16.3 `scripts/check_requirement_coverage.py`: REL-IR-13 and REL-VIS-09 listed as deferred to M14 (Q-RELIABILITY-25). Verify the coverage report.
- [ ] 16.4 `docs/contributing/reliability.md`, roadmap M10 status, CHANGELOG, README. Verify review.
- [ ] 16.5 Fill the D19 exit table in `docs/roadmap.md` with run ids; list the user's items (manual runs on Linux and macOS, the M3 Pro bench) and the two open rows. Verify `check_requirement_coverage.py` and `openspec validate --all --strict`.
- [ ] 16.6 Archive the change after the exit table is met.
