# m10-digital-flow

M10 digital flow, desktop-only (decision P-17): import hardened blocks (`digital-flow-block-import`), place them in mixed-signal layouts with a halo and supply hookup, check them with extraction and LVS as black boxes and export Hefesto cells as LibreLane macros (`digital-flow-mixed-signal`), configure and launch LibreLane 3.0.17 as an external process the user installs (`digital-flow-run`), and browse its results (`digital-flow-results`). With M12's legacy routers removed (PR #173), this is Hefesto's place-and-route path: Yosys and OpenROAD through LibreLane. Hefesto never bundles LibreLane (Q-DIGITAL-9).

Round 1 needs no LibreLane: block import (GDS and LEF, the manifest, abstract and full views, pin mapping, read-only cells) and placement with halo and supply hookup. Later rounds add the configuration editor, launching, progress and cancellation (R2), results browsing, LVS with black boxes and macro export (R3), then the live CI cases, performance and the exit (R4). Golden cases DF-IMP, DF-RUN, DF-RES and DF-MS (`tests/golden/DIGITAL/`) compare against Magic and netgen on the same GDS and LEF, against real LibreLane runs of the `spm` example on sky130A captured in CI only, or against hand-derived oracles.

**Status: plan drafted 2026-12-03; decisions approved 2026-12-03; gate G0 passed 2026-12-03.**
- Every row the four capabilities cite (Q-DIGITAL-2..10; Q-DIGITAL-1 was resolved on 2026-11-07) and the 25 rows this plan raised (Q-DIGITAL-11..35) were approved with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); each has a `Resolution:` line in `docs/decisions/open-questions/DIGITAL.md`. `docs/decisions/m10-digital-flow-decision-table.md` lists them with the round and workstream that implement each.
- The living specs carry the answers (eight requirements added, seventeen amended; 58 requirements in total) and the change has `skip_specs: true`.
- `check_milestone_readiness.py --milestone M10` lists no `digital-flow-*` entry.

Round 1 (tasks sections 2, 3, 4, 5, 6.1–6.3, 7 and 14.1) may start.
