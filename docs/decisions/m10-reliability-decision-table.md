# M10 decision table: reliability (EM and IR drop)

The M10 reliability change (`openspec/changes/m10-reliability`: `reliability-em-rules`, `reliability-ir-drop`, `reliability-em-check`, `reliability-visualization`) could not start until every open question its specs cite had a `Resolution:` line. Before this plan, `check_milestone_readiness.py --milestone M10` listed Q-RELIABILITY-1..8 and -10..12 as blocking, and audit decision D-39 (the solver) was marked "blocks M10".

| Group | Count |
|---|---|
| Entries cited by the four specs before this plan (Q-RELIABILITY-1 to -12) | 12 |
| Audit decision settled here (D-39) | 1 |
| New entries raised by this plan (Q-RELIABILITY-13 to -29) | 17 |
| New entries raised by round R1 (Q-RELIABILITY-30 to -32, 2026-12-27) | 3 |
| New entries raised by round R2 (Q-RELIABILITY-33 to -37, 2026-12-28) | 5 |
| New entries raised by round R3 (Q-RELIABILITY-38 to -40, 2026-12-29) | 3 |
| New entries raised by round R4 (Q-RELIABILITY-41 to -43, 2026-12-31) | 3 |
| Total rows below | 44 |
| of which approved | 41 |
| of which left open (legal: Q-RELIABILITY-21; outside persons: Q-RELIABILITY-28; proposed, awaiting the user: Q-RELIABILITY-43) | 3 |

**Status: approved 2026-12-25, two rows open; Q-RELIABILITY-41 and -42 approved by the user 2026-12-31; Q-RELIABILITY-43 proposed 2026-12-31.** Every row except Q-RELIABILITY-21 and -28 was approved with its recommended option on 2026-12-25 under the user's standing rule of 2026-12-02 (follow the recommendation). Q-RELIABILITY-22 is also an input-limit row, which the user's standing rule for crafted-input limits pre-approves with the recommended values in both `magic-compat` modes. Each approved entry carries `Status: approved 2026-12-25 (user's standing rule of 2026-12-02: follow the recommendation; ...)` and a `- Resolution:` line in `docs/decisions/open-questions/RELIABILITY.md`; D-39 is resolved in `docs/decisions/audit/DECISIONS.md` and P-21's solver sentence is amended in `docs/decisions/product.md`. `check_milestone_readiness.py --milestone M10` reports no `reliability-*` entry.

**Left open, not signed under the standing rule:**
- **Q-RELIABILITY-21 (legal):** whether distributing unmodified MPL-2.0 Eigen headers in the iPadOS App Store build meets MPL-2.0 and what notice is needed. Recommended: legal review before the iPadOS beta (M14), with the ngspice review of Q-SIM-26. Desktop work proceeds; no requirement cites the row.
- **Q-RELIABILITY-28 (outside persons):** asking SkyWater, Efabless' successors and the open_pdks maintainers for a sky130 EM table, IHP about SG13G2 §2.15, and GlobalFoundries or the gf180mcu maintainers about the lifetime basis, "CB" and the bidirectional average. The parts (c) of Q-RELIABILITY-1 and -2 and the confirmations of -3 and -5 point here. The bundled files keep their recorded interpretations until an answer arrives.

**The user's items (not decisions):** the manual runs on Linux and macOS and the M3 Pro benchmark run (design D19).

## Method and sources

The four specs, the existing open-question entries and their PDK sources (IHP-Open-PDK @ 5e6d592e, gf180mcu-pdk @ de3240d7, skywater-pdk @ 7198cf64, open_pdks @ c6df28c1, as recorded in `RELIABILITY.md`), Hefesto at origin/main 0619ebb52 (`extresist/network/network.hpp`, `sim/probe/overlay_feed.hpp`, `sim/deck/`, `view3d/overlay/reliability_source.hpp`, `tapeout/signoff/`), and the m10-3d-view design's overlay sections were read. Nothing was run. Magic and ngspice references are CI captures (`tests/golden/RELIABILITY/CASES.md`).

Evidence tags: **[E]** the entry in `open-questions/RELIABILITY.md`; **[S]** a Hefesto capability spec; **[D]** a Hefesto decision; **[code]** Hefesto at 0619ebb52; **[pdk]** the pinned PDK trees.

## Decision table: entries the specs cited

| Row | Question | Recommended and approved option | Round | Workstream | Evidence |
|---|---|---|---|---|---|
| Q-RELIABILITY-1 | sky130 has no EM limits | (a) `status: unavailable`, user files for RMS and peak; (c) open as Q-28 | R1 | RULES | [pdk] sky130 (x.4) |
| Q-RELIABILITY-2 | IHP metric and temperature | (a) avg, any, single point at 105 °C; (c) open as Q-28 | R1 | RULES | [pdk] SG13G2 §2.15 |
| Q-RELIABILITY-3 | gf180 basis and formula | (a) tabulated points, log-linear in 1/T, default 110 °C; confirmation open as Q-28 | R1 | RULES | [pdk] drm_14_2 |
| Q-RELIABILITY-4 | foundry layers to Magic types | (a) explicit lists checked in CI; `rmetal*` → parent; fill not items | R1 | RULES | [pdk] tech files |
| Q-RELIABILITY-5 | gf180 bidirectional average | (a) whole-window `peakdir`; confirmation open as Q-28 | R1–R2 | RULES, EM | [pdk] §14.2.1 |
| Q-RELIABILITY-6 | extresist for power grids | (a) M7 construction, reductions off; target Q-29 | R1 | NETWORK | [S] `extresist-network` |
| Q-RELIABILITY-7 | black boxes and macros | (a) sinks at power pins; PSM import later | R1 | NETWORK | [S] `extresist-command` |
| Q-RELIABILITY-8 | load currents from simulation | (a) `sim` default, `cosim` for sign-off | R2–R3 | IR, COSIM | [S] `simulation-ui-and-crossprobe` |
| Q-RELIABILITY-9, D-39 | solver and licence | Eigen 3.4.0, MPL-2.0 only, single thread; P-21 amended; legal part open as Q-21 | R1 | SOLVER | [D] D-39 |
| Q-RELIABILITY-10 | signal-net currents | (c) `cosim` when available, else `redistribute` | R2 | EM | [S] "Branch current sources" |
| Q-RELIABILITY-11 | effects not modelled | (a) none modelled; stated in reports | R2 | EM | [S] "Modelling limitations" |
| Q-RELIABILITY-12 | gf180 6 kÅ row | documented only | R1 | RULES | [pdk] table 14.3 |

## Decision table: entries raised by this plan

| Row | Question | Recommended and approved option | Round | Workstream | Evidence |
|---|---|---|---|---|---|
| Q-RELIABILITY-13 | resistor rectangles | recorded at construction (hook R1), inert otherwise | R1 | NETWORK | [code] `NetResistor` |
| Q-RELIABILITY-14 | node tile region | half-rectangle partition; contacts to the first node | R3 | VIS | [S] "Overlay datasets" |
| Q-RELIABILITY-15 | terminal-current vectors | bundled per-PDK device-current maps, checked in CI | R2 | DEVCUR | [S] "Probing device currents" |
| Q-RELIABILITY-16 | preparing `cosim` | `irdrop -source cosim -prepare` via hook R2 | R3 | COSIM | [code] `sim/deck` |
| Q-RELIABILITY-17 | run ids | UTC, `%XX` escaping, `-2`… suffix | R2 | IR | [S] "Reliability run storage" |
| Q-RELIABILITY-18 | staleness | hash record in `run.json`, unsaved edits | R2 | IR, VIS | [S] "Reliability run storage" |
| Q-RELIABILITY-19 | setup storage | `reliability/setup/<cell>.json` | R2 | IR | — |
| Q-RELIABILITY-20 | Eigen build | 3.4.0 vendored, `EIGEN_MPL2_ONLY`, planned fallback | R1 | SOLVER | [D] D-39 |
| Q-RELIABILITY-21 | App Store legal review | **open** (legal) | — | — | [D] D-39 |
| Q-RELIABILITY-22 | input limits (pre-approved) | the limits table | R1–R3 | RULES, IR, VIS | standing rule |
| Q-RELIABILITY-23 | desktop entry points | Reliability menu and window | R3 | SHELL | [code] Digital, Tapeout menus |
| Q-RELIABILITY-24 | note author | settings display name, never the OS account | R3 | VIS | [S] "Review notes" |
| Q-RELIABILITY-25 | iPadOS | screens and two simulator cases in M14 | R4 | INTEGRATION | digital-flow exit table |
| Q-RELIABILITY-26 | reference designs | INV-CHAIN on sg13g2, gf180mcuD, sky130A | R1 | GOLDEN | [S] CASES.md |
| Q-RELIABILITY-27 | 3D binding | one dataset reader; `geometry.csv`; newest non-stale run | R3 | VIS, SHELL | [code] `DatasetFieldSource` |
| Q-RELIABILITY-28 | publishers' confirmation | **open** (outside persons) | — | — | [E] Q-1, -2, -3, -5 |
| Q-RELIABILITY-29 | construction target | 10^6 tiles in 30 s and 4 GiB on the M3 Pro; runner gate | R4 | PERF | [E] Q-6 |
| Q-RELIABILITY-30 | resistor-terminal parent | (a) same home plane, connected, the single type with wire rules; approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation) | R1 | RULES | [code] `rules/resolve.cpp` |
| Q-RELIABILITY-31 | `maxInclusive` default | (a) true; approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation) | R1 | RULES | [S] "EM rule file in the PDK store" |
| Q-RELIABILITY-32 | command lookup | (a) exact names only (`*script` table), both modes; approved 2026-12-27 (user's standing rule of 2026-12-02: follow the recommendation) | R1 | SCAFFOLD | [code] `cmd/registry.hpp` |
| Q-RELIABILITY-33 | device names of IR loads | (a) the flat netlister's counter names in `.ext` order, `xdut.` path; (c) net-name map device entries later; approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation) | R2 | IR | [code] `cmd/session.cpp` |
| Q-RELIABILITY-34 | fill types | (a) type name contains `fill`; approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation) | R2 | EM | [code] `em/metrics.cpp` |
| Q-RELIABILITY-35 | unchecked row reason | (a) in the `rule_id` column; approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation) | R2 | EM | [S] "EM report file" (flagged) |
| Q-RELIABILITY-36 | IR branch currents for EM | (a) replay the stored run's request in memory; approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation) | R2 | EM | [code] `em/run.cpp` |
| Q-RELIABILITY-37 | project device-current map | (a) `reliability/device-currents.json` wins; approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation) | R2 | DEVCUR | [S] "Load current sources" (flagged) |
| Q-RELIABILITY-38 | headless progress | (a) progress goes to the run host only; a headless run prints the final line; approved 2026-12-29 (user's standing rule of 2026-12-02: follow the recommendation) | R3 | IR, EM | [S] "The irdrop command", "The emcheck command" (flagged) |
| Q-RELIABILITY-39 | network cache stamp | (a) the staleness digests (saved files, `.ext` files) plus source points; unsaved edits drop and bypass; approved 2026-12-29 (user's standing rule of 2026-12-02: follow the recommendation) | R3 | NETWORK | [S] "Power-grid network extraction" (flagged) |
| Q-RELIABILITY-40 | second run | (a) refused with REL-CMD-005; approved 2026-12-29 (user's standing rule of 2026-12-02: follow the recommendation) | R3 | IR, EM | [S] "The irdrop command", "The emcheck command" (flagged) |
| Q-RELIABILITY-41 | branch currents and time series in the run folder | (a) `irdrop-branches.csv` and a decimated series file, added to the run folder; approved 2026-12-31 (user) | after R4 | IR, EM, VIS | [S] "Overlay datasets", "Time scrubbing", "Cross-probing", "Reliability run storage" |
| Q-RELIABILITY-42 | the setting of the review-note author | (a) `reliability.review-author`, user preferences only, empty by default; approved 2026-12-31 (user) | after R4 | VIS | [S] "Review notes" |
| Q-RELIABILITY-43 | what headless sign-off compares stored runs with | (a) the saved layout of the top cell, with the pinned PDK's technology; anything missing or different is `not-run`; proposed 2026-12-31, awaiting the user | after R4 | SIGNOFF | [S] "Sign-off checklist item" |

## Spec changes

- `reliability-em-rules`: ADDED "Resistor-terminal and fill types".
- `reliability-em-check`: MODIFIED "Branch current sources", "The emcheck command".
- `reliability-ir-drop`: MODIFIED "Power-grid network extraction", "Load current sources", "Grid solver", "Reliability run storage", "Performance and memory"; ADDED "Reliability input limits".
- `reliability-visualization`: MODIFIED "Overlay datasets", "Review notes"; ADDED "Desktop reliability entry points".
