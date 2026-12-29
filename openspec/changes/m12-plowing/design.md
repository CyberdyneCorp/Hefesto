# Design: M12 plowing (plow)

> Decisions this design depends on are listed at the end; all were approved on 2026-12-25 (`docs/decisions/m12-plowing-decision-table.md`).

## Context

`plow` is the only capability left in M12 after the scope cut of 2026-12-03 (Q-LEGACY-149). Its spec is complete at the algorithm level: canonical frame, working planes with trails, the edge queue, 24 search rules with their search geometry, real width, slivers, the jog horizon, write-back, the boundary loop, the selection plow and straightening. What was missing were decisions on ten rows it cites, several command details (help text, argument checks, messages), one write-back step (label adjustment), and Hefesto-side behaviour Magic does not have (limits, interruption, locked uses, an MCP tool, performance gates). The deltas in `specs/` add them.

Magic's plow module is about 9,000 lines of C over globals (`plowYankDef`, `plowYankTrans`, `PlowJogHorizon`, `plowBoundaryList`, `plowCurrentRule`) and the corner-stitched tile planes. Its results depend on the exact tiling of the working planes: where tiles are split, when they merge, and in which order searches visit them. Hefesto must give the same `.mag` bytes for the LEG-PL cases with `magic-compat` ON.

Hefesto already has what the engine stands on: scratch corner-stitched planes with direct stitch editing (`db::StitchEditor`, m7 design D6), the paint and erase API, label adjustment, undo grouping, the DRC re-check queue, coordinates and units, the box and selection, the session interrupt flag, the MCP registry and the plugin command-class table. The DRC style compiler already reads the four plow statements, only to repeat Magic's type-name messages.

## Goals / Non-Goals

**Goals**
- `plow`, `plow selection`, `straighten` and the straightening pass give Magic's geometry, labels, cell positions and console text for LEG-PL-01..36 with `magic-compat` ON, on Linux x86_64, Linux aarch64 and macOS arm64.
- Every decided Magic defect has one branch point, an ON test and an OFF test (D6).
- The engine is session-scoped: no globals, a pure call from a request to a result, so the console, scripts and the MCP tool share it and two sessions can plow in parallel.
- Interruptible, bounded, fuzzed, and no slower than Magic (Q-LEGACY-65).
- Every function within cognitive complexity 15, rule tables and dispatch tables instead of long switches.

**Non-Goals**
- See the proposal: no new desktop UI, no iPadOS plowing, no other `*plow` subcommands, no PDK overlays, no improvements beyond the decided rows.

## Decisions

### D1. Rounds and gates

| Round | Content | Gate to start |
|---|---|---|
| R0 | DECIDE (section 1): rows, deltas, judgement items | — (G0 passed 2026-12-25) |
| R1 | GOLDEN authoring and capture (2), SCAFFOLD (3), PTECH (4), PLANE (5) | G0 |
| R2 | ENGINE (6, 7), WRITE (8), CMD box plow, settings and boundary (9); replay of the box-plow cases | G1 (captures committed) for replay; ENGINE unit work may start at G0 |
| R3 | SEL (10), JOG (11), limits, interruption and locked uses (12), MCP and plugin class (13), FUZZ and property tests (14) | R2 merged |
| R4 | PERF (15), docs and exit (16) | R3 merged |

- **G0** (passed): every row cited by `plow`, `agent-mcp-server` "Plow tool" and `hefesto-performance` "Plow throughput" resolved; `check_milestone_readiness.py --milestone M12` reports none.
- **G1**: LEG-PL-01..36 captured three times with identical results and committed; the `Verified` lines of Q-LEGACY-50, -55, -97, -99 and -105 added. An outcome no approved branch covers goes back to the user before replay work depends on it.

M12 is lower priority than the other milestones; the rounds are scheduled by the user. Each round is one pull request with a descriptive body, the roadmap and CHANGELOG updated, and every bug fix with its regression test.

### D2. Licence boundary

Magic is under the UC Berkeley permissive notice (P-10). PTECH, PLANE, ENGINE, WRITE, SEL and JOG port the logic of `plow/` (PlowTech, PlowQueue, PlowSearch, PlowRules1-3, PlowWidth, PlowMain, PlowYank, PlowJogs); INTEGRATION adds the rows to the "Magic VLSI (ported logic)" table of `THIRD_PARTY_NOTICES.md`. Magic's tutorial cells (`doc/tutcells/tut3d.mag` … `tut3h.mag`) are golden inputs only: they are staged from the pinned checkout by a new external source `magic-doc` (D14) and never committed or shipped. No xschem, netgen or ngspice code is involved; no clean-room rule applies.

### D3. Layout of the code, workstreams and ownership

New core area `plow` (prefix `PLOW-`, `docs/diagnostics/codes/plow.md`):

| Path (`src/core/{include/hefesto,src}/plow/`) | Workstream | Content |
|---|---|---|
| `tech/` | PTECH | `PlowTechSets` (fixed, covered, drag), `PlowRules` (width and spacing bins, `maxDist`), reduction, rescale, `techshow` text |
| `plane/` | PLANE | `WorkingPlanes` (one scratch plane per paint plane plus the cell plane), loading, trails, canonical-frame transforms |
| `queue/` | PLANE | `EdgeQueue` (bins per plane and x, merge and split, leftmost and rightmost pops) |
| `rules/` | ENGINE | search primitives (shadow, outline, atomize), real width, the 24 rules as a table of `RuleEntry{lhs, rhs, fn}` |
| `engine/` | ENGINE, WRITE, SEL | `plow::run(const PlowRequest&) -> PlowResult`, edge processing, jog horizon, boundary loop, cell moves, write-back |
| `jogs/` | JOG | `plow::straighten(const StraightenRequest&) -> PlowResult` |
| `cmd/` | CMD | `plow`, `straighten`, `*plow techshow`, `PlowSettings` in the session, messages |

Changes outside `plow/`: `db/plane_stitch.{hpp,cpp}` (`split_y`, `join_x`; owner INTEGRATION with the MODEL review, as in m7), `scripts/check_core_includes.py` (plow on the stitch editor's allow-list), `drc/rules/compiler.{hpp,cpp}` and `tech/` (PTECH, J3), `db/commands_misc.cpp` (CMD replaces the `straighten` stub and narrows the `*plow` entry), `cmd/all_commands.cpp`, `plugin/perm/command_class_table.inc`, `mcp/tools/` (MCP), the desktop highlight client (CMD). Shared files are append-only and go through INTEGRATION when two workstreams touch them in one round.

### D4. Session state and the engine interface

Magic's globals become explicit values:
- `PlowSettings` in the session (`EditorState::plow`): jog horizon (default 0), straighten-after-plow flag, the boundary (edit def, edit-cell rectangle, root def, root rectangle; one at a time), and the "empty section note printed" flag of Q-LEGACY-62.
- `PlowRequest`: the edit cell, the technology's `PlowRules` and `PlowTechSets` for the current DRC style, the direction, the plow (box rectangle and layer mask, or the selection's paint rectangles and uses with δ), the settings, the `magic-compat` value, and the interrupt flag (`const std::atomic<bool>*`, as the DRC engine takes it).
- `PlowResult`: the outcome (`done`, `reduced`, `interrupted`, `refused` with a diagnostic), the final plow rectangle or distance, the changed area in edit-cell coordinates, and the edit as a list of operations (use moves, label moves, paint per plane over the changed area) that WRITE applies inside one undo group.

The engine never touches the cell: it reads a snapshot into `WorkingPlanes` and returns the result; WRITE applies it. This keeps the boundary loop ("recompute from the original layout") trivial, makes an interrupted plow change nothing by construction (Q-LEGACY-58), and lets the OFF locked-use check run before anything is written (Q-LEGACY-57).

### D5. Technology (PTECH; J3)

- The `plowing` section reader fills `PlowTechSets` from `fixed`, `covered`, `drag` lines (space removed; `Malformed line`, `Illegal keyword "%s".`), then adds every contact type to fixed.
- `StyleCompiler::plow_line` (exists) gains the rule builders of "Plowing rules derived from DRC", one per statement, producing `PlowRule{dist, mod, ltypes, oktypes, plane, flags}` with the five flags of Q-LEGACY-61. The tables are built for each DRC style as it is compiled and stored with the style, so `drc style` switches them as Magic rebuilds them. Bins are `std::vector<PlowRule>` per (l, r) kept in Magic's prepend order; reduction and `maxDist` run when the style is finished.
- `scalegrid` rescales distances with the remainder rule, through the same hook that rescales DRC distances.
- `*plow techshow [file]` prints the dump of "Plow diagnostics". The type-list printer reuses the DRC mask printer if its text is Magic's `maskToPrint`; PTECH checks this first and records the answer in the task.
- Branch point `plow::tech::touching_illegal_outline` (Q-LEGACY-101).

### D6. Compatibility branch points

Each branch point is a small function or a flag read in one place, named in the row's `Resolution:` line, with an ON and an OFF unit test tagged `[cap:plow][req:<requirement>]`:

| Row | Branch point | ON (Magic) | OFF (intended) |
|---|---|---|---|
| Q-LEGACY-97 | `plow::engine::unset_move` | unset compares as 4; find-cells and cell rules skip unset uses | unset = 0 |
| Q-LEGACY-98 | `plow::engine::box_plow_distance` | width + 1 | width |
| Q-LEGACY-99 | `plow::engine::boundary_overshoot` | `max(newx, xbot) - x` | `newx - x` |
| Q-LEGACY-100 | `plow::rules::umbra_rule_filter` | umbra applies penumbra-only rules | umbra skips them |
| Q-LEGACY-101 | `plow::tech::touching_illegal_outline` | `T(q) ∩ B` | `T(q) ∩ A` |
| Q-LEGACY-102 | `plow::rules::inside_sliver_coords` | original coordinates | trail/lead |
| Q-LEGACY-103 | `plow::engine::jog_horizon_end` | extends to a tile boundary at the horizon | only to real jogs |
| Q-LEGACY-104 | `plow::jogs::move_labels` | labels stay | plow label rule, then adjustment |
| Q-LEGACY-55 | `plow::cmd::selection_direction` | unmapped | mapped root → edit |
| Q-LEGACY-57 | `plow::engine::locked_use_check` | locked uses move | `PLOW-LOCK-001`, nothing changed |
| Q-LEGACY-60 | `plow::cmd::help_hint` | `Type ":plow help" for help.` | `Type "plow help" for help.` |
| Q-LEGACY-62 | `plow::cmd::empty_section_note` | no note | one `PLOW-TECH-002` note per session |
| Q-LEGACY-105 (conditional) | `plow::plane::magic_yank_policy` | only if a capture shows a divergence | whole cell |
| Q-LEGACY-154 (R1) | `StyleCompiler::finish`, `plow::PlowRuleTables::recompute_max_dist` | tech-file distances; maxDist times D'/N' per rescale | style factor applied; maxDist recomputed |
| Q-LEGACY-155 (R1) | `StyleCompiler::line` | every line of the section | the compiled style's rule lines |

Q-LEGACY-50, -56, -58, -59 and -61 have no branch: they are the same in both modes. The OFF results are Hefesto's own (no Magic reference); the property test of D15 runs in both modes, which is the main check that OFF keeps layouts design-rule correct.

### D7. Working planes and the edge queue (PLANE; J2, Q-LEGACY-105)

- One scratch `db::Plane` per paint plane and one for the cell plane, built from the edit cell's paint and use bounding boxes transformed into the canonical frame (`T_D` of the spec), loaded over the whole edit cell grown by H (Q-LEGACY-105). The paint copy keeps the canonical maximal-horizontal-strip decomposition the database already holds, so the tiling starts as Magic's yank does.
- Trails are the tile's client integer (`StitchEditor::set_client`); `lead(T)` is read through the TR stitch. `split_y` and `join_x` are added to the stitch editor beside the existing `split_x` and `join_y`, with the same contract (scratch planes only, handles valid until `release()`), and tested against Magic's `TiSplitY` and `TiJoinX` stitch updates.
- "Moving an edge" (spec "Working representation and final geometry") is one function over those primitives; the merge test compares type, left, right, trail and lead.
- `EdgeQueue` holds, per plane, an ordered map from x to a bin (cells: a list in prepend order; paint: a vector sorted by `ybot` with disjoint ranges); the clamp by the plow distance happens on insertion. Leftmost pop for plowing and rightmost pop for straightening, ties to the lowest plane index with the cell plane first.

### D8. Engine (ENGINE)

- Search primitives (forward and backward shadow, initial shadow, outline tracing, atomize) are free functions over `WorkingPlanes` taking a callback; each matches one requirement of the spec and its scenarios are unit tests.
- Real width ("Real width") and the per-edge rule lists (`Wreal`, `Wmin`, `S`) are computed once per edge.
- The 24 rules are a constant table of `{lhs_set, rhs_set, list_kind, fn}`; edge processing walks it in order. Each rule function stays within complexity 15; the sliver and illegal-edge rules, the largest in Magic, are split into a geometry step and a queueing step.
- The boundary check and the reduction loop live in `engine/boundary.cpp`; a reduced pass reloads the working planes from the snapshot (D4).
- Cell moves keep a per-use move (unset, or a value) in a map keyed by use id; unset handling is the branch point of Q-LEGACY-97.
- The interrupt flag is read before each popped edge; an interrupt returns `interrupted` and an empty edit.

### D9. Write-back (WRITE)

The result's edit is applied inside one undo group named after the command, in the spec's order: mark modified, move uses (OFF: refuse first if a locked use moves), move labels by the label rule, erase C' on every paint plane and repaint the working tiles, run label adjustment over C' (`db::adjust_labels`, with its verbosity rule), queue C' for DRC re-check, redraw. If straightening is on and the plow was not interrupted, the straightening pass runs inside the same undo group. A plow that changed nothing records no undo step.

### D10. Commands and settings (CMD)

- `plow` is registered in the layout client with Magic's option table and lookup (`Lookup` prefix rules, `-1` ambiguous), the direction parser with root-to-edit mapping, and the messages and checks of the MODIFIED "plow command". The window and edit-cell checks run only for the options that need them.
- `plow horizon N` parses N as a relative x distance (`cmd-coordinates-and-units`) and clamps it (Q-LEGACY-56). `plow boundary` stores the boundary and registers the highlight client on first use, in the registration order of `ui-feedback-and-highlights`; the desktop draws it dotted in windows of its root cell; headless sessions keep the state only.
- `plow selection` reads the selection through the selection API in edit-cell coordinates, derives the displacement (box lower-left to point, ties to x), maps the direction (Q-LEGACY-55 branch), clears the selection and moves the box.
- `straighten` replaces the stub in `db/commands_misc.cpp`, keeping its argument checks and adding `There is no edit cell!` and `The box is not in a window over the edit cell.`.
- `*plow` keeps its wizard entry; `techshow` is implemented, every other subcommand reports DB-CMD-008.
- On iPadOS `plow` and `straighten` fail with the desktop-only diagnostic of `hefesto-ipad-feature-scope`.
- Until their workstream lands, `plow` options answer `CORE-NOTIMPL-015` (retired at the exit).

### D11. Straightening (JOG)

`plowCleanupJogs` and its helpers become `jogs/`: the recording propagation mode of the engine (impacted edges are recorded, never queued), `processJog`, `tryJog` with the outline codes (N, NW, NE, NEN, NES), the allowed-edge test and the paint and erase of a successful jog. It reuses ENGINE's rule table with a different propagate callback, as Magic swaps `plowPropagateProcPtr`. The interrupt flag is read before each `tryJog` (Q-LEGACY-58). Labels follow the branch of Q-LEGACY-104.

### D12. Limits, non-Manhattan paint and locked uses

- Limits (Q-LEGACY-56) are checked in CMD before the engine runs: the horizon clamp, and the loaded and plowed areas against `±(2^30 - 4)`.
- Non-Manhattan paint (Q-LEGACY-50): the loader reports whether any split tile lies in the loaded area; until the `Verified` line selects replication, the engine returns `refused` with `PLOW-SPLIT-001`. If the capture selects replication, ENGINE adds the split-tile handling the capture shows, in a separate task with its own row in the round.
- Locked uses (Q-LEGACY-57): `locked_use_check` scans the result's use moves before WRITE applies anything.

### D13. MCP tool and plugin class (MCP; Q-LEGACY-64)

- `plow` joins the edit catalogue (`mcp/tools/catalogue/edit.cpp`) with the schema of "Plow tool" (`rect`, `direction` enum, `layers` up to 256 bytes, `mode` enum) and a run adapter that executes `box values <rect>` and `plow <direction> [<layers>]` or `straighten <direction>` through the session, so the result equals the script's. The tool is listed only when `plow` is registered (not on iPadOS). Golden MCP-TOOL-38 (box plow parity) and MCP-TOOL-39 (straighten mode and one undo step) are Hefesto transcripts, authored in `mcp_cases.py`.
- `plugin/perm/command_class_table.inc` gains `HEFESTO_COMMAND_CLASS("plow", "", mutate, -1)`; `*plow` stays denied by the `*` rule.

### D14. Golden-case plan (GOLDEN)

All cases run Magic 8.3.694 at fc5daa9e headless (`magic -dnull -noconsole -norc`) on scmos unless stated, authored in `tools/golden/authoring/legacy_cases.py` with the existing `probe` wrapper, and compared with `bytes` (`mag-timestamp` mask) for `.mag` files and `magic-console` for stdout and stderr. Each case saves the plowed cell with `save` and, where the box matters, prints `box values`.

| ID | Status | Content | Rows |
|---|---|---|---|
| LEG-PL-01..09, -11..25 | as planned in `CASES.md` | box plow, rules, jogs, boundary, selection, straighten, split tiles, messages, cells, loading, slivers, illegal edges, four directions | Q-LEGACY-50, -97..103, -105 |
| LEG-PL-10 | re-authored | `*plow techshow rules.txt` on scmos | Q-LEGACY-59, -61, -101 |
| LEG-PL-26 | new | subcell rotated 90° and edited in place; `plow selection right 4` | Q-LEGACY-55 |
| LEG-PL-27 | new | a locked use in the box plow's path; `plow right` | Q-LEGACY-57 |
| LEG-PL-28, -29, -30 | new | `*plow techshow` on sky130A, gf180mcuD, ihp-sg13g2 (pinned PDK sets) | Q-LEGACY-59, -61 |
| LEG-PL-31 | new | `plow`, `plow jogs 3`, `plow horizon 1 2`, `plow help extra`, `plow straighten x`, `plow horizon 2000000000`, `straighten`, `straighten bogus` | Q-LEGACY-56, -60 |
| LEG-PL-32 | new | tutorial `tut3d`: box from `findlabel "Plow here"`; `plow right metal2`, `plow right metal1`, `plow nojogs` then `plow right`, `plow jogs` then `plow up` | plow command; Box plow initial edges |
| LEG-PL-33 | new | tutorial `tut3e`/`tut3f`: the metal1 under "select me" selected and `plow selection right 22` (the distance to "point here"; `setpoint` leaves the layout window in batch mode); `plow selection down 5`; selecting the `tut3e` use in `tut3f` and plowing it right 69. Magic 8.3.694 segfaults on every plow tried that moves tut3e's polysilicon (the tutorial's full selection, poly alone, a box plow over the cell), so those stay out of the capture and a plow unit test covers Hefesto on them | Selection plow |
| LEG-PL-34 | new | tutorial `tut3g`/`tut3h`: `plow straighten`, `straighten`, and the tutorial's boundary plow (`plow boundary`, `plow up` reduced) | Straightening; Plow boundary |
| LEG-PL-35 | new | plow with straightening on, `save a`, `undo`, `save b`, `redo`, `save c` | Plow interruption and undo |
| LEG-PL-36 | new | sky130A: 20 `sky130_fd_sc_hd` cells flattened into one row, plowed left across the row; also `plow right` through `sky130_fd_sc_hd__inv_1` | Technologies without plowing types (ON); Plowing limitations |

- **External source `magic-doc`.** `goldenlib/external.py` gains `magic-doc` (`<magic>/doc/<path>` of the pinned checkout, copied into `input/`), used by LEG-PL-32..34; documented in the module docstring with the other sources.
- **Large dumps.** If a `techshow` file of LEG-PL-28..30 exceeds 1 MiB, it is stored as its SHA-256 with the raw file kept in the capture artifact, as Q-TAPEOUT-300 does for large streams.
- **Decided deviations.** LEG-PL-31's huge horizon (Q-LEGACY-56) and LEG-PL-08 if Q-LEGACY-50 resolves to refusal go to `deviations.toml` with their rows; the LEG-PL block is generated by the authoring script.
- **Modes.** Golden replay runs with `magic-compat` ON (`--magic`). OFF behaviour is covered by the unit tests of D6 and the property test of D15.
- **Verify rows.** Task 2.6 reads LEG-PL-08, -19, -20, -21, -26 and writes the `Verified` lines with the run id.

### D15. Unit, property and fuzz tests (FUZZ, PROP)

- Unit tests per requirement and scenario, tagged `[cap:plow][req:<heading>]`, both modes where a branch point applies.
- Property test (Magic's `PlowRandom` invariant): random Manhattan layouts on a test technology with only `width`, `spacing` and `edge` rules that are DRC-clean, random box plows in four directions; after each plow the layout SHALL stay DRC-clean and its extracted connectivity (net partition of the edit cell, `extract` without parasitics) SHALL be unchanged; run in both modes with a fixed seed list in CI and a longer sweep nightly. A counterexample in ON that Magic shares (checked by running the seed in the capture image on demand) is recorded as a Magic limitation, not a Hefesto bug.
- Determinism: the same plow on the three platforms gives byte-identical `.mag` output (part of the golden replay legs).
- Fuzz targets (`tests/fuzz/`, registered with the nightly sharding): `fuzz_plow_tech` (a `plowing` section and plow DRC statements), `fuzz_plow_engine` (small random layouts and plows with limits on size), `fuzz_plow_command` (`plow`, `straighten`, `*plow techshow` argument strings). Each runs 10 minutes without a finding at the exit.

### D16. Performance (PERF; Q-LEGACY-65)

`bench/plow/` builds the three workloads of "Plow throughput" (`chain`, `tut3d`, `row`); `perf.yml` gains `plow-bench`, running Hefesto and Magic under callgrind on the x86_64 runner with the subtraction method of `route-bench`, and records the baseline in `bench/plow/baseline.json`. Known costs: the boundary loop recomputes whole plows (bounded by the box width), and whole-cell loading costs a copy of the edit cell per plow; if `row` misses the gate on loading, PLANE loads lazily but geometrically complete (the loaded area grown as Magic grows it, never hiding material), which Q-LEGACY-105 already allows.

### D17. Changes to earlier code and close-out of deferrals

- UI-G-005: `plow` is registered, so the `help` listing matches Magic; the deferral is removed from `deviations.toml`.
- `straighten`: the stub's `DB-CMD-008` path is removed; `cmd-misc-edit` "Straighten command surface" is now met as written.
- `*plow`: stays in the wizard list; `techshow` implemented.
- `drc-engine`'s list of paint-changing operations already names plowing; WRITE uses the existing re-check queue.

### D18. Exit list

| Criterion | Measured by |
|---|---|
| LEG-PL-01..36 replay on Linux x86_64, Linux aarch64 and macOS arm64 (decided deviations only) | CI golden replay |
| Every exact and behavioral requirement of `plow`, and "Plow tool", covered | `scripts/check_requirement_coverage.py --capability plow`, `--capability agent-mcp-server` |
| Each branch point of D6 has an ON and an OFF test | the tags; a list in the exit table |
| Property test green in both modes; fuzz targets 10 minutes each without a finding | CI, `fuzz-nightly.yml` |
| `plow-bench` gates met | `perf.yml` |
| UI-G-005's deferral removed; no `CORE-NOTIMPL-015` path left, the row retired | `deviations.toml`, `git grep` |
| `docs/guides/plowing.md`, `docs/diagnostics/codes/plow.md`, roadmap, CHANGELOG, README updated; `openspec validate --all --strict` | review; CI |

## Area contracts

### PTECH: `hefesto/plow/tech/`
`PlowTechSets read_plowing_section(...)`, `PlowRules` built by the DRC style compiler, `void rescale(PlowRules&, int n, int d)`, `std::string techshow_text(const PlowRules&, const tech::Technology&)`. No dependency on `plane/` or `engine/`.

### PLANE: `hefesto/plow/plane/`, `hefesto/plow/queue/`
`WorkingPlanes load(const db::CellDef&, Direction, const Rect& area, const PlowRules&)`, trail and lead access, `move_edge(...)`, transforms; `EdgeQueue` with `add`, `pop_leftmost`, `pop_rightmost`. Uses `db/plane_stitch.hpp` only on its own scratch planes.

### ENGINE: `hefesto/plow/rules/`, `hefesto/plow/engine/`
`PlowResult run(const PlowRequest&)`; rule table and primitives internal. No access to the session or the cell beyond the snapshot.

### WRITE: `hefesto/plow/engine/apply.*`
`CommandResult apply(Session&, const PlowResult&)`: the undo group, uses, labels, paint, adjustment, DRC queue, redraw.

### JOG: `hefesto/plow/jogs/`
`PlowResult straighten(const StraightenRequest&)`, sharing ENGINE's rules.

### CMD: `hefesto/plow/cmd/`
Command registration, `PlowSettings`, parsing, messages, the highlight client, `*plow techshow`.

## Risks / Trade-offs

- **Tiling fidelity.** Results depend on Magic's exact splits and merges; a small difference in `split_y`/`join_x` or in search order changes jogs. Mitigation: port the primitives line by line with their own tests, replay every LEG-PL case early (R2), and keep the four-direction case (LEG-PL-25).
- **OFF branches without a reference.** Ten OFF behaviours have no Magic output to compare with. Mitigation: one small function each, ON/OFF unit tests, and the property test in OFF mode.
- **Conditional rows.** Q-LEGACY-50 could select replication of split-tile handling, a larger task than refusal. Mitigation: refusal ships first; replication, if selected, is its own task in R3 and can move to a later round without blocking the exit of the Manhattan engine (the row then stays refused, recorded in the exit table).
- **PDK plowing quality.** With empty `plowing` sections and only width/spacing/edge rules, plowing PDK layouts may create other violations; this is Magic's behaviour, documented in the guide and shown by the DRC re-run and the OFF note.
- **Performance of whole-cell loading.** D16's fallback keeps results identical.

## Migration Plan

No data migration: plowing writes ordinary `.mag` content. Existing scripts that called `straighten` and got DB-CMD-008 now get results. The `plow` command appears in `help`, in Tcl `info commands` and in the plugin class table.

## Open Questions

None for the plan: every row and judgement item is approved. Left to the golden capture (not to people): the `Verified` outcomes of Q-LEGACY-50, -55, -97, -99 and -105. No item needs an outside person, legal review or hardware that is not present; all gates run on CI runners.

## As landed (R1)

Round 1 (2026-12-27, branch `m12-plowing-round1`) landed G0 and the R1 groups below. Where it differs from the plan above, the plan is kept and the difference is stated here.

- **G0.** The deltas were synced into `openspec/specs/` (plow: 4 added, 15 modified; agent-mcp-server and hefesto-performance: 1 added each) by archiving a scratch copy, `skip_specs: true` set and the delta folder removed. Every `(Magic ref: …)` trace of `plow` was read against fc5daa9e; 8 were corrected, and the list is in the decision table.
- **Code layout (D3).** `src/core/{include/hefesto,src}/plow/` with `tech/`, `plane/`, `queue/`, `cmd/` populated and `rules/`, `engine/`, `jogs/` as empty `sources.cmake` modules; codes in three fragments (`plow/tech`, `plow/cmd`, `plow/engine`/`codes.inc`), `CORE-NOTIMPL-015` in `diag/codes.cpp`, `plow::not_implemented`. `plow` joins `HEFESTO_CORE_AREAS`, the unit-test areas and `scripts/check_core_includes.py`'s stitch allow-list (and its CMake copy).
- **Session state (D4).** `plow::PlowSettings` (`hefesto/plow/settings.hpp`: horizon, straighten flag, boundary, the Q-LEGACY-62 note flag) is `EditorState::plow`; `plow::kInfinity` is `2^30 - 4`.
- **Technology (D5, J3).** The `plowing` section is read by `tech/plowing_section.cpp` while the technology loads (as `router` is), so its messages keep their file order; the sets are `tech::PlowTypes` in `Technology` (`plow_types()`), not a `PlowTechSets` in `plow/tech`. A technology without the section keeps all sets empty and no contact fixed, as Magic never calls PlowTechFinal for an absent optional section. The rule builders are `drc/rules/keywords_plow.cpp` (members of `StyleCompiler`, as J3 says); the tables are `plow::PlowRuleTables` (`hefesto/plow/tech/rules.hpp`), frozen on the `drc::RuleSet` of each style (`RuleSet::plow_rules()`), and rescaled in `drc/rules/style.cpp` with the DRC rules (`rescaled_plow`: Magic's two `DRCPlowScale` calls). Magic builds the tables from every line of the section and never applies the style's `scalefactor` to them, and its maxDist drifts on each rescale: two new compat rows, Q-LEGACY-154 and -155, approved 2026-12-27; the spec's "Plowing rules derived from DRC" says both modes. The D6 branch point of Q-LEGACY-101 is `plow::touching_illegal_outline` (in `plow/tech/rules.hpp`; a nested `plow::tech` namespace would hide `hefesto::tech`).
- **techshow (D10).** `plow::techshow_text` writes plowTechShow's text; the type lists use Magic's own printer, because plowTechPrintRule calls `maskToPrint` of `drc/DRCprint.c`, which Hefesto already had (`drc::mask_to_print`, now public). The `*plow techshow [file]` command is not wired yet: `*plow` is still the unavailable wizard entry of `db/commands_misc.cpp` until CMD narrows it (task 9.3). PlowTest reads the box before its subcommand, so the techshow cases set a box first.
- **Working planes (D7, J2).** `plow::WorkingPlanes` (`plow/plane/`) loads the edit cell's whole bounding box, joined with an area the caller needs and grown by H, into one scratch `db::Plane` per paint plane through `to_canonical(direction)` (plowSetTrans), with the paint as the bare plane paint so the strips are the database's; uses are kept as canonical boxes with their index, id and lock flag (the cell plane); split tiles set `has_split_tiles()` and are not loaded (the engine refuses, Q-LEGACY-50). Trails are client slots (unset = left); `move_edge` is plowMoveEdge with plowSplitY, plowMergeTop and plowMergeBottom on `db::StitchEditor`. Magic's plow uses TiSplitY and TiJoinY1 only; `join_x` was added as planned and is tested but has no caller yet.
- **Edge queue (D7).** `plow::EdgeQueue` (`plow/queue/`) keeps a `std::list` per (plane, x) in a `std::map`, so a bin index can never leave its array (Magic indexes from the cell bbox without a check); the clamp is computed in 64 bits. The paint insertion is plowQueueAdd step by step (`PaintInsert`).
- **Command (D10).** `plow` is registered in the layout client with cmdPlowOption and Lookup(); `plow help` and the missing, ambiguous and invalid option errors are Magic's (`PLOW-CMD-001`/`-002`); every other option and every direction answers `CORE-NOTIMPL-015`. The plugin class row `plow` is `mutate`.
- **Golden (D14).** LEG-PL-01..36 are written by a separate driver, `tools/golden/authoring/plow_cases.py`, beside `legacy_cases.py` (whose tests and deviation block are the M10 maze-router set); `--deviations` writes the LEG-PL block of `deviations.toml` (every case `deferred = "M12"`, LEG-PL-31 with Q-LEGACY-56). `goldenlib/external.py` gains `magic-doc`; `scripts/fetch_pdk.py magic-ref` now checks out `doc/tutcells` too (its cache key changes once). The capture itself (task 2.3) runs in CI.
- **Complexity.** Every new or changed function is at cognitive complexity 14 or below (clang-tidy `readability-function-cognitive-complexity`, threshold 15).

## As landed (R2)

Round 2 (2026-12-29, branch `m12-plowing-round2`) landed ENGINE 6.1-6.3 and 7.1-7.3 and ran the LEG-PL capture (GOLDEN 2.3-2.6). Differences from the plan:

- **Tile access.** `plow::PlaneTiles` (`hefesto/plow/plane/tiles.hpp`) is the corner-stitch access of one working plane (stitches, original coordinates, exact type, trail and lead, plowSplitY and the merges); `WorkingPlanes::move_edge` and every search use it. A walk that would step past a boundary tile stops instead of reading beyond the plane (both modes).
- **Search primitives (D8).** Free functions in `hefesto/plow/rules/search.hpp` taking a visitor (`plow::EdgeVisitor`, `plow::OutlineVisitor`; true stops). The shadow searches walk Magic's recursion (plowShadowRHS, plowShadowLHS) as an explicit stack in the same order, so a long run of transparent tiles cannot exhaust the call stack. Each outline trace owns its tile stack (Magic shares one with a marker per nested trace) and ends after one whole revolution: Magic's trace would go round forever there, but every rule's visitor stops within one revolution (a closed outline has a segment of every heading), so no result changes.
- **Real width.** `plow::real_width_rules` keeps Magic's MAXRULES cap (100 rules) in both modes (Q-LEGACY-156, raised and approved 2026-12-29). Magic's yank-more-and-retry never applies: the working planes hold the whole cell grown by H (Q-LEGACY-105).
- **Arithmetic.** Rule distances and search coordinates are added in 64 bits and clamped to the plane, so a crafted layout spanning the plane cannot overflow (Magic's ints would); inside the input limits of Q-LEGACY-56 the results are Magic's.
- **Rules (D8).** The table is `std::vector<plow::RuleEntry>` built by `plow::search_rule_table` (PlowAfterTech) with Magic's 23 search rules and lists (none, real width, W, S, "no spacing"); rule 24 joins it with 7.4. `plow::RuleContext` carries the working planes, the rule tables, the `plowing` sets, the technology (contact planes), the DRC style (illegal pairs, H), the magic-compat value and `propagate` (plowPropagateProcPtr: the queue while plowing, the jog recorder in JOG). The branch points of Q-LEGACY-100 and -102 are `plow::umbra_rule_filter` and `plow::inside_sliver_coords` (in `plow`, not a nested `plow::rules` namespace, as R1 did for -101).
- **Spec erratum.** The scenario "Contact couples planes" names rules 19 and 23; a contact on the LHS is rule 22. Q-LEGACY-157 (approved 2026-12-29) leaves the text to the spec owner; the test runs rules 19 and 22.
- **Not started: 7.4-7.7.** They build `plow::run` (initial edges, edge processing with the jog horizon, cell moves, the boundary loop), which the LEG-PL replays check only with the write-back (8.1); they are left to round 3 with 8.1. One point for 7.6 to check against LEG-PL-11 and -12: Magic's plowPropagateRect searches the cell plane for the plow's initial cell edges whatever the layer list (PlowMain.c:748-750), while "Box plow initial edges" says the uses move only when `subcell` is among the layers.
- **Capture (D14).** LEG-PL-01..36 captured by golden-capture runs 52512354879, 52512372696 and 52512390658, identical under the masks. The techshow dumps exceed 1 MiB (4.5-66 MB), so LEG-PL-10 and -28..30 compare `derived:digest:rules.txt` (`rules.digest`) and the raw files stay in the artifacts. Magic segfaults on LEG-PL-08 (split tile, exit 139): Q-LEGACY-50 takes its refusal branch and LEG-PL-08 is a decided deviation. LEG-PL-26 left the edit cell unchanged, so Q-LEGACY-55 stays unconfirmed until the case is re-authored with 10.1; G1 is therefore not complete (2.6 open).
- **Complexity.** Every new function is at cognitive complexity 12 or below (clang-tidy `readability-function-cognitive-complexity`).

## Decisions this design depends on

- Q-LEGACY-50, -55, -56, -57, -58, -59, -60, -61, -62, -63, -64, -65, -97, -98, -99, -100, -101, -102, -103, -104, -105 (`docs/decisions/open-questions/LEGACY.md`), approved 2026-12-25; Q-LEGACY-154 and -155, raised by round 1, approved 2026-12-27.
- Judgement items J1–J3 (`docs/decisions/m12-plowing-decision-table.md`), approved 2026-12-25.
- Q-LEGACY-149 (M12 scope cut), P-10 (licences), P-13 (iPadOS scope), X-2 (magic-compat), Q-AGENT-15, -16, -18 (MCP arguments, parity, undo steps), Q-PLUGIN-18 (command classes).
