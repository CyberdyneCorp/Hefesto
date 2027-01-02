# Design: M10 reliability (reliability-em-rules, reliability-ir-drop, reliability-em-check, reliability-visualization)

> Drafted 2026-12-25 against origin/main 0619ebb52. Every decision this design cites was approved on 2026-12-25 with its recommended option under the user's standing rule of 2026-12-02 ("follow the recommendation"), except Q-RELIABILITY-21 (legal) and Q-RELIABILITY-28 (outside persons), which stay open and which no requirement depends on. See "Decisions this design depends on". The spec deltas under `specs/` carry the answers and are synced into the living specs at G0 (task 1.3).

## Context

See proposal.md for the motivation and what exists. The conventions of M0–M10 hold:
- SPDX headers; Catch2 tags `[cap:<capability>][req:<exact requirement heading>]`.
- Diagnostic codes are the `REL-EMR-*`, `REL-IR-*`, `REL-EM-*` codes the specs name, plus `REL-VIS-*` and `REL-LIMIT-*` (D17), in `docs/diagnostics/codes/reliability.md`.
- Cognitive complexity at most 15 per function in the core and 8–12 in the shell view models (cognitive-complexity skill); the rule-file validator's field switch may go to 25. Irreducible functions are flagged in the pull request.
- No UI, GPU, Raven or process headers in the core (`scripts/check_core_includes.py`).
- Golden references from Magic and from the reference ngspice are captured only in CI (`golden-capture.yml`); neither is run locally.
- Crashes, undefined behaviour and hangs are fixed in both `magic-compat` modes (X-2 tier 1). Every requirement here is `native`; behaviour is the same in both modes.

What is particular to this change:

1. **Three producers, one consumer pattern.** IR runs and EM runs write files (`run.json`, CSVs); every view (2D heat map, 3D overlay, violation browser, checklist item, cross-probes) reads those files through one reader and never recomputes (Q-RELIABILITY-27). That keeps 2D and 3D identical and makes views work on a run copied from another machine.
2. **The network is Magic's, the analysis is not.** The analysis network is the extresist construction with reductions off (Q-RELIABILITY-6 (a)), so resistances agree with Magic's `.res.ext` (captured in CI); everything after it is native numerics checked against the reference ngspice.
3. **Two small hooks into finished areas.** Hook R1 records each resistor's source rectangle in `extresist/network` (Q-RELIABILITY-13); hook R2 lets the deck preparation replace supply nets by their analysis network for co-simulation (Q-RELIABILITY-16). Both are additive and inert unless reliability asks for them.
4. **Determinism with a third-party solver.** Eigen runs single-threaded on a canonically ordered matrix (D-39, Q-RELIABILITY-20); the CSV files are compared byte for byte across thread counts and within 1e-9 across platforms.
5. **The 3D binding already exists.** `DatasetFieldSource` and the 3D tab's IR drop and Electromigration entries landed with m10-3d-view round 8; this change supplies the data and closes the IR/EM half of that change's task 15.4.

## Goals / Non-Goals

**Goals:**
- Every requirement of the four capabilities after the deltas (40 requirements) on Linux and macOS; the core on iPadOS (built in CI, budget logic tested on desktop), view models for every view.
- IR solver agreement with the reference ngspice within the "Accuracy targets"; EM arithmetic equal to the hand oracles.
- The 3D view's IR drop and Electromigration overlays working on real runs, so m10-3d-view task 15.4 and its exit can close.

**Non-Goals:** see proposal.md "Non-goals".

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | Every row the specs cite has a `Resolution:` line (done 2026-12-25); the deltas are synced into the living specs and `skip_specs: true` is set (task 1.3); `check_milestone_readiness.py --milestone M10` lists no `reliability-*` entry. | every other task |
| G1-NET | REL-IR-06 and REL-IR-18 captured: Magic 8.3.694 `extresist` with simplification off writes the `.res.ext` of the strap cells (CI). | the NETWORK replay checks (4.4) |
| G1-SPICE | The reference ngspice captures of REL-IR-01..05, -10, -15 and the INV-CHAIN jobs on sg13g2, gf180mcuD and sky130A (CI). | the SOLVER, IR and EM replay checks |
| G2-COSIM | REL-IR-08, -16 and REL-EM-09 captured: the prepared co-simulation decks run by the reference ngspice (CI). | the `cosim` checks and the accuracy row |
| Exit | D19 | the reliability part of M10 |

| Round | Core | Golden and tooling | Desktop, perf |
|---|---|---|---|
| R1 | SCAFFOLD (2); RULES (3); NETWORK (4, hook R1); SOLVER (5) | GOLDEN authoring, G1-NET and G1-SPICE captures (12.1–12.4); fuzz targets of R1 (15.1) | DESIGN boards (13.1) |
| R2 | IR (6); DEVCUR (7); EM (8) | G2-COSIM capture (12.5) | — |
| R3 | COSIM (9, hook R2); VIS core (10); SIGNOFF (11) | — | SHELL menu, dialogs, browser, heat map, time cursor, 3D binding (13.2–13.7) |
| R4 | — | — | PERF (14); fuzz runs (15.2); INTEGRATION (16) |

R1 starts after G0. Unit tests on hand-built networks do not wait for any capture; replay checks wait for their gate.

### D2. Licence boundary

- **Eigen 3.4.0** (MPL-2.0): vendored unmodified, header-only, under `third_party/eigen/` with `COPYING.MPL2` and the upstream README; compiled with `EIGEN_MPL2_ONLY` (task 5.1 proves every included header passes) and `EIGEN_DONT_PARALLELIZE`. A `THIRD_PARTY_NOTICES.md` row names it. `check_third_party_notices.py` covers the row. The App Store question is the open legal row Q-RELIABILITY-21; until it is answered, the iPadOS build keeps the same code (the core must build there), and the distribution decision is the user's or counsel's.
- **PDK documents**: the bundled rule files carry numbers from IHP's process spec and the gf180mcu design manual with provenance (`source` members, the `ihp ref:` and `gf ref:` traces of the specs); both PDKs are Apache-2.0; no text is copied.
- **Magic** (UC Berkeley notice): nothing new is ported; the network is M7's port. Magic runs only in CI for `.res.ext` references.
- **ngspice**: the reference ngspice of the SIM capture image runs only in CI; the embedded ngspice is used through M9 for `sim` and `cosim` jobs as today (Q-SIM rows unchanged).

### D3. Layout of the code, workstreams and ownership

New core area `reliability` (codes `REL-*`):

| Module | Path (`src/core/{include/hefesto,src}/reliability/…`) | Owner |
|---|---|---|
| Rule files, validation, precedence, lookup, temperature, bundled data loader | `rules/` | RULES |
| Analysis networks (from extresist), cache, staleness inputs | `network/` | NETWORK |
| Matrix assembly, ordering, Cholesky and CG, memory estimate | `solver/` | SOLVER |
| Supplies, loads, static and dynamic runs, branch currents, budgets | `ir/` | IR |
| Device-current maps | `devcur/` | DEVCUR |
| Items, sources, metrics, limits, grouping, report | `em/` | EM |
| Run folders, ids, `run.json`, CSV writers and readers, setup files, staleness | `store/` | IR (writer), VIS (reader) |
| Datasets, node regions, browser model, review notes, cross-probe targets | `vis/` | VIS |
| `irdrop`, `emcheck`, `emrules` | `cmd/` | IR, EM, RULES |
| Co-simulation preparation | `ir/cosim/` | COSIM |
| Checklist item | `signoff/` (registered into `tapeout/signoff`) | SIGNOFF |
| Desktop screens | `src/shell/desktop/src/reliability_*.cpp` | SHELL |

| Workstream (tasks.md section) | Requirements | Owns (may edit) |
|---|---|---|
| DECIDE (1) | — | `docs/decisions/open-questions/RELIABILITY.md`, `docs/decisions/m10-reliability-decision-table.md`, D-39 in `audit/DECISIONS.md`, P-21's solver sentence, the living specs touched by the deltas |
| SCAFFOLD (2) | — | skeletons, `docs/diagnostics/codes/reliability.md`, the `CORE-NOTIMPL` row; additive lines in `src/core/CMakeLists.txt`, `diag/codes.cpp`, `diag/area_codes.hpp`, `cmd/all_commands.cpp`, `tests/unit/CMakeLists.txt` |
| RULES (3) | every `reliability-em-rules` requirement | `reliability/rules/`, `assets/reliability/*/em-rules.json` |
| NETWORK (4) | `reliability-ir-drop` "Power-grid network extraction" | `reliability/network/`; hook R1 in `extresist/network/` (named exception, EXTRESIST owner reviews) |
| SOLVER (5) | "Grid solver", "Performance and memory" (solve) | `reliability/solver/`, `third_party/eigen/`, its CMake target |
| IR (6) | "Supply definitions", "Load current sources" (`sim`, `estimate`, `table`), "Static analysis", "Dynamic analysis", "Branch currents", "Drop budget and violations", "Reliability run storage", "The irdrop command", "Accuracy targets", "Reliability input limits" | `reliability/{ir,store,cmd}/` |
| DEVCUR (7) | "Load current sources" (device-current map) | `reliability/devcur/`, `assets/reliability/*/device-currents.json` |
| EM (8) | every `reliability-em-check` requirement except "Sign-off checklist item" | `reliability/em/`, the `emcheck` handler |
| COSIM (9) | "Load current sources" (`cosim`, preparation) | `reliability/ir/cosim/`; hook R2 in `sim/deck/` (named exception, SIMDECK owner reviews) |
| VIS (10) | every `reliability-visualization` requirement (core and view models) | `reliability/vis/`, the plugin overlay registration |
| SIGNOFF (11) | `reliability-em-check` "Sign-off checklist item" | `reliability/signoff/`, one registration line in `tapeout/signoff` |
| GOLDEN (12) | the REL cases | `tests/golden/RELIABILITY/`, `tools/golden/authoring/reliability_cases.py`, `tools/golden/compare/rel_csv.py`, the RELIABILITY steps of `golden-capture.yml` |
| DESIGN, SHELL (13) | the desktop parts of `reliability-visualization`; "Rule file authoring and inspection" (UI) | `docs/design/mockups/Reliability*.dc.html`, `docs/design/m10-reliability-ui-conformance.md`, `src/shell/desktop/src/reliability_*.cpp`, menu entries, the heat-map pass in `canvas_overlay.cpp`, the field-source factory branch in `view3d_overlay.cpp` (named exception), the waveform cursor link |
| PERF (14) | "Performance and memory" | `bench/reliability/`, the `reliability-bench` job of `perf.yml` |
| FUZZ (15) | limits | `tests/fuzz/fuzz_{em_rules,device_currents,current_table,rel_setup,rel_run_files,review_notes}.cpp` |
| INTEGRATION (16) | exit | `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `THIRD_PARTY_NOTICES.md`, `docs/contributing/reliability.md`, `scripts/check_requirement_coverage.py` (the M14 deferrals of Q-RELIABILITY-25) |

**Hook R1 (`extresist/network`).** `BuildInput` gains `bool record_rectangles = false`; `NetResistor` gains `std::optional<db::Rect> source_rect`. When the flag is set, the tile pass stores the tile's rectangle (wire) or the contact rectangle (contact) on each resistor it creates; merges are off in analysis mode, so no rectangle needs combining. With the flag clear (every existing caller) nothing changes: a regression test replays the M7 extresist goldens with the flag clear and asserts identical output.

**Hook R2 (`sim/deck`).** The layout DUT preparation gains an optional `DutPostProcessor` (a `std::function` taking the DUT subcircuit text and the net-name map, returning the replaced text and the added map entries). Null by default; `irdrop -source cosim -prepare` passes the grid writer of D10. The deck goldens (SIM area) replay unchanged.

Merge protocol for shared files: additive edits only, each in its own commit; the second change to merge rebases and keeps both sides. m10-diff-collab edits several of the same shared files (`all_commands.cpp`, `codes.cpp`, `menu_bar_model.cpp`, `canvas_overlay.cpp`, `perf.yml`); the two changes take different `CORE-NOTIMPL` numbers (each re-checks the next free one at SCAFFOLD).

### D4. Interfaces

```cpp
namespace hefesto::reliability {
// rules/
struct LimitQuery { tech::TileType type; Kind kind; std::optional<double> width_um; Metric metric; Direction dir; double temp_c; };
struct Limit { double amps_or_ratio; std::string rule_id; LimitType type; };
class RuleSet { /* effective file, source path, status, rules */ 
 public: std::optional<Limit> lookup(const LimitQuery&, diag::Sink&) const; };
diag::Outcome<RuleSet> load_rules(const Project&, const pdk::Entry&, const tech::Technology&, const Limits&);
// network/
struct AnalysisNetwork { std::string net; std::vector<Node> nodes; std::vector<Resistor> resistors; /* R in ohm, rect in um, cuts, type, width_um */
                         std::vector<LoadPoint> loads; std::vector<SourcePoint> sources; };
diag::Outcome<AnalysisNetwork> build_network(const CellRef&, std::string_view net, const BuildOptions&, CancelToken);
// solver/
struct SolveResult { std::vector<double> v; Method method; std::size_t iterations; };
diag::Outcome<SolveResult> solve_static(const Grid&, std::span<const double> b, const SolverOptions&, CancelToken);
class TransientSolver { /* factor once per h; step(b_next) */ };
std::size_t estimate_bytes(const Grid&, Method);
// ir/ and em/
diag::Outcome<RunId> run_irdrop(const IrOptions&, Session&, ProgressSink&, CancelToken);
diag::Outcome<RunId> run_emcheck(const EmOptions&, Session&, ProgressSink&, CancelToken);
// store/ and vis/
diag::Outcome<StoredRun> read_run(const Path& folder, const Limits&);
std::vector<view3d::overlay::FieldSet> datasets(const StoredRun&, const DatasetOptions&);   // values copied
bool is_stale(const StoredRun&, const Session&);
}
```

`datasets()` is the single reader of Q-RELIABILITY-27: the 2D heat map draws its `FieldSet`s through a 2D painter, and the 3D tab hands them to `DatasetFieldSource::put`.

### D5. Rule files (RULES)

- The reader is nlohmann/json under the 1 MiB and 4 096-rule limits, with the checks of "Rule file validation" in the order the spec lists them, each with its code. Unknown members are refused (`REL-EMR-002`).
- Precedence follows "Rule source precedence"; the PDK adapter sources are asked through the plugin host when it is present and skipped otherwise.
- Lookup: width-range selection, `perWidth` and `perArea` scaling with `widthAdjust`, direction fallback (`uni`/`bi` → `any`), and temperature by log-linear interpolation in 1/T between points, no credit below the first point, unchecked above the last (`REL-EMR-010` once per rule per run).
- Resistor-terminal types resolve to their parent metal through the technology's residue lists (ADDED requirement); fill types are filtered out when items are built (EM, D9), because they belong to no analysed net.
- Bundled files under `assets/reliability/<pdk>/em-rules.json`, installed read-only with the app and offered as the PDK-store entry's file for those PDKs; their type lists are checked against the pinned Magic technology files in CI (REL-EMR-09).
- `emrules show|validate|export` with the output format of "Rule file authoring and inspection" (shortest round-trip numbers via `std::to_chars`).

### D6. Analysis networks (NETWORK)

For each supply net: run M7's construction on the analysed cell with the analysis configuration of "Power-grid network extraction" and `record_rectangles` set (hook R1); convert R to Ω (double), rectangles and widths to µm; collect load points from device annotation (black boxes: port locations, Q-RELIABILITY-7); name nodes `<net>.n<k>` in construction order, then sort canonically for the solver. The cache key is (cell, net, staleness digest of D11, extract style); the cache lives for the session and is dropped on any edit of a cell of the hierarchy. Construction of several nets runs on the task executor, one net per task, results ordered by net name.

### D7. Solver (SOLVER)

- Assembly as "Grid solver" steps 1–4 into a CSR matrix in canonical order (Eigen `SparseMatrix<double, ColMajor, int64_t>` built from sorted triplets, so summation order is fixed).
- Cholesky: `SimplicialLLT` with `AMDOrdering`; CG: `ConjugateGradient<…, Lower|Upper, IncompleteCholesky<double>>` with the 1e-10 relative stop and the 10·n iteration cap. If task 5.1 shows a module refuses `EIGEN_MPL2_ONLY`, the fallback of Q-RELIABILITY-20 replaces that module only.
- Memory estimate from the symbolic factorisation's non-zero count (Cholesky) or 6·nnz + 8·n doubles (CG), compared with the budget (50 % of physical memory, 1.5 GiB on iPadOS, injectable for tests) before numeric work; `REL-IR-020` otherwise.
- Transient: backward Euler or trapezoidal on `G + C/h` (resp. `G + 2C/h`), factor reused while h is bit-equal; samples kept per D8.
- Determinism: one thread; floating-point contraction off for `reliability/solver/` (`-ffp-contract=off`, as `display/export/`); results compared across 1, 4 and 8 executor threads (REL-IR-11) and across the three CI platforms within 1e-9.

### D8. IR runs (IR, DEVCUR)

- Supplies from ports (`use power`/`use ground`), the setup file and options, in that order of increasing precedence; `REL-IR-001` for a supply without sources.
- Loads: `sim` reads, for each load point's device, the vectors the PDK's device-current map names (loaded from `hefesto/reliability/device-currents.json`; bundled for sky130A/B, sg13g2, gf180mcuA–D), averaged over the window for static runs; `estimate` by W ratio; `table` through the net-name map; `cosim` per D10.
- Static and dynamic runs per the spec; dynamic keeps per-node maximum drop and time, and full series for selected nodes and the overlay, decimated to 2 000 samples per node by interval min/max.
- Run storage per the amended "Reliability run storage": UTC id with escaping and suffix, `run.json` with the staleness record (D11), CSV writers with `%.6e`/`%.4f` via a locale-independent formatter, rows sorted as specified.
- `irdrop` runs on the session's job host with progress (nets built, solve phases, steps) and cancellation; `hefesto-cli` exit codes 0, 1 (`--fail-on-violation` with violations), 2 (error).

### D9. EM runs (EM)

- Items from the analysis networks of the selected nets (signal nets get the same construction); fill types excluded; zero-resistance contacts `unchecked` with reason `no-resistance`.
- Sources: `irdrop` for supply nets (from the named or newest non-stale IR run), `cosim` first then `redistribute` for signal nets (amended "Branch current sources"); redistribution solves the Laplacian per sample with the same solver (origin grounded), imbalance `REL-EM-004`.
- Metrics computed exactly for the piecewise-linear waveform as specified; per-cut division; direction classification.
- Limit comparison, grouping (union-find over shared end nodes within net and layer), ordering, `em-items.csv` with the exact row format, `limitations` in `run.json`.
- Items are processed in parallel by index range; rows are written after a stable sort, so output is identical for any thread count (REL-EM-11).

### D10. Co-simulation (COSIM)

`irdrop -source cosim -prepare -job <base>`: re-run the base job's deck preparation with hook R2's post-processor, which removes the supply nets' device-terminal connections from the DUT subcircuit and writes, per supply net, one `R` card per analysis resistor between `<net>.g<k>` nodes, ties each device terminal to its load node, and ties the DUT's supply ports to the source nodes through R_s; the net-name map gains the `<net>.g<k>` entries with their positions. The job is submitted through `sim::JobManager` with node voltages saved; when it completes, the IR run reads V(node) directly ("no grid solve"). EM runs then find the job for `cosim` signal and supply nets. A preparation whose base job is not a layout-DUT transient or op job is refused (`REL-IR-006`).

### D11. Staleness and setup (IR, VIS)

The staleness record and setup file follow the amended "Reliability run storage". Hashes are computed on the loader thread and cached per file by (size, mtime). The run list, the browser, the checklist item and the 3D binding all use `is_stale`, so they agree.

### D12. Views (VIS)

- **Datasets** from the stored files only (Q-RELIABILITY-27). The node and resistor geometry the views need is not in `irdrop-nodes.csv`, so every IR and EM run also stores `geometry.csv` (`net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,node_a,node_b`, one row per resistor, sorted by net then item index; amended "Reliability run storage"). Views read it and never rebuild networks. Node regions follow the half-rectangle rule (Q-RELIABILITY-14) on those rows.
- **2D heat map**: a canvas overlay pass above layout layers and below selection; colour maps from the 3D view's `heat_map` and `em.ratio` bands (shared code), hatch for unchecked, opacity, legend, and the 8×8-pixel worst-item markers when items are smaller than a pixel.
- **3D**: the field-source factory gets a reliability branch: newest non-stale run of the rendered cell → `DatasetFieldSource` with the run's sets; the Dataset stepper lists `ir.drop`, `ir.current` (IR) or `em.ratio`, `em.density`, `em.cut` (EM); stale or missing → `VIEW3D-OVERLAY-005` with the reason. Picking selects the browser row.
- **Time scrubbing**: the waveform viewer's cursor is shared when it shows the run's job; "worst time" moves both.
- **Browser, notes, cross-probes**: view models over the stored files; notes in `review.json` with the settings display name (Q-RELIABILITY-24); "Show current" adds the stored or derived trace to the waveform viewer; schematic cross-probe through the net-name map.
- **Export**: PNG through `display/export/` with the legend composited.
- **Plugins**: the datasets register as read-only overlays when the plugin host's overlay registry exists (M13 plugins); otherwise the registration is a no-op.

### D13. Desktop (DESIGN, SHELL)

Boards first (`ReliabilityRun.dc.html`: IR and EM dialogs, setup editor, runs list; `ReliabilityBrowser.dc.html`; `ReliabilityHeatMap.dc.html`: legend, opacity, markers), reviewed against `hefesto-design-system`; then the Reliability menu and window (Q-RELIABILITY-23), the EM rules panel with the sky130 gap message and import, the dialogs running the commands on the job host, the runs list with stale badges, the browser, the heat map on the canvas, the time cursor link and the 3D entries. Accessibility labels for each control; iPadOS screens in M14 on the same view models (Q-RELIABILITY-25).

### D14. Sign-off item (SIGNOFF)

One optional checklist item "Electromigration and IR drop" (category `electrical`, severity `warning` unless the profile says otherwise) registered into `tapeout/signoff`; its result is computed from the newest EM and IR runs of the top cell with `is_stale`; qualifiers `estimated`/`approximate` shown; staleness and waivers follow the checklist's own rules.

### D15. Golden-case plan (GOLDEN)

`tests/golden/RELIABILITY/CASES.md` keeps REL-EMR-01..09, REL-IR-01..14, REL-EM-01..13, REL-VIS-01..09 and adds REL-EMR-10, -11, REL-IR-15..20, REL-EM-14..16, REL-VIS-10..13 (this plan). Sources:
- **Magic 8.3.694 in CI (G1-NET):** REL-IR-06 and REL-IR-18 (`extresist all` with `simplify off` and `extout on`; the analysis network's resistor count, values within float mΩ, widths and via counts compared with the `.res.ext`).
- **Reference ngspice in CI (G1-SPICE, G2-COSIM):** the solver cases (REL-IR-01..05, -10), the device-current map check (REL-IR-15: INV-CHAIN per PDK, every mapped vector present and with the documented sign), INV-CHAIN static and dynamic (REL-IR-07, -17), co-simulation (REL-IR-08, -16; REL-EM-09).
- **Hand oracles:** the metric, limit, grouping and report-row cases (REL-EMR-01..08, -10, -11; REL-EM-01..08, -10..16), the visualization cases on stored runs (REL-VIS-*).
- **INV-CHAIN** is authored on sg13g2, gf180mcuD and sky130A by `reliability_cases.py` (Q-RELIABILITY-26).
- The `rel_csv` comparator: exact for CSV files on the same platform, 1e-9 relative across platforms with identical statuses except within 1e-9 of a threshold.
- REL-IR-13 and REL-VIS-09 are listed as deferred to M14 (Q-RELIABILITY-25).

### D16. Limits

As "Reliability input limits" (Q-RELIABILITY-22), in `reliability::Limits`, each with a `REL-LIMIT-001..008` code; plus the memory budget (`REL-IR-020`).

### D17. Diagnostic codes

The spec codes (`REL-EMR-001..011`, `-020`; `REL-IR-001..006`, `-010`, `-020`; `REL-EM-002`, `-004`, `-010`, `-011`, `-020`, `-021`), `REL-IR-006` (co-simulation base job refused, new), `REL-VIS-001..` (stale run, no run, unreadable run file), `REL-LIMIT-001..008`. Unlanded paths answer the next free `CORE-NOTIMPL` code (re-checked at SCAFFOLD; m10-diff-collab takes another), retired at exit.

### D18. Threading and cancellation

Network construction per net and EM items per range run on the task executor with deterministic gathering; the solver is single-threaded; every long loop checks the cancel token. Commands run on the session job host; the shell never blocks the UI thread.

### D19. Exit list

| Item | Evidence |
|---|---|
| Coverage of the four capabilities (40 requirements), REL-IR-13 and REL-VIS-09 deferred to M14 | `check_requirement_coverage.py --capability <each> --classes native` |
| REL goldens replay on Linux x86_64, Linux aarch64, macOS arm64; G1-NET, G1-SPICE, G2-COSIM captured | CI run ids |
| Accuracy targets 1 and 3 (solver; `sim` against `cosim` on the reference designs) | REL-IR-04, -05, -08, -17 |
| Determinism (thread counts, platforms) | REL-IR-11, REL-EM-11 |
| Fuzz targets 10 minutes each, no finding | fuzz-nightly run id |
| `reliability-bench`: 10^6-node solve within 10 s and 4 GiB; construction within 30 s; runner gates | perf run id; the user's M3 Pro run |
| m10-3d-view task 15.4 IR/EM half verified on a real run (REL-VIS-04, -10) | CI window test |
| No `CORE-NOTIMPL` path of this change; row retired | grep |
| Eigen notice; `EIGEN_MPL2_ONLY` build | `check_third_party_notices.py`; CI |
| Desktop screens, board conformance, design review | conformance page; review sign-off (delegable) |
| Manual runs on Linux and macOS | the user's items |
| Open, not blocking: Q-RELIABILITY-21 (legal), Q-RELIABILITY-28 (publishers) | decision table |
| `openspec validate --all --strict`; roadmap, CHANGELOG, README | CI |

## Area contracts

- `reliability/rules`, `solver`, `em` (metrics, limits) are pure: no session, no files beyond what they are handed.
- `reliability/network` reads the session's cells and calls `extresist`; nothing else in the area touches the database.
- `reliability/vis` reads stored runs only; it never calls the solver or the network builder.
- The shell owns windows and the job host; view models hold no Raven types.

## Risks / Trade-offs

- **Float mΩ resistances** (Q-RELIABILITY-6): very wide straps lose precision; accepted for Magic agreement, measured on the strap cases.
- **Decoupled `sim` currents** ignore the drop's feedback on device current; `cosim` is the sign-off path and the 10 % target is tracked, not guaranteed.
- **Redistribution error** on signal nets without `cosim`: rows are marked `approximate`, and REL-EM-09 measures it.
- **Eigen in MPL-2.0-only mode** may refuse `SimplicialLLT` at the pinned version; the fallback is planned (Q-RELIABILITY-20) and task 5.1 decides it on day one.
- **Run-folder geometry file** grows with the network (about 100 bytes per resistor); within the 2^22-row read-back limit for views, larger runs show the truncated notice.
- **Unconfirmed PDK interpretations** (Q-RELIABILITY-28): the bundled files say so in `note`, and the EM panel shows the source.

## Migration Plan

Additive: new area, new files under `reliability/` in projects, new bundled data. Hooks R1 and R2 are inert by default. No existing file format changes.

## Open Questions

Two rows stay open and block nothing: Q-RELIABILITY-21 (legal review of MPL-2.0 in the App Store build; before the iPadOS beta in M14) and Q-RELIABILITY-28 (asking the PDK publishers). Rounds record new rows as Q-RELIABILITY-30 onward.

## Decisions this design depends on

Approved 2026-12-25 under the user's standing rule of 2026-12-02 (follow the recommendation), recorded in `docs/decisions/open-questions/RELIABILITY.md` and `audit/DECISIONS.md`:

| Row | Option recorded |
|---|---|
| Q-RELIABILITY-1 | (a) sky130 `unavailable`; outreach part open (Q-28) |
| Q-RELIABILITY-2 | (a) avg, any, 105 °C single point; outreach open |
| Q-RELIABILITY-3 | (a) tabulated points, log-linear in 1/T, 110 °C default; confirmation open |
| Q-RELIABILITY-4 | (a) explicit lists checked in CI; `rmetal*` → parent; fill excluded |
| Q-RELIABILITY-5 | (a) whole-window `peakdir`; confirmation open |
| Q-RELIABILITY-6 | (a) extresist construction, reductions off |
| Q-RELIABILITY-7 | (a) black boxes as sinks; PSM import later |
| Q-RELIABILITY-8 | (a) `sim` default, `cosim` for sign-off |
| Q-RELIABILITY-9, D-39 | Eigen, MPL-2.0 only, single thread; legal review open (Q-21) |
| Q-RELIABILITY-10 | (c) `cosim` when available, else `redistribute` |
| Q-RELIABILITY-11 | (a) effects not modelled, stated in reports |
| Q-RELIABILITY-12 | 6 kÅ row documented only |
| Q-RELIABILITY-13 | (a) source rectangles recorded (hook R1) |
| Q-RELIABILITY-14 | (a) half-rectangle node regions |
| Q-RELIABILITY-15 | (a) bundled device-current maps |
| Q-RELIABILITY-16 | (a) `-prepare` with hook R2 |
| Q-RELIABILITY-17 | (a) UTC ids, `%XX` escaping, numeric suffix |
| Q-RELIABILITY-18 | (a) hash-based staleness record |
| Q-RELIABILITY-19 | (a) `reliability/setup/<cell>.json` |
| Q-RELIABILITY-20 | (a) Eigen 3.4.0 with the planned fallback |
| Q-RELIABILITY-22 | (a) the limits table (input-limit row) |
| Q-RELIABILITY-23 | (a) Reliability menu and window |
| Q-RELIABILITY-24 | (a) settings display name, never the OS account |
| Q-RELIABILITY-25 | (a) iPadOS screens and two simulator cases in M14 |
| Q-RELIABILITY-26 | (a) INV-CHAIN on sg13g2, gf180mcuD, sky130A |
| Q-RELIABILITY-27 | (a) one dataset reader for 2D and 3D |
| Q-RELIABILITY-29 | (a) 30 s construction target |
| Q-RELIABILITY-21, -28 | open (legal; outside persons) |

## As landed (R1)

- **Plugin command classes** (`src/core/src/plugin/perm/command_class_table.inc`): `emrules` and `emrules show|validate` are `read`; `emrules export <file>` is `file_write` with the file as its target (argument 1); `irdrop` and `emcheck` are `file_write` and refused to plugins (-1), as `extresist` is, until their report outputs land in R2.

Round R1, 2026-12-27 (branch `m10-reliability-round1`). Gate G0 (task 1.3) was closed first: the deltas are in the living specs, the delta folder is gone and `skip_specs: true` is set.

- **SCAFFOLD (D3, D17).** `src/core/{include/hefesto,src}/reliability/` with one `sources.cmake` and `codes.inc` per module, assembled by `reliability/codes.cpp` into the `reliability` area (prefix `REL`). Codes beyond the spec list: `REL-NET-001` (a network cannot be built), `REL-CMD-001..003` (command usage, files, console output) and `REL-VIS-001..003` (stale, no run, unreadable). The stub code is `CORE-NOTIMPL-017`; `CORE-NOTIMPL-015` is reserved by the m12-plowing plan and `CORE-NOTIMPL-016` by m10-diff-collab's round 1 (whichever merges second keeps both rows). `ir/`, `em/`, `store/`, `vis/`, `devcur/` and `signoff/` hold area-contract headers whose functions answer `CORE-NOTIMPL-017` (simplified from D4: `run_irdrop` and `run_emcheck` take the editor state and a `CancelToken`; the job host and progress sink join in R2). `irdrop`, `emcheck` and `emrules` are registered in the `*script` table, exact names only, so no Magic abbreviation changes (Q-RELIABILITY-32). Shared limits are `reliability::Limits` (`common.hpp`).
- **RULES (D5).** `rules/reader.cpp` (nlohmann/json; the checks in spec order: -001, -002 for the whole file, then -003, -004, -005 over every rule, then -007; `width`/`widthAdjust` on a non-wire rule is -002), `rules/resolve.cpp` (exact type names or aliases, multi-type aliases expanded; -008 per unknown entry; then -006 and -009; `select_rules`), `rules/lookup.cpp` (direction level first, then the width filter; a query direction `any` is looked up as `uni`; the default temperature is `basis.temperatureC`, else the rule's last point; -010 once per rule for the life of a `RuleSet`, so one set per run). The resistor-terminal parent is derived from the technology, not from residues (they have none): Q-RELIABILITY-30. `maxInclusive` defaults to true: Q-RELIABILITY-31. The bundled files are embedded from `assets/reliability/<pdk>/em-rules.json` by `rules/sources.cmake`; their contact and via type lists are best knowledge of the open_pdks and IHP technologies until REL-EMR-09 (task 3.5) checks them; gf180 vias are listed per variant (via1 to the via below the top metal). `emrules` reads the project's `reliability/em-rules.json` relative to the working folder, else the bundled file named by the technology's name.
- **NETWORK (D6, hook R1).** Hook R1 as planned (`BuildInput::record_rectangles`, `NetResistor::source_rect`, also round-tripped through `reduce()`'s working graph). `build_network` yanks the net, builds with `geometry` set (no construction-time reductions) and never calls `reduce()`; the start point is a drive point (`NetDriver::drive_only`), since supply sources are not device terminals. Load points are the S/D terminals of the annotated devices (gate and substrate excluded) and black-box ports (passed as sink ports; the first node inside the port rectangle). Node capacitance is left for R2 (before `reduce()` the network holds node areas). The cache is a thread-safe map keyed by `NetworkKey`; the session's edit hook is R2's.
- **SOLVER (D7).** `solver/system.cpp` (union-find merging with the canonically first member as representative; the first R_s = 0 source in canonical order fixes a node; floating parts by flood fill from sourced nodes; unknowns numbered in code-point order of node names; resistors stamped in (smaller, larger, R) order), `solver/numeric.cpp` (Eigen `SimplicialLLT<…, Lower, AMDOrdering<int64_t>>`, `ConjugateGradient<…, Lower|Upper, IncompleteCholesky<double, Lower, AMDOrdering<int64_t>>>` with tolerance 1e-10 and 10·n iterations; a failed factorisation falls back to CG), `solver/solve.cpp`. The budget check runs twice: first the CG estimate (6 nnz + 8 n doubles) from counts only, before any matrix is assembled (REL-IR-020 there, so a 10^6-node grid fails before a large allocation); then the Cholesky estimate from the symbolic non-zero count of the AMD-ordered factor (Eigen's elimination-tree count, without allocating the factor) chooses the method. `default_memory_budget(physical, ipados)` takes the physical memory from the caller (the core cannot query it). Floating nodes are NaN in the voltage vector. Eigen needed no fallback (task 5.1). `-ffp-contract=off` already applies to the whole core.
- **GOLDEN (D15).** `tools/golden/authoring/reliability_cases.py` writes 15 cases (G1-NET: REL-IR-06, -18; G1-SPICE: REL-IR-01..05, -07, -10, -15, -17; hand oracles REL-EMR-04, -05, -08, REL-IR-20) deterministically; `tools/golden/compare/rel_csv.py` (`rel-csv:exact`, `rel-csv`, `rel-csv:warn=<r>`); two capture steps in `golden-capture.yml`. REL-EMR-04, -05 and -08 are replayed by `tests/unit/reliability/rules/golden_inputs_test.cpp`. The strap tiles of REL-IR-06 and -18 abut vertically (Magic merges horizontally abutting tiles of one height). The REL-IR-05 decks bound ngspice's step by h; the SOLVER replay (5.6) integrates on the raw file's own time points.
- **DESIGN (D13).** `ReliabilityRun`, `ReliabilityBrowser`, `ReliabilityHeatMap` boards and `docs/design/m10-reliability-ui-conformance.md`; review recorded as a delegated sign-off. Board choices for SHELL to confirm: F8 / Shift+F8 step violations; view-model names on the conformance page are placeholders.
- **FUZZ (D16).** `fuzz_em_rules` (read, resolve against `tests/data/reliability/rel.tech`, show, look up every type, kind, metric and direction at three temperatures) with a seed corpus; the other five targets join `HEFESTO_FUZZ_TARGETS` when their sources exist.
- **Open after R1.** CI legs (2.1, 5.1, 5.5), the extresist golden replay (4.1), REL-EMR-09 (3.5), the item status of REL-EMR-10 and REL-EMR-03 (EM, R2), the session edit hook of the cache (4.3), the G1-NET and G1-SPICE captures (12.3, 12.4; `deviations.toml` deferrals for cases whose replay is pending must land with the first capture), and the other fuzz targets (15.1).
- **For the spec owner.** "Resistor rectangles recorded" places its two tiles side by side with equal height; Magic's planes store them as one tile, so the analysis network has one resistor there. The scenario needs tiles of different heights or a vertical stack.

## As landed (R2)

Round R2, 2026-12-28 (branch `m10-reliability-round2`): IR (6.1–6.5), DEVCUR (7.1) and EM (8.1–8.5), with the session commands; the reference-tool replays (6.7, 7.2, 8.9) and the CLI goldens wait for CI.

- **Interfaces (D4, simplified).** Pure parts: `ir/supply.hpp` (`cell_ports`, `resolve_supplies`), `ir/loads.hpp` (`sim_loads`, `estimate_loads`, `parse_current_table`, `table_loads`, `window_average`), `ir/analysis.hpp` (`analyse`, `time_points`, `decimate_min_max`), `em/em.hpp` (items, metrics, `check_item`, `redistribute`, `branch_currents`, `group_diagnostics`, `render_em_csv`, `em_limitations`), `devcur/devcur.hpp`, `store/store.hpp` and `store/format.hpp`. Session parts: `ir/ir.hpp` (`analyse_irdrop`, `run_irdrop`, `run_is_stale`) and `em/run.hpp` (`run_emcheck`), which take the editor state, a file system, a sink and a `CancelToken`; `src/core/src/reliability/cmd/session.{hpp,cpp}` (internal) opens the cell's `.ext` model, names devices, builds one net's network (supply sources passed to the construction as ports so each gets a node), reads stored jobs (`<project>/sim/<job>/result.raw`, the last transient plot) and setup files, and computes the staleness record.
- **Devices (Q-RELIABILITY-33).** Load points carry model, MOSFET width and terminal names (`s`, `d`); instance names are the flat netlister's counter names, the simulator path `xdut.<lower-case name>`.
- **Device-current maps (Q-RELIABILITY-15, -37).** Schema 1: `devices.<model>.element` and `terminals.<name>.{vector, sign}`, `{inst}` and `{element}` expanded in lower case. The project's `reliability/device-currents.json` is read when present; the bundled maps are task 7.2.
- **Runs.** IR runs store `run.json` (the staleness record of D11 and the run's `request`, so EM can replay it: Q-RELIABILITY-36), `irdrop-nodes.csv`, `irdrop-devices.csv` (sorted by drop, net, device) and `geometry.csv`; EM runs store `run.json` (per-net source and counts, `limitations`, temperature), `em-items.csv` and `geometry.csv`. A cell's saved file for the record is the file `load` resolves through the search path. Runs go to `<project>/reliability/` or, when that is not writable, to the app storage folder (`platform::default_storage_dir()`) with REL-STORE-002.
- **EM sources.** Supply nets replay the named or newest non-stale IR run; signal nets use a job's `<net>.g<k>` node vectors when present (`cosim`), else redistribution (`approximate`), with the origin node 0 grounded. Unchecked rows give their reason in `rule_id` (Q-RELIABILITY-35). Fill types are recognised by name (Q-RELIABILITY-34).
- **Commands.** `irdrop` and `emcheck` take every option of their synopses plus `--fail-on-violation` (script exit status 1 on violations or `fail` items, 2 when the run fails) and print `<command>: run <id> stored in <folder>`; they run in the calling script for now (no job host, no progress, no cancellation: open in 6.6).
- **Codes.** Added `REL-IR-007` (malformed current table), `REL-IR-011` (supply summary), `REL-DEVCUR-001`, `REL-STORE-001..003`, `REL-CMD-004` (cancelled).
- **Fuzz.** `fuzz_device_currents`, `fuzz_current_table`, `fuzz_rel_setup`, `fuzz_rel_run_files` with seed corpora.
- **Open after R2.** Network node capacitance (dynamic runs and redistribution use setup decaps only), the cache's edit hook (4.3), REL-IR-11 and REL-EM-11 in CI (5.5, 8.7), background runs with progress and cancellation (6.6), the CLI goldens REL-IR-14 and REL-EM-13, REL-EM-10 (INV-CHAIN, G1-SPICE), the bundled device-current maps and "save currents" in the SIM save modes (7.2), `cosim` preparation (9.x), `fuzz_review_notes`.
- **For the spec owner.** "EM report file" does not say where an unchecked row's reason goes (Q-RELIABILITY-35); "Load current sources" names only the PDK store entry as the map's home (Q-RELIABILITY-37); "Reliability run storage" lists no branch-current file, so EM replays the IR run (Q-RELIABILITY-36).

## As landed (R3)

Round R3, 2026-12-29 (branch `m10-reliability-round3`): the network cache in use (4.3), background runs (6.6, 8.8), thread-count determinism (5.5, 8.7), hook R2 (9.1) and the `cosim` reading of node voltages (part of 9.2).

- **Session (D6, D18).** `editor::EditorState::reliability` is a `reliability::Session` (`reliability/session.hpp`): the session's `NetworkCache`, the run in progress, its cancel flag and the desktop's `RunHost` (the LVS pattern of `lvs/cmd/run_host.hpp`).
- **Network cache (D6, Q-RELIABILITY-39).** `session::net_network` takes networks from the cache under (cell, net, digest, extract style). The digest is the SHA-256 of the saved files of the analysed hierarchy and of the `.ext` files read (the staleness record's digests, computed once in `open_cell`), plus the net's source points. While a cell of the hierarchy has unsaved edits, the cell's networks are dropped and the cache is bypassed; once saved, the new digest misses and the new network is cached. `NetworkCache::put` keeps one network per (cell, net, style).
- **Background runs (D8, D18).** `irdrop` and `emcheck` run through `run_in_background` (`reliability/cmd/background.cpp`): the work goes to the session's task executor; the command thread waits, calling `RunHost::run_waiting` at the host's interval; progress lines (`building network VDD (1/2)`, `reading load currents (sim)`, `solving (static)`, `computing the metrics of <n> items`, `storing the run`) go to `RunHost::run_progress`; `cancel_run` sets the flag, every phase boundary and each dynamic step checks it, and a cancelled run answers REL-CMD-004 with nothing stored. A run asked for while one is in progress gets REL-CMD-005 (Q-RELIABILITY-40). A headless session has no host and prints only the final line (Q-RELIABILITY-38). The run reads the layout on the worker thread while the command thread waits, so the host must not edit the database (as for LVS).
- **Determinism (D7, D9).** EM metrics are computed by index range (`for_ranges`, 256 items per range) on the executor, with the calling thread claiming ranges too, so a run already on a one-thread pool does not wait on itself; limits are then compared one item after the other in item order (the rule set's once-per-rule REL-EMR-010 needs that order). IR runs do not use extra threads: network construction stays one net after another on the run's thread (the per-net parallel construction of D6 is left to PERF, task 14.1, which measures construction). REL-IR-11 runs a layout analogue of MESH10 (a 10 × 10 ndiff mesh with a corner source and ten loads) with 1, 4 and 8 executor threads and compares the three CSV files byte for byte; "Thread count independence" compares `em-items.csv` and the diagnostics with 1 and 8 threads on a 24 × 24 mesh (more than two ranges of items).
- **emcheck setup defaults (8.8).** The window comes from the setup file when `-window` is not given (the temperature already did); `run.json` records the window used.
- **Hook R2 (D3, D10).** `sim::DeckContext::dut_post_processor` (a `sim::DutPostProcessor` returning a `sim::DutReplacement`: DUT lines and map entries to add), empty by default. `compose_layout` calls it after the renames, the mismatch flag and the map, before composition. With it empty every deck is unchanged.
- **`cosim` node voltages (part of 9.2).** `irdrop -source cosim -job <id>` reads each supply node's voltage from the job's vector `xdut.<net>.g<k>` (or `v(...)`, any case; k the node's canonical index) and solves no grid: static runs average each node over the window, dynamic runs take the job's samples; drops, branch currents, device drops and budgets follow as for a solved run; `run.json` records the supply's solver as `none` and the total current as the current the sources feed into the network. `emcheck` and `irdrop` share the reader (`session::cosim_node_volts`). `-prepare` is parsed and answers CORE-NOTIMPL-017: the grid writer and the job submission are not written yet.
- **Codes.** Added `REL-CMD-005` (a run is in progress).
- **Open after R3.** The grid writer and `irdrop -source cosim -prepare` (REL-IR-006, the submission through `sim::JobManager`, "Prepared co-simulation"): the writer has to match the analysis network's load points to the DUT netlist's device cards, whose names in the hierarchical deck are not yet tied to the `.ext` device order (Q-RELIABILITY-33 (c)); the CLI goldens REL-IR-14 and REL-EM-13 (`hefesto-cli` on sg13g2 with the captured job `j7`, G1-SPICE); REL-EM-10 and REL-EM-11 (INV-CHAIN, G1-SPICE); the cross-platform comparison of REL-IR-11 within 1e-9 (the CI legs each run the thread-count test).
- **For the spec owner.** Q-RELIABILITY-38 (where headless progress goes), -39 (what the cache's "modification stamp" is) and -40 (a second run while one is in progress) are flagged for "The irdrop command", "The emcheck command" and "Power-grid network extraction".

## As landed (R4)

Round R4, 2026-12-31: the bundled device-current maps (7.2), the co-simulation preparation (9.2), the headless view core (section 10), the sign-off item (11.1) and the last fuzz target (15.1).

- **Device-current maps.** Embedded per PDK, read after the project's own map. Source and drain take the drain current with opposite signs. The names and signs wait for REL-IR-15.
- **Terminal names.** A load point's `s`/`d` now follows the netlister's order of the device card (before, the two could be exchanged for a wrapped device), so a map's sign applies to the terminal the simulator calls source. The unit fixture `nfet_job` had its currents the wrong way round and was corrected with it.
- **Networks.** Node capacitance is filled from the extraction's distribution, and redistribution and dynamic runs use it. EM runs record the job of their signal nets.
- **`-prepare` (D10).** The command thread builds the supply networks as the run does (`supplies::prepare`, shared), writes them into the DUT through hook R2, submits the testbench of the base job and waits (`run_waiting`); the run then reads the new job like any `cosim` run. `<net>.g<k>` numbers nodes by canonical index (`canonical_nodes`, shared by writer and reader). A source with no resistance is a 0 V source (`Vsrc_`), one per node, since two in parallel would be a loop. The bulk word stays on the port. Black-box loads are refused with REL-IR-006.
- **View core (D12-D14).** One reader (`load_run`, `datasets`) feeds the heat map, the 3D field set, the browser, the time cursor and the plugin overlay store; all are value types without UI or GPU headers. New code REL-VIS-004 (`No <target> for <item>`).
- **Sign-off (D15).** `RunControls::providers` lets a caller register providers. The newest IR run is judged before staleness is: a budget violation fails the item even when the run is stale, and the message says so. A cell that is not loaded counts as stale.
- **Currents and series (Q-RELIABILITY-41).** `store/series.cpp` writes signed branch currents and one long-form series format for IR and EM runs; `run.json` declares them, so an old run is told apart from a damaged one. Node series are kept in memory only for a stored dynamic run whose series fit in the row limit. The values at the cursor are interpolated by the one reader.
- **Design snapshots (Q-RELIABILITY-43).** `store/design.hpp` copies what a stored run is compared with; `stale_reason()` is the one staleness rule and gives the text. The session command, the panel (copy taken on the UI thread) and the headless mode (saved layout in a `SignoffSession::open_technology` session) differ only in where the snapshot comes from.
- **Open after R4.** A command or screen for `reliability.review-author`; every CI capture (G1-NET, G1-SPICE, G2-COSIM, REL-IR-15).
- **For the spec owner.** Q-RELIABILITY-41 and -42 are approved (2026-12-31), Q-RELIABILITY-43 too (2027-01-01).
