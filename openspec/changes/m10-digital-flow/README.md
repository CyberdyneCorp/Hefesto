# m10-digital-flow

M10 digital flow, desktop-only (decision P-17): import hardened blocks (`digital-flow-block-import`), place them in mixed-signal layouts with a halo and supply hookup, check them with extraction and LVS as black boxes and export Hefesto cells as LibreLane macros (`digital-flow-mixed-signal`), configure and launch LibreLane 3.0.17 as an external process the user installs (`digital-flow-run`), and browse its results (`digital-flow-results`). With M12's legacy routers removed (PR #173), this is Hefesto's place-and-route path: Yosys and OpenROAD through LibreLane. Hefesto never bundles LibreLane (Q-DIGITAL-9).

Round 1 needs no LibreLane: block import (GDS and LEF, the manifest, abstract and full views, pin mapping, read-only cells) and placement with halo and supply hookup. Later rounds add the configuration editor, launching, progress and cancellation (R2), results browsing, LVS with black boxes and macro export (R3), then the live CI cases, performance and the exit (R4). Golden cases DF-IMP, DF-RUN, DF-RES and DF-MS (`tests/golden/DIGITAL/`) compare against Magic and netgen on the same GDS and LEF, against real LibreLane runs of the `spm` example on sky130A captured in CI only, or against hand-derived oracles.

**Status: plan drafted 2026-12-03; decisions approved 2026-12-03; gate G0 passed 2026-12-03.**
- Every row the four capabilities cite (Q-DIGITAL-2..10; Q-DIGITAL-1 was resolved on 2026-11-07) and the 25 rows this plan raised (Q-DIGITAL-11..35) were approved with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); each has a `Resolution:` line in `docs/decisions/open-questions/DIGITAL.md`. `docs/decisions/m10-digital-flow-decision-table.md` lists them with the round and workstream that implement each.
- The living specs carry the answers (eight requirements added, seventeen amended; 58 requirements in total) and the change has `skip_specs: true`.
- `check_milestone_readiness.py --milestone M10` lists no `digital-flow-*` entry.

Round 1 (tasks sections 2, 3, 4, 5, 6.1–6.3, 7 and 14.1) may start.

**Status (2026-12-15): rounds 1 and 2 integrated (PR #186 for round 2); round 3 in progress.**
- Round 3 runs four workstreams toward the exit list of design D20: **core** (supply maps on instance rename and delete through hook H6, extraction with blocks, `fuzz_digital_commands`, the retirement of `CORE-NOTIMPL-012`), **shell** (the run progress view, the Logs, Violations and Compare tabs, the Export Macro dialog), **perflive** (the live cases DF-RUN-15 and DF-MS-09, `digital-bench`) and **docs** (decisions, `THIRD_PARTY_NOTICES.md`, `docs/contributing/digital-flow.md`, the D20 exit table in `docs/roadmap.md`).
- DECIDE: the user decided on 2026-12-15 to approve every row still proposed with its recommended option; none was left. Q-DIGITAL-97..104 (core), -105..112 (shell) and -113..118 (perflive) are reserved for the rows round 3 raises.
- Archiving (task 16.5) waits for the exit table to be met and for the user's items: manual runs on Linux and macOS and the M3 Pro performance numbers (the design sign-off was done on 2026-12-05, delegated).

**Status (2026-12-16): round 3 integrated in PR #197 (branch `m10-digital-flow-round3`).**
- Landed: hook H6 and supply maps that follow instance renames and deletes, `block extraction` and DF-MS-04, `HEFESTO_BLOCK_OF`, the streaming attachment hash, `fuzz_digital_commands`, the retirement of `CORE-NOTIMPL-012`; the flow run adapter and the run, progress, Logs, Violations, Compare and Export Macro screens; `bench/digital` and the `digital-bench` job; the live cases DF-RUN-15 and DF-MS-09 green; notices and the contributor guide; a linear `clear_cell` (the D18 switch to abstract was quadratic).
- Q-DIGITAL-97..103, -105..110 and -113..118 approved 2026-12-15 with the recommended option and recorded; -104, -111 and -112 unused.
- Open for round 4 (as of round 3): the gds write instruction gate (vendor GDS re-read per vendor cell), the fuzz-nightly shard count (`.github/workflows/fuzz-nightly.yml`, not this change's file) and a green nightly run of every D17 target (14.4), a desktop smoke that renders the progress view (10.4), the MODEL owner's review of hook H7 (bulk use removal), the LVS panel evidence line after M9's PR #190, and the user's items (GUI comparisons against the boards, manual runs on Linux and macOS, M3 Pro numbers, archive approval).

**Status (2026-12-25): round 4 in its pull request (branch `m10-digital-round4`).**
- Landed: the progress view's desktop smoke run (task 10.4; Q-DIGITAL-120: `hefesto::digital_flow_designs <design>` selects a design and re-attaches its live run), the desktop app loading the user preferences at startup (defect Q-DIGITAL-121: installations and consents were forgotten at restart), the iPadOS simulator probe and its CI step (D20 "iPadOS core paths"), the delegated review of hook H7 (no change), fuzz-nightly's 240-minute shard limit.
- Also met: task 14.4, a green fuzz-nightly dispatch of the nine D17 targets (51814259523, 601 s each, no finding).
- Open: the LVS panel evidence line (task 13.4; `lvs_panel.cpp` is M9's file and M9 round 12 is in progress), and the user's items (GUI comparisons against the boards, manual runs on Linux and macOS, M3 Pro numbers, archive approval).
