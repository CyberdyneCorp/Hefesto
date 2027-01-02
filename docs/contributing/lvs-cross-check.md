# LVS cross-check

CI compares the verdicts of Hefesto's LVS with those of [ohmic](https://github.com/CyberdyneCorp/ohmic), a program that shares no code with Hefesto. The behaviour is defined by the capability `lvs-cross-check` (`openspec/changes/ohmic-engines`); the decisions are Q-LVS-38 and Q-LVS-39. No Hefesto binary contains or starts ohmic.

netgen's captured references (`tests/golden/LVS`) stay the measure of Hefesto's LVS. The cross-check adds to them.

## What is compared

| Group | Comparisons |
|---|---|
| golden | The LVS golden cases that compare two SPICE or CDL files without setup statements, options or earlier commands. The others are listed with the reason in `results.json`, `not_comparable` |
| cell | The inverter of the Desktop Beta flow for sky130, gf180mcu and sg13g2, as Hefesto extracts it, against its schematic |
| fault | Each of these cells with one planted fault: an open net, a short, exchanged pins, a wrong width, a missing device |

Each program answers `match`, `mismatch` or `no verdict`. An error, a refused device and a timeout are `no verdict`, which never counts as agreement.

## Running it

It needs Rust (the version in `tests/lvs_cross_check/ohmic-pin.json`, or `rustup`), the PDK data of the Beta flow and a build with its `lvs` tests run:

```sh
python3 scripts/build_ohmic.py --out build/ohmic
ctest --test-dir build/linux-release -R 'e2e\.beta\..*\.lvs$'
python3 scripts/lvs_cross_check.py collect --build build/linux-release --out build/lvs-cells
python3 scripts/lvs_cross_check.py run --cli build/linux-release/src/cli/hefesto-cli \
  --ohmic build/ohmic/ohmic --cells build/lvs-cells --out build/lvs-cross-check
```

The output folder has the inputs and logs of both programs for each comparison, `results.json` and `summary.md`. In CI it is the artifact `lvs-cross-check` of the job with the same name.

## Reading a failure

| Message | What to do |
|---|---|
| `Hefesto does not find the planted fault` | A defect of Hefesto's LVS. Fix it; the check accepts no entry for it |
| `difference without an entry` | Find out which program is right. Fix Hefesto where it is wrong and netgen differs from it. Otherwise add an entry to `tests/lvs_cross_check/reviewed.toml` with the reason, and open an issue at ohmic if it is wrong |
| `the answers changed` | As above, and correct the entry |
| `the programs agree; remove its entry` | Remove it |
| `only N comparisons ran` | Inputs are missing, mostly PDK data. Lower the recorded number only when a comparison was removed on purpose |

## Updating ohmic

Change commit, release, `cargo_lock_sha256` and, if needed, the Rust version in `tests/lvs_cross_check/ohmic-pin.json`, and run the check. Look at the new differences before you touch the list.
