# Tasks

How this plan runs:
- **Section 1 came first.** Every decision it cites was approved on 2026-12-25 (`docs/decisions/m12-plowing-decision-table.md`), and the tasks below follow the approved options. G0 passed on 2026-12-25.
- Gates and rounds follow design D1: G0 (section 1), G1 (the LEG-PL captures, section 2). Each section names its round, its gate and the tasks it waits for (`after …`).
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them; shared-file needs go to INTEGRATION as open items.
- Unit tests carry `[cap:<capability>][req:<exact requirement heading>]`. Every branch point of design D6 gets one test per `magic-compat` mode.
- Every function stays at cognitive complexity 15 or below, measured with the cognitive-complexity skill; irreducible functions are flagged in the pull request.
- Unimplemented paths return `CORE-NOTIMPL-015` until their workstream lands. No such path remains at exit.
- Golden expected outputs are captured in CI only, from Magic 8.3.694 at fc5daa9e.
- **Round 1 (2026-12-27):** G0 is complete (1.2, 1.3); GOLDEN 2.1, 2.2, SCAFFOLD 3.2, PTECH 4.1-4.3 and PLANE 5.1-5.4 are ticked; 2.3-2.6 wait for the CI capture, 3.1 for the Linux legs and 4.4 for the `*plow` command and G1. Q-LEGACY-153 and -154 were raised and approved (design "As landed (R1)").

## 1. DECIDE: decisions (R0; gate G0)

- [x] 1.1 (INTEGRATION) Record the decisions: `Status:`/`Resolution:` lines on Q-LEGACY-50 and -97..105 and on the eleven rows this plan raises (Q-LEGACY-55..65); conditional resolutions for the verify rows Q-LEGACY-50, -55, -97, -99 and -105; judgement items J1–J3 in the decision table; spec deltas for every amended requirement. Verify with `check_milestone_readiness.py --milestone M12` (no `plow` entry) and `openspec validate --all --strict`. **As landed (2026-12-25):** 21 entries carry `Status: approved 2026-12-25` (user's standing rule of 2026-12-02) and a `Resolution:` line; Q-LEGACY-56 is also pre-approved as an input limit; the ten earlier entries carry a `Plan recommendation (m12-plowing, 2026-12-25)` line; for six of them (Q-LEGACY-98, -100..104) J1 changed the recommendation to compat, and Q-LEGACY-97 and -99, which asked for a capture first, became compat rules confirmed by the capture.
- [x] 1.2 (DECIDE, R1 start) Sync this change's `specs/` deltas into `openspec/specs/` (`plow`, `agent-mcp-server`, `hefesto-performance`) by running the archive on a scratch copy, then set `skip_specs: true` and remove the delta folder (openspec 1.13 fails `--strict` with both), as M9 and M10 did. Verify `openspec validate --all --strict`, a dry-run `openspec archive m12-plowing` that reports no spec change, and `python3 scripts/gen_specs_index.py`. **As landed (2026-12-27):** archived on a scratch copy (plow 4 added, 15 modified; agent-mcp-server and hefesto-performance 1 added each), copied back, `skip_specs: true`, delta folder removed; `openspec validate --all --strict` passes, a second dry-run archive changes no spec, `gen_specs_index.py` regenerated the index.
- [x] 1.3 (DECIDE, with 1.2) Check every `(Magic ref: …)` trace of `plow` against fc5daa9e (read only) and correct moved line numbers, in the living spec. Verify with the list of traces checked, added to the decision table. **As landed (2026-12-27):** all 30 traces read at fc5daa9e; 8 corrected in the living spec (shadow/atomize, initial shadow, outline macros, incremental loading, the pop loop of edge processing, the cover procs, PlowYank.c's end at 565); the list is the decision table's "Magic reference traces checked" section.

## 2. GOLDEN: authoring and capture (R1; gate G1)

- [x] 2.1 External source `magic-doc` in `tools/golden/goldenlib/external.py` (`<magic>/doc/<path>` of the pinned checkout, copied into `input/`), with its docstring entry and a unit test in `tools/golden/tests/`. Verify the test and a dry capture of one tutorial case that stages `tut3d.mag`. **As landed (2026-12-27):** `magic-doc` resolves `<magic>/doc/<path>` and stages into `input/`; `tools/golden/tests/test_external.py::test_magic_doc_input_staged_into_input`; a dry staging of LEG-PL-32 (`capture.py --check`, then `external.stage`) copied `tut3d.mag` four times. The capture workflow's Magic checkout gains `doc/tutcells` (`scripts/fetch_pdk.py` MAGIC_PATHS; cache key `...-doc_tutcells`).
- [x] 2.2 Author LEG-PL-01..36 in `tools/golden/authoring/legacy_cases.py` (design D14): LEG-PL-10 re-authored around `*plow techshow`; LEG-PL-26..36 new; scmos, and sky130A/gf180mcuD/ihp-sg13g2 through the pinned PDK sets for LEG-PL-28..30 and -36; `.mag` outputs with the `mag-timestamp` mask, stdout and stderr with `magic-console`. The rows of `tests/golden/LEGACY/CASES.md` were written by the plan; add the "Authoring status" line for LEG-PL. Verify that the script regenerates the case directories with no diff (a test in `tools/golden/tests/`). **As landed (2026-12-27):** written by `tools/golden/authoring/plow_cases.py` (a driver beside `legacy_cases.py`, design "As landed (R1)"); `tools/golden/tests/test_plow_cases.py` regenerates every case directory with no diff and checks the rows, requirements, technologies, tutorial inputs and the deviation block; the "Authoring status" line of `CASES.md` added. The techshow cases set a box first (PlowTest reads it before the subcommand).
- [ ] 2.3 (after 2.1, 2.2) Capture LEG-PL-01..36 in `golden-capture.yml` three times with identical results; commit `expected/`. A `techshow` file over 1 MiB is stored as its SHA-256 with the raw file in the artifact (Q-TAPEOUT-300's method). Verify every expected file is present and the three runs match. **Round note (2026-12-27):** open — the cases are authored and the capture runs in CI (`python3 tools/golden/authoring/plow_cases.py --dispatch`); nothing captured yet.
- [ ] 2.4 (after 2.3) Generate the LEG-PL block of `tests/golden/deviations.toml` from the authoring script: every case `deferred = "M12"` until its workstream replays it; the decided deviations of LEG-PL-31 (Q-LEGACY-56, the huge horizon) with their rows. Verify the deviations check script. **Round note (2026-12-27):** the LEG-PL block of `deviations.toml` is generated already (`plow_cases.py --deviations`: all 36 `deferred = "M12"`, LEG-PL-31 with Q-LEGACY-56) so the uncaptured cases are accounted for; open until 2.3 captures them and the deviations check runs on the captured cases.
- [ ] 2.5 (after 2.3) Record in the decision table which LEG-PL captures exited non-zero or printed Magic errors, with run ids; a crash is reported to the user with the fix-in-both-modes rule (always-fixed class). **Round note (2026-12-27):** open (after 2.3).
- [ ] 2.6 (after 2.3) Read LEG-PL-08, -19, -20, -21 (and every capture, for -105) and -26, and add the `Verified` lines of Q-LEGACY-50, -99, -97, -105 and -55 to `LEGACY.md` with the run ids, naming the branch each outcome selected. An outcome no approved branch covers goes back to the user before G1. Verify `check_milestone_readiness.py --milestone M12` still passes and the decision table's "Verify rows" paragraph is updated. **Round note (2026-12-27):** open (after 2.3).

## 3. SCAFFOLD (R1; after G0)

- [ ] 3.1 The `plow` area skeleton of design D3 (`plow/{tech,plane,queue,rules,engine,jogs,cmd}` with `sources.cmake` and `codes.inc`), the area row in `diag/codes.cpp`, `docs/diagnostics/codes/plow.md` (`PLOW-CMD-*`, `PLOW-LIMIT-001`, `PLOW-LOCK-001`, `PLOW-SPLIT-001`, `PLOW-TECH-001`, `PLOW-TECH-002`), the `CORE-NOTIMPL-015` row in `docs/diagnostics/codes.md`. Verify the build on the CI platforms, `check_core_includes.py` and the codes docs check. **Round note (2026-12-27):** the skeleton, the three code fragments, the area row, `docs/diagnostics/codes/plow.md` and the `CORE-NOTIMPL-015` row are in; on macOS arm64 the build, `check_core_includes.py` and the codes docs check (`hefesto_core_tests` "each area's code table matches its document") pass. Open: the build on the Linux legs, which this round's CI runs.
- [x] 3.2 `plow` registered in the layout client (every option answering `CORE-NOTIMPL-015`, help text and option lookup already Magic's); `PlowSettings` in `EditorState`; the plugin class row `HEFESTO_COMMAND_CLASS("plow", "", mutate, -1)`. Verify the command enumeration test of `tests/unit/plugin/perm/command_class_test.cpp`, `info commands plow`, and UI-G-005's replay with the `plow` line present (the deferral stays until 16.4). **As landed (2026-12-27):** `plow` in the layout client (`plow/cmd/plow_command.cpp`: Magic's option table and Lookup(), `plow help`, the missing/ambiguous/invalid errors; every other option and direction answers `CORE-NOTIMPL-015`), `EditorState::plow`, the class row; the command enumeration test passes, `info commands plow` prints `plow` in hefesto-cli, and UI-G-005 replays with the `plow` line. Because it now matches every output, `replay.py` fails a case that keeps a deferral, so UI-G-005's M12 deferral was removed in this round rather than at 16.3.

## 4. PTECH: technology and rule tables (R1; after 3)

- [x] 4.1 The `plowing` section reader (`PlowTechSets`; contacts added to fixed; `Malformed line`, `Illegal keyword "%s".`). Verify the "plowing technology section" scenario and the scmos sets as unit tests; sky130A, gf180mcuD and ihp-sg13g2 load with no new message. **As landed (2026-12-27):** `tech/plowing_section.cpp` (`tech::PlowTypes`, `Technology::plow_types()`), read while the technology loads; `tests/unit/plow/tech_section_test.cpp`: "Contacts are fixed" (both modes), the messages (`PLOW-TECH-001`, never a failed load), no section, the scmos sets, and sky130A, gf180mcuD and ihp-sg13g2 loading with no plowing message (empty sections, only contacts fixed).
- [x] 4.2 The rule builders for `width`, `spacing` (`touching_ok`, `touching_illegal` with the Q-LEGACY-101 branch) and `edge`/`edge4way` (penumbra-only, edge-back, origin flags, Q-LEGACY-61) in `StyleCompiler::plow_line`, kept per DRC style (J3). Verify the "Plowing rules derived from DRC" scenarios, both modes for `touching_illegal`. **As landed (2026-12-27):** `drc/rules/keywords_plow.cpp`, tables on each `drc::RuleSet`; `tests/unit/plow/rules_test.cpp`: "Width rule bin", "Duplicate rules collapse", "Edge rule kept beside an equal spacing rule", touching_illegal in both modes (Q-LEGACY-101), edge4way's edge-back rules. Two new compat rows: Q-LEGACY-154 (lines of other styles) and -153 (below).
- [x] 4.3 Bin reduction (all five flags in the equality test) and `maxDist`; rescaling with remainder tracking on `scalegrid`. Verify "Duplicate rules collapse", "Edge rule kept beside an equal spacing rule", and a scale-up-then-down round trip test. **As landed (2026-12-27):** reduction with all five flags, maxDist, `scale_up`/`scale_down` with the one-byte remainder, `DRCTechScale`'s two plow passes in `drc/rules/style.cpp`; tests: the two scenarios above, a remainder round trip, `scalegrid 1 2` and back in both modes, the style `scalefactor` by mode (Q-LEGACY-153: Magic never scales plow distances by it and its maxDist drifts on a rescale).
- [ ] 4.4 `*plow techshow [file]` (design D10), with the type-list printer checked against Magic's `maskToPrint` first (record which printer is used). Verify LEG-PL-10 and LEG-PL-28..30 replay byte for byte (after G1). **Round note (2026-12-27):** `plow::techshow_text` is in place, and the printer question is answered: plowTechPrintRule calls Magic's own `maskToPrint` (drc/DRCprint.c), so the type lists use `drc::mask_to_print` (made public). Open: the `*plow techshow [file]` command (the `*plow` wizard entry is narrowed by CMD, task 9.3) and the byte-for-byte replay of LEG-PL-10 and -28..30 after G1.

## 5. PLANE: working planes and the edge queue (R1; after 3)

- [x] 5.1 (INTEGRATION with the MODEL review) `StitchEditor::split_y` and `join_x` in `db/plane_stitch.{hpp,cpp}`, with the scratch-plane contract; `plow` added to the header's allow-list in `scripts/check_core_includes.py`. Verify stitch-level unit tests modelled on Magic's `TiSplitY`/`TiJoinX` (every stitch of both tiles and their neighbours) and `check_core_includes.py`. **As landed (2026-12-27):** `StitchEditor::split_y` and `join_x` (TiSplitY, TiJoinX; split tiles refused); `tests/unit/db/plane_stitch_test.cpp` checks every stitch of both tiles and of their four neighbours; `plow` is on the allow-list of `check_core_includes.py` and its CMake copy. Magic's plow itself uses TiSplitY and TiJoinY1 only, so `join_x` has no caller yet.
- [x] 5.2 `WorkingPlanes`: canonical-frame transforms for the four directions, whole-cell loading grown by H (Q-LEGACY-105), the cell plane of use bounding boxes, the split-tile report for Q-LEGACY-50. Verify transform round trips and that a loaded plane equals the cell's paint in the frame. **As landed (2026-12-27):** `plow::WorkingPlanes` (`plow/plane/`): `to_canonical`/`from_canonical`, the whole cell joined with the needed area and grown by H, uses as canonical boxes, `has_split_tiles()`; `tests/unit/plow/working_planes_test.cpp`: transform round trips in four directions and the loaded plane equal to the cell's paint in each frame.
- [x] 5.3 Trails as client data, `lead` through TR, and "moving an edge" with its splits and merges. Verify "Moving edges stretch and shift a tile" and merge tests. **As landed (2026-12-27):** trails in the client slot, `lead` through TR, `move_edge` = plowMoveEdge; tests: "Moving edges stretch and shift a tile", a half-edge move that splits and a second that merges back, an edge already far enough.
- [x] 5.4 `EdgeQueue`: bins per (plane, x), the clamp, cell edges by use, paint edges split by maximum and merged, leftmost and rightmost pops with the plane tie rule. Verify "Overlapping queued edges split by maximum" and "Already moved edge skipped". **As landed (2026-12-27):** `plow::EdgeQueue` (`plow/queue/`); `tests/unit/plow/edge_queue_test.cpp`: "Overlapping queued edges split by maximum", "Already moved edge skipped" at the queue (one edge to 20; skipping a popped edge whose tiles already moved is edge processing, 7.5), the clamp, merges, three-way splits, types kept apart, cell edges per use, and the leftmost/rightmost pops with the plane tie rule.

## 6. ENGINE: search primitives (R2; after 5)

- [ ] 6.1 Forward, backward and initial shadow searches and atomize. Verify "Shadow stops at the first opaque edge" and the requirement's other cases.
- [ ] 6.2 Outline tracing. Verify "Turn west at the top of a wire" and direction cases for each of the four headings.
- [ ] 6.3 Real width. Verify "Wide wire keeps its width" and the retry when the width search meets the loaded boundary.

## 7. ENGINE: rules and edge processing (R2; after 6)

- [ ] 7.1 The rule table and rules 1–9 (clear umbra, umbra and penumbra width and spacing, fixed-RHS penumbra) with the Q-LEGACY-100 branch. Verify "Spacing preserved, not increased", "Clear umbra pushes what is swept on the same plane", "Diagonal neighbour inside the top penumbra", "Material above the LHS of a moving fixed type", "Penumbra-only rule in the umbra by mode".
- [ ] 7.2 Sliver rules 10–13 and the inside sliver rule 14 with the Q-LEGACY-102 branch. Verify "No sliver when the outline goes straight up", "Tall initial edge is exempt", "Moved tile seen only with magic-compat OFF"; LEG-PL-13 and -22 after G1.
- [ ] 7.3 Rules 15–23 (illegal edges, covering, fixed, drag stubs, contacts). Verify "Legal neighbour is ignored", "Covered gate drags its poly", "Drag stub", "Contact couples planes"; LEG-PL-15, -16, -23 after G1.
- [ ] 7.4 Cell rules (rule 24, the cell rule) and cell-edge processing with the Q-LEGACY-97 branch. Verify "Cell pushed by the plow", "Small first cell move by mode", "Paint pushes an unmoved cell only with magic-compat OFF"; LEG-PL-20 after G1.
- [ ] 7.5 Edge processing and the jog horizon with the Q-LEGACY-103 branch. Verify "Edge with no remaining work", "Whole wire moves with a large horizon", "Default horizon inserts a jog", "Horizon on a tile boundary by mode"; LEG-PL-04 and -14 after G1.
- [ ] 7.6 Box plow initial edges (layer mask, subcell drag and push) with the Q-LEGACY-98 branch, and `plow::run` for box plows. Verify "Plow right across a wire", "Plow distance by mode"; LEG-PL-01, -02, -11, -12 after G1.
- [ ] 7.7 The boundary check and the reduction loop with the Q-LEGACY-99 branch. Verify "Plow reduced by boundary", "Edge left of the boundary by mode"; LEG-PL-05, -18, -19 after G1.

## 8. WRITE: write-back and undo (R2; after 7.6)

- [ ] 8.1 `apply`: one undo group, use moves, label rule, erase and repaint over C', label adjustment, DRC re-check, redraw; no step when nothing changed. Verify "Label on a moved wire", "Label left on space is re-attached", "Undo restores the layout"; LEG-PL-17 and -35 after G1.
- [ ] 8.2 Replay every box-plow case (LEG-PL-01..05, -11..16, -18..23, -25, -27 ON part, -32, -36) and drop their deferrals. Verify the golden replay on the three platforms.

## 9. CMD: commands and settings (R2; after 8.1)

- [ ] 9.1 `plow` options and messages of the MODIFIED "plow command": help text, lookup, argument-count rules, window checks only where needed, the error lines, the Q-LEGACY-60 branch, `horizon` parsing in units. Verify every scenario of "plow command" and LEG-PL-09 and -31.
- [ ] 9.2 `plow boundary`/`noboundary` state per edit cell, the highlight client registered on first use, the dotted boundary in desktop windows of its root cell, the box moved after a reduction. Verify a highlight-order unit test, a desktop capture test of the boundary, and LEG-PL-05, -18, -19.
- [ ] 9.3 `straighten` replaces the stub (`There is no edit cell!`, `The box is not in a window over the edit cell.`); `*plow` narrowed to `techshow` plus DB-CMD-008 for the rest. Verify "Straighten command surface" (cmd-misc-edit) and "Diagnostics have no compatibility obligation".
- [ ] 9.4 iPadOS: `plow` and `straighten` fail with the desktop-only diagnostic of `hefesto-ipad-feature-scope`. Verify the iPad-scope unit test with the platform set to iPadOS.
- [ ] 9.5 The `PLOW-TECH-002` note with `magic-compat` OFF (Q-LEGACY-62), once per session. Verify "Note on a PDK with an empty plowing section" in both modes.

## 10. SEL: selection plow (R3; after 8, 9.1)

- [ ] 10.1 `plow selection` with direction and amount, the box-to-point form, the Q-LEGACY-55 branch, the error texts, the box move and selection clear, the boundary reduction message. Verify "Default distance", "Selection plow in a rotated edit cell" (both modes), LEG-PL-06, -26 and -33 after G1.

## 11. JOG: straightening (R3; after 7)

- [ ] 11.1 The recording propagation mode and `processJog`/`tryJog` with the outline codes and the allowed-edge test. Verify "Straighten a single jog" and unit cases for each rejection branch.
- [ ] 11.2 `straighten` and the straightening pass after a plow (same undo group), with the Q-LEGACY-104 label branch. Verify "Label on a straightened segment by mode"; LEG-PL-07, -24 and -34 after G1.

## 12. Limits, interruption, locked uses, split tiles (R3; after 7, 9)

- [ ] 12.1 Input limits (Q-LEGACY-56): the horizon clamp and the area checks with `PLOW-LIMIT-001`. Verify "Huge horizon clamped", "Selection distance beyond the plane", and an UBSan run of the limit tests.
- [ ] 12.2 Interruption (Q-LEGACY-58): the flag polled per edge and per jog attempt; interrupted commands change nothing; a pass interrupted after its plow keeps the plow. Verify "Interrupted plow changes nothing" and the pass case with a test interrupt hook.
- [ ] 12.3 Locked uses (Q-LEGACY-57). Verify "Locked use moved with magic-compat ON" (and LEG-PL-27), "Locked use refused with magic-compat OFF".
- [ ] 12.4 Non-Manhattan paint (Q-LEGACY-50): the refusal with `PLOW-SPLIT-001` in plow and straighten. If task 2.6 selected replication, a follow-up task in this round ports Magic's split-tile handling as the capture shows and replays LEG-PL-08; otherwise LEG-PL-08 is a decided deviation. Verify "Non-Manhattan paint refused" or the LEG-PL-08 replay.
- [ ] 12.5 Branch-point audit: each row of design D6 has its function, its ON test and its OFF test; list them in the exit table. Verify by `git grep` of the branch names and the test tags.

## 13. MCP and plugin class (R3; after 9, 11)

- [ ] 13.1 The `plow` MCP tool (design D13) in the edit catalogue with its schema and run adapter, listed only when `plow` is registered. Verify "Plow parity", "Straighten mode", the tool-list tests and the MCP input-limit tests for `layers`.
- [ ] 13.2 Golden MCP-TOOL-38 and -39 in `tools/golden/authoring/mcp_cases.py` and `tests/golden/AGENT/CASES.md`. Verify their replay on the three platforms.

## 14. FUZZ and property tests (R3; after 8, 11)

- [ ] 14.1 The random-plow property test of design D15 in both modes (CI seed list; nightly sweep). Verify it passes; any counterexample is triaged (Hefesto bug, or a Magic limitation shown on Magic with the same seed in the capture image) and recorded.
- [ ] 14.2 Fuzz targets `fuzz_plow_tech`, `fuzz_plow_engine`, `fuzz_plow_command` with seed corpora, registered in the nightly shards. Verify a 10-minute run each without a finding.

## 15. PERF (R4; after 10, 11)

- [ ] 15.1 `bench/plow/` with the `chain`, `tut3d` and `row` workloads and their Magic scripts; `plow-bench` in `perf.yml` with the subtraction method; `bench/plow/baseline.json`. Verify a dispatch of `perf.yml` meeting "Plow throughput" and the recorded run id.

## 16. INTEGRATION and exit (R4)

- [ ] 16.1 `docs/guides/plowing.md`: commands, settings, the boundary, straightening, what plowing ignores (other DRC rules, empty `plowing` sections, non-Manhattan paint), the ON/OFF differences of design D6, the MCP tool. Verify relative links resolve.
- [ ] 16.2 `THIRD_PARTY_NOTICES.md` rows for the ported `plow/` files. Verify `check_third_party_notices.py`.
- [ ] 16.3 Remove UI-G-005's M12 deferral and every remaining LEG-PL deferral; retire `CORE-NOTIMPL-015` ("Retired in M12, never reused"). Verify the golden replay and `git grep NOTIMPL-015`. **Round note (2026-12-27):** UI-G-005's M12 deferral is already removed (round 1, task 3.2); the LEG-PL deferrals and `CORE-NOTIMPL-015` remain.
- [ ] 16.4 Coverage: `scripts/check_requirement_coverage.py --capability plow` (every exact and behavioral requirement) and `--capability agent-mcp-server` for "Plow tool"; the exit table of design D18 filled with run ids in `docs/roadmap.md` M12. Verify the scripts and the table.
- [ ] 16.5 Roadmap (M12 status and exit), CHANGELOG, README; `python3 scripts/gen_specs_index.py`; `openspec validate --all --strict`; archive the change. Verify CI's `openspec-validate.yml` on the merged branch.
