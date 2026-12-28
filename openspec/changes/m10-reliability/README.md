# m10-reliability

M10 reliability (decision P-21): electromigration rules as PDK data (`reliability-em-rules`: bundled IHP sg13g2 and gf180mcuA–D limits, sky130 marked unavailable), static and dynamic IR drop on supply nets from the extresist network with reductions off and simulation currents (`reliability-ir-drop`: device-current maps per PDK, prepared co-simulation, Eigen-based solver, deterministic run folders), the EM check per wire and via (`reliability-em-check`: exact metrics, limit comparison, grouped violations, sign-off checklist item), and the views (`reliability-visualization`: one dataset reader for the 2D heat map and the 3D overlay, time scrubbing, violation browser, review notes, cross-probes). It supplies the IR-drop and EM producers the 3D view's `DatasetFieldSource` waits for (m10-3d-view task 15.4).

Golden cases (`tests/golden/RELIABILITY/`) compare the network with Magic 8.3.694's `extresist` output and the solver, device currents and co-simulation with the reference ngspice, both captured in CI only, plus hand oracles for the EM arithmetic.

**Status: plan drafted 2026-12-25; decisions approved 2026-12-25; two rows left open.**
- Q-RELIABILITY-1..12, D-39 and Q-RELIABILITY-13..29 (except -21 and -28) were approved with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); `docs/decisions/m10-reliability-decision-table.md` lists them with their rounds.
- Open, not blocking: Q-RELIABILITY-21 (legal review of MPL-2.0 Eigen in the App Store build) and Q-RELIABILITY-28 (asking SkyWater, IHP and GlobalFoundries to publish or confirm limits).
- The spec deltas were synced into the living specs at gate G0 (task 1.3, 2026-12-27); the delta folder is gone and `skip_specs: true` is set.
- Left with the user: the manual Linux and macOS runs and the M3 Pro benchmark.

Round 1 (tasks sections 2–5, 12.1–12.4, 13.1, 15.1) landed 2026-12-27 on branch `m10-reliability-round1` (design.md "As landed (R1)"); CI legs, the golden captures and REL-EMR-09 are open.

Round 2 (tasks 6.1–6.5, 7.1, 8.1–8.5, and the R1 leftovers 2.1, 3.2, 3.4, 5.1) landed 2026-12-28 on branch `m10-reliability-round2` (design.md "As landed (R2)"); Q-RELIABILITY-33..37 were approved under the standing rule. Open from R2: 4.3, 5.5, 6.6, 8.6–8.8 (CI goldens and background runs) and the network capacitance.
