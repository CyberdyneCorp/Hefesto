# OPS golden test-case inventory

Golden cases of the operations and onboarding change (`openspec/changes/m13-operations`, design D19), written by
`tools/golden/authoring/ops_cases.py` and captured only in CI by `.github/workflows/golden-capture.yml` (P-18). Capability
`hefesto-onboarding-and-help`, requirements "Templates and example designs" (the template half) and "New-project command and
atomic creation".

**Inputs.** Each OPS-TPL case holds the files `project new -template <kind> -pdk <pdk>@<pin> demo` writes for
one round-1 built-in template (`assets/templates/<pdk>/<kind>/`, Q-TAPEOUT-149): project name `demo`, the
pinned PDK versions of `scripts/fetch_pdk.py` (open_pdks/ciel `5740c4a8` for sky130A and gf180mcuD,
IHP-Open-PDK `5e6d592e` for ihp-sg13g2). `tests/unit/ops/project/golden_inputs_test.cpp` checks that the
command writes exactly these bytes. The PDK's Magic tech files are staged from the pinned data set as
`input/tech`; the analog-block cases mount the PDK's xschem data set (`xschem_sets`) and use the harness rc
file of the SCHEM cases (`input/xschemrc`).

**Oracles.** Magic 8.3.694 loads every `.mag` with no error (`input/run.sh` exits 3 when Magic prints an error
after the script started) and `drc check; drc catchup; drc list count total` is 0 (`input/layout.tcl` writes
`out/layout.txt`); for the analog block `port last` is 4 (IN, OUT, VDD, VSS). xschem 3.4.8RC (the M8 capture
image) netlists every `.sch`; the netlists are compared under the `schem-paths` mask. Hefesto replays the same
`layout.tcl` after `tech load` and netlists the same files with `schematic netlist` (`input/replay.hef`).

| ID | PDK | template | oracle | captures |
|---|---|---|---|---|
| OPS-TPL-01 | sky130A | `empty-layout` | Magic load and DRC count of `demo.mag` | `layout.txt`, `exitcode.txt` |
| OPS-TPL-02 | sky130A | `analog-block` | Magic load, DRC count and port count of `demo.mag`; xschem netlists of `demo.sch` and `tb_demo.sch` | `layout.txt`, `demo.spice`, `tb_demo.spice`, `exitcode.txt` |
| OPS-TPL-03 | gf180mcuD | `empty-layout` | Magic load and DRC count of `demo.mag` | `layout.txt`, `exitcode.txt` |
| OPS-TPL-04 | gf180mcuD | `analog-block` | Magic load, DRC count and port count of `demo.mag`; xschem netlists of `demo.sch` and `tb_demo.sch` | `layout.txt`, `demo.spice`, `tb_demo.spice`, `exitcode.txt` |
| OPS-TPL-05 | ihp-sg13g2 | `empty-layout` | Magic load and DRC count of `demo.mag` | `layout.txt`, `exitcode.txt` |
| OPS-TPL-06 | ihp-sg13g2 | `analog-block` | Magic load, DRC count and port count of `demo.mag`; xschem netlists of `demo.sch` and `tb_demo.sch` | `layout.txt`, `demo.spice`, `tb_demo.spice`, `exitcode.txt` |

Rounds 2 and 3 add OPS-TPL-07..15 (standard-cell and shuttle templates), OPS-EX-01..15, OPS-HELP-01..06 and
OPS-TUT-01..11 (design D19).
