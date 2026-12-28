# Golden cases — RELIABILITY area

The RELIABILITY capabilities are `native`: Magic has no EM or IR-drop analysis. References come from three sources:
- **Magic `fc5daa9e`.** Headless Magic with `extresist all`, `simplify off` and `extout on` writes the `.res.ext` overlay. It is the reference for the analysis-network resistances, widths and via counts (capability `extresist-*`).
- **Reference ngspice.** It is built as in the SIM area. It solves the same linear networks written as R, C, V and I cards (`.op` for static runs; `.tran` with `method=gear maxord=1` for backward Euler, or `method=trap`). It is the reference for the solver.
- **Hand-computed values.** These come from the spec scenarios, for the metric and limit arithmetic.

Abbreviations:
- **min tech**: the minimal test technology used by other areas
- **sg13g2**, **gf180mcuD**, **sky130A**: open_pdks / IHP installs at the pinned versions
- **LAD**: the two-node ladder of `reliability-ir-drop` (1.8 V source, R 0–1 = 1 Ω, R 1–2 = 1 Ω, 10 mA loads at nodes 1 and 2)
- **MESH10**: a 10 × 10 mesh of 0.1 Ω resistors, a 1.2 V source at one corner, and 1 mA loads at all nodes
- **INV-CHAIN**: an sg13g2 chain of 8 inverters with a metal1/metal2 supply grid and VDD/VSS pads, simulated with a 1 GHz input for 10 ns, with device currents saved

| ID | capability | input description (tech, layout, commands) | what to capture | requirement(s) covered |
|---|---|---|---|---|
| REL-EMR-01 | reliability-em-rules | Bundled sg13g2 file; `emrules show` | the full output, one line per rule | Bundled rules for IHP sg13g2; Rule file authoring and inspection |
| REL-EMR-02 | reliability-em-rules | Bundled gf180mcuA–D files; `emrules show` for each | outputs; top-metal row per variant (30, 11, 9, 11 kÅ) | Bundled rules for gf180mcu |
| REL-EMR-03 | reliability-em-rules | sky130A with no project file and no adapter; `emcheck -supplies` | `REL-EMR-020`; all items `unchecked` | No bundled rules for sky130; Rule source precedence |
| REL-EMR-04 | reliability-em-rules | Invalid files: malformed JSON, value 0, non-ascending tC, `perArea` without thickness, overlapping widths, `unavailable` with rules, a type in both via and contact | codes REL-EMR-001/003/004/005/006/007/009 | Rule file validation |
| REL-EMR-05 | reliability-em-rules | Rule naming `metal9` on sg13g2 | `REL-EMR-008`; the rule still applies to the other types | Rule file validation |
| REL-EMR-06 | reliability-em-rules | Lookups on sg13g2: metal1 w = 0.20, 0.36, 0.50; metal2 w = 1.00; via6 | I_lim = 0.36, 0.36, 0.50, 2.00 and 10 mA; rule ids | Limit lookup |
| REL-EMR-07 | reliability-em-rules | gf180mcuD metal1 uni rule at 27, 85, 100, 110, 117.5, 125 and 130 °C | 2.09, 2.09, 1.3271, 1.0, 0.8154 (4 decimals), 0.67, then unchecked with `REL-EMR-010` | Temperature dependence |
| REL-EMR-08 | reliability-em-rules | Project override of `JMAXM2` = 1.5 on sg13g2 | override used; source path in `run.json` | EM rule file in the PDK store; Rule source precedence |
| REL-EMR-09 | reliability-em-rules | Verify the bundled type lists against the pinned Magic tech files (Q-RELIABILITY-4) | list of rule types missing from the tech; must be empty | Bundled rules for IHP sg13g2; Bundled rules for gf180mcu |
| REL-IR-01 | reliability-ir-drop | Network LAD fed directly to the solver | V(1) = 1.780, V(2) = 1.770; branch currents 20 and 10 mA | Static analysis; Branch currents |
| REL-IR-02 | reliability-ir-drop | LAD with R_s = 0.5 Ω | V(0) = 1.790; ΔV(2) = 40 mV | Grid solver |
| REL-IR-03 | reliability-ir-drop | LAD with 40 mA loads | `REL-IR-010` for the device at node 2 (120 mV against 90 mV) | Drop budget and violations |
| REL-IR-04 | reliability-ir-drop | MESH10 solved by Hefesto (Cholesky and forced CG) and by reference ngspice `.op` | per-node drops; maximum deviation | Grid solver; Accuracy targets |
| REL-IR-05 | reliability-ir-drop | Single node, 1 Ω to 1.8 V, C = 1 nF, 10 mA step, h = 0.1 ns, BE and trap, 50 steps | drop series; versus reference ngspice `.tran` | Dynamic analysis; Accuracy targets |
| REL-IR-06 | reliability-ir-drop | min tech: a VPWR metal1 strap of 3 abutting tiles plus an isolated metal2 island with 2 loads | analysis-network resistor count = 3 (versus `.res.ext` from Magic with `simplify off`); `REL-IR-003` for the island | Power-grid network extraction; Grid solver |
| REL-IR-07 | reliability-ir-drop | INV-CHAIN, `sim` static and dynamic | `irdrop-nodes.csv`, `irdrop-devices.csv`, `run.json` | Load current sources; Static analysis; Dynamic analysis; Reliability run storage |
| REL-IR-08 | reliability-ir-drop | INV-CHAIN, `cosim` (supply grid in the DUT netlist) | maximum drop; compared with REL-IR-07 (10 % target) | Load current sources; Accuracy targets |
| REL-IR-09 | reliability-ir-drop | Job without device currents, `-source sim` | `REL-IR-004` with the device list and the hint | Load current sources |
| REL-IR-10 | reliability-ir-drop | Window average of samples 0, 20, 20, 0 mA at 0–3 ns | 13.333 mA | Static analysis |
| REL-IR-11 | reliability-ir-drop | MESH10 run with 1, 4 and 8 threads | byte-identical CSV files | Grid solver |
| REL-IR-12 | reliability-ir-drop | Synthetic 1 000 × 1 000 grid (10⁶ nodes) on the reference desktop | solve time and peak memory | Performance and memory |
| REL-IR-13 | reliability-ir-drop | iPadOS simulator with the budget forced to 64 MiB, on a 10⁶-node grid | `REL-IR-020` before allocation; app alive | Performance and memory |
| REL-IR-14 | reliability-ir-drop | `hefesto-cli -T sg13g2 -c "load core; irdrop -net VDD=1.2:power -net VSS:ground -job j7; quit"` | exit code; printed run id; run folder | The irdrop command |
| REL-EM-01 | reliability-em-check | Waveform 0, 2, 2, −2, 0 mA at 0–4 ns | avg 0.5, absavg 1.25, rms 1.41421, peak 2, peakdir 0.875 mA; direction `bi` | Current metrics |
| REL-EM-02 | reliability-em-check | Static −3 mA | all metrics 3 mA; direction `uni` | Current metrics |
| REL-EM-03 | reliability-em-check | sg13g2 metal2 w = 1.0 µm at 1.5 and 1.7 mA avg | `pass` 0.75, `warn` 0.85 | Limit comparison |
| REL-EM-04 | reliability-em-check | sg13g2 via1 with 2 cuts, 1.0 mA avg | `fail` 1.25, rule `JMAXVIA1`; the CSV row byte-exact | Limit comparison; EM report file |
| REL-EM-05 | reliability-em-check | gf180mcuD metal2 w = 0.5 µm, `bi`, peakdir 0.70, avg 0.10 mA at 110 °C | ratios 0.9333 (`warn`) and 0.2 (`pass`); item `warn` | Limit comparison |
| REL-EM-06 | reliability-em-check | Three abutting failing metal1 items (1.1, 1.3, 1.2) | one `REL-EM-010`, ratio 1.3, union box | Violation grouping and diagnostics |
| REL-EM-07 | reliability-em-check | Contact type with via resistance 0 in min tech | item `unchecked`, reason `no-resistance` | Check scope and items |
| REL-EM-08 | reliability-em-check | Two-node signal net (C_B = 10 fF, 1 V/ns, 10 µA driver), `redistribute` | branch current 10 µA; no `REL-EM-004` | Branch current sources |
| REL-EM-09 | reliability-em-check | INV-CHAIN clock net: `redistribute` versus `cosim` | per-item avg and rms error distribution (Q-RELIABILITY-10) | Branch current sources |
| REL-EM-10 | reliability-em-check | INV-CHAIN supplies from REL-IR-07 | `em-items.csv`; `run.json` counts and `limitations` | EM report file; Modelling limitations |
| REL-EM-11 | reliability-em-check | REL-EM-10 with 1 and 8 threads | byte-identical `em-items.csv` | Determinism |
| REL-EM-12 | reliability-em-check | Sign-off checklist with the EM item, before and after an edit | `fail`/`pass`, then stale | Sign-off checklist item |
| REL-EM-13 | reliability-em-check | `hefesto-cli ... emcheck -supplies --fail-on-violation` on a failing design | exit code 1; run id | The emcheck command |
| REL-VIS-01 | reliability-visualization | `ir.drop` overlay on REL-IR-07; hover over node `VDD.n12` | readout equals the CSV value in mV | Overlay datasets; 2D heat map |
| REL-VIS-02 | reliability-visualization | One failing 0.2 µm via in a 2 mm chip, fully zoomed out | error-colored marker present (screenshot pixel probe) | 2D heat map |
| REL-VIS-03 | reliability-visualization | Save a cell with the overlay on and off | byte-identical `.mag` files | 2D heat map |
| REL-VIS-04 | reliability-visualization | 3D view of REL-EM-04; pick the via1 solid | error color; readout ratio 1.25, rule `JMAXVIA1`; browser row selected | 3D overlays |
| REL-VIS-05 | reliability-visualization | Dynamic run with the worst drop at 4.2 ns; "worst time" | cursor at 4.2 ns in the overlay and the waveform viewer | Time scrubbing |
| REL-VIS-06 | reliability-visualization | Browser: sort, filter, step next; select the top row | view box equals the row box plus a 10 % margin | Violation browser |
| REL-VIS-07 | reliability-visualization | Review note on a violation; rerun EM | note shown for the matching key | Review notes |
| REL-VIS-08 | reliability-visualization | "Show current" for R17 from a `cosim` run; "show in schematic" with no schematic | trace added with lines at the value and the limit; message `No schematic net for VDD` | Cross-probing |
| REL-VIS-09 | reliability-visualization | iPadOS simulator long press on a red via | menu items as specified | Touch and platform parity |

Rows added by `openspec/changes/m10-reliability` (2026-12-25; design D15). Magic and the reference ngspice are run only in CI (`golden-capture.yml`); Magic references come from Magic 8.3.694 at fc5daa9e. INV-CHAIN is also authored on gf180mcuD and sky130A (Q-RELIABILITY-26), with the same structure and the PDK's own supply voltage.

| ID | capability | input description (tech, layout, commands) | what to capture | requirement(s) covered |
|---|---|---|---|---|
| REL-EMR-10 | reliability-em-rules | sg13g2, a wire item of the resistor-terminal type whose parent is metal2, w = 1.0 µm, 1.5 mA avg | limit 2 mA from `JMAXM2`; `pass` 0.75 | Resistor-terminal and fill types |
| REL-EMR-11 | reliability-em-rules | gf180mcuD cell with metal2 fill beside a VDD strap; `emcheck -supplies` | no item for the fill; unchecked count unchanged | Resistor-terminal and fill types |
| REL-IR-15 | reliability-ir-drop | INV-CHAIN on sky130A, sg13g2 and gf180mcuD, reference ngspice `.tran` with the vectors each bundled device-current map names (CI capture) | every mapped vector present; signs as the map documents | Load current sources (device-current map) |
| REL-IR-16 | reliability-ir-drop | INV-CHAIN sg13g2, `irdrop -source cosim -prepare -job <j>`; the prepared deck run by the reference ngspice (CI capture) | DUT netlist with `VDD.g<k>`/`VSS.g<k>` `R` cards; node voltages; maximum drop | Load current sources (co-simulation preparation) |
| REL-IR-17 | reliability-ir-drop | INV-CHAIN on gf180mcuD and sky130A, `sim` static and dynamic (currents from the CI capture) | `irdrop-nodes.csv`, `irdrop-devices.csv`, `geometry.csv`, `run.json` | Static analysis; Dynamic analysis; Reliability run storage |
| REL-IR-18 | reliability-ir-drop | sky130A VPWR strap of two abutting metal1 tiles with a via stack to metal2; Magic `extresist all`, `simplify off`, `extout on` (CI capture) | resistor count, values, widths and cut counts against the `.res.ext`; recorded rectangles; Hefesto's own `extresist` output unchanged | Power-grid network extraction |
| REL-IR-19 | reliability-ir-drop | two IR runs of `core` started in the same UTC second; then `core` edited and saved; Hefesto restarted | ids `…-irdrop` and `…-irdrop-2`; the first run reported stale after the restart | Reliability run storage |
| REL-IR-20 | reliability-ir-drop | current table with 1 000 001 rows; rule file over 1 MiB | limit diagnostics naming the input and the limit; nothing applied | Reliability input limits |
| REL-EM-14 | reliability-em-check | INV-CHAIN sg13g2: `emcheck -supplies` from REL-IR-07, then `emcheck -net clk` with the REL-IR-16 job present | `em-items.csv`; `clk` source `cosim` (not `approximate`) | Branch current sources; The emcheck command |
| REL-EM-15 | reliability-em-check | INV-CHAIN gf180mcuD at 110 °C | `em-items.csv` with `peakdir`/`bi` rows | Limit comparison; EM report file |
| REL-EM-16 | reliability-em-check | INV-CHAIN sky130A, no rule file | every item `unchecked`; `REL-EMR-020` | The emcheck command; No bundled rules for sky130 |
| REL-VIS-10 | reliability-visualization | REL-EM-14's run newest and not stale; 3D view "Electromigration" `em.ratio` and 2D `em.ratio` | identical per-item values and range; legend names the run | Overlay datasets; 3D overlays |
| REL-VIS-11 | reliability-visualization | horizontal metal1 resistor (0,0)–(10,2) µm between nodes with drops 10 and 14 mV | halves coloured for 10 and 14 mV | Overlay datasets (node region) |
| REL-VIS-12 | reliability-visualization | newest IR run stale after an edit; 3D view "IR drop" | notice naming the run and "stale"; no colouring | Overlay datasets |
| REL-VIS-13 | reliability-visualization | Reliability menu with and without a run of the edit cell | dataset items enabled or disabled; heat map shown with the run id | Desktop reliability entry points |

## Authoring status (M10)

Case directories under `cases/` hold the inputs; `expected/` comes from the CI capture (golden-capture.yml, the two RELIABILITY steps).
Generated by `tools/golden/authoring/reliability_cases.py` (m10-reliability design D15, task 12.1; 15 cases; `--check` compares the committed files with a fresh write, `--list` names each case's gate):

- Gate G1-NET (2, Magic 8.3.694 `extract all`, then `extresist simplify off`, `extresist extout on`, `extresist all`; `.ext` and `.res.ext` collected): REL-IR-06 (min tech `restest` of the NL-RES cases: a VPWR strap of three stacked metal1 tiles of widths 4, 6 and 4 with a load at its top, so the plane keeps three tiles, and a metal2 island with two nfet loads), REL-IR-18 (sky130A with its rc file: two stacked metal1 tiles of 1 and 2 µm width and a via1 to metal2).
- Gate G1-SPICE (9, reference ngspice through `input/run.sh` as in the SIM area): REL-IR-01..05 and -10 (LAD, LAD with R_s, LAD with 40 mA loads, MESH10, the RC step with `method=gear maxord=1` and `method=trap`, the window average; `input/<deck>.cir` is the network the solver test reads, `input/ref/<deck>.cir` adds the control block); REL-IR-07 (sg13g2), REL-IR-15 (sky130A, sg13g2, gf180mcuD) and REL-IR-17 (gf180mcuD, sky130A): INV-CHAIN painted by `input/inv_chain_build-<variant>.tcl`, extracted and netlisted by Magic with the PDK rc file (forced `ext2spice` settings, mode `c`), then a 10 ns transient at 1 GHz with `.option savecurrents` (supplies 1.8, 1.2 and 3.3 V).
- Hand oracles (4, `capture_blocked`): REL-EMR-04, -05, -08 (the rule files under `input/rules/` and `input/project/`), REL-IR-20 (`input/limits.json`, the recipe of the over-limit table and rule file).

The Hefesto side of each captured case is the replay test named by `[hefesto] replayed_by` (tasks 4.4, 5.6, 6.7); the network cases are also replayed as scripts by hefesto-cli. Not authored yet: the other rows (hand oracles checked by unit tests, the co-simulation cases of G2-COSIM, the visualization cases).
