# Seal ring references

The seal ring golden cases TAPEOUT-SEAL-01..18 (`tests/golden/TAPEOUT/cases/`, capability
`tapeout-seal-ring`) compare Hefesto's generators with the PDKs' own generators and DRC decks
(`openspec/changes/m13-tapeout-sealring`, design D2, D7, D12, D14). This page lists each reference: what it
is, where it is pinned, its licence and how the capture runs it. The cases are written by
`tools/golden/authoring/tapeout_seal_cases.py`; their inventory is `tests/golden/TAPEOUT/CASES.md`.

Every reference runs only inside the golden capture image (`.github/workflows/golden-capture.yml`), never on
a developer machine and never inside Hefesto. KLayout (0.30.0, the Debian package pinned as `[tools.klayout]`
in `tools/golden/pins.toml`, GPL-3.0) is a CI-only tool: Hefesto does not link, bundle or call it (decision
P-18). The PDK code below is Apache-2.0 unless stated, so Hefesto may read and port it (design D2); the
sky130 templates are read from the user's installed PDK at run time and are not shipped (Q-TAPEOUT-35).

## The references

| Reference | Pinned version | Where it is pinned | Licence | Cases |
|---|---|---|---|---|
| sky130 generator `sky130_gen_sealring.py` with its `.mag` templates and `sky130seal_ring.tech` | open_pdks `c6df28c1` (`sky130/custom/scripts/seal_ring_generator/`), installed byte for byte in ciel `sky130-5740c4a8` as `sky130A/libs.tech/magic/seal_ring_generator/` | `sky130` data set of `scripts/fetch_pdk.py` (`libs.tech/magic`) | Apache-2.0 | 01–05, 13, 14, 15 |
| IHP cell scripts `sealring_side.tcl`, `sealring_corner.tcl` and the assembly script `generate_seal.py` | IHP-Open-PDK `5e6d592e`, `ihp-sg13g2/libs.tech/magic/` | `ihp` data set | Apache-2.0 | 06, 07, 10–12, 14, 17 |
| IHP KLayout `sealring` PCell (`sg13g2_pycell_lib/ihp/sealring_code.py`) and LibreLane's script for it (`tech/scripts/sealring.py`) | IHP-Open-PDK `5e6d592e`, `ihp-sg13g2/libs.tech/klayout/` | `ihp-sealring` data set; `[references.ihp-sealring-pcell]` | Apache-2.0; its runtime `pycell4klayout-api` (`cni`) is GPL-3.0, CI-only, never ported | 07 |
| gf180mcu KLayout generator `sealring.py` and its cell library `pymacros/sealring_cells` | gf180mcu_fd_pr `5e4be872` `cells/klayout/scripts/sealring.py`, installed in ciel `gf180mcu-792ef670` (the version wafer.space gf180mcu-project-template `d99f6e1b` pins) as `gf180mcuD/libs.tech/klayout/tech/scripts/sealring.py`, SHA-256 `84cfcb8e…0ece` | `gf180mcu-sealring` data set; `[references.gf180mcu-sealring]`; Q-TAPEOUT-37 `Verified` line | Apache-2.0 | 08, 14, 16, 18 |
| IHP KLayout DRC deck `ihp-sg13g2.drc` and its rule decks | IHP-Open-PDK `5e6d592e`, `ihp-sg13g2/libs.tech/klayout/tech/drc/` | `ihp-sealring` data set (SHA-256 of the deck in `[references.ihp-sealring-pcell]`) | Apache-2.0 | 14 |
| gf180mcu KLayout DRC deck `gf180mcu.drc` and its rule decks | gf180mcu_fd_pv `a561909c` as installed in ciel `gf180mcu-792ef670`, `gf180mcuD/libs.tech/klayout/tech/drc/` | `gf180mcu-sealring` data set (SHA-256 of the deck in `[references.gf180mcu-sealring]`) | Apache-2.0 | 14 |
| sky130 KLayout DRC deck `sky130A_mr.drc` | mpw_precheck `0941bdc1` `checks/tech-files/sky130A_mr.drc` (SHA-256 `caf4a6b0…7bfc`), installed byte for byte by open_pdks as `sky130A/libs.tech/klayout/drc/sky130A_mr.drc` in ciel `sky130-5740c4a8` | not yet in a data set (TAPEOUT-SEAL-14 stays blocked until one holds it) | Apache-2.0 | 14 |
| Magic 8.3.694 | `fc5daa9e` | `[tools.magic]` | Magic's own permissive licence | every Magic case |

The two new data sets (task 2.1) live under their own PDK root, `.cache/pdks/sealring/`, and are fetched only
when named:

```sh
python3 scripts/fetch_pdk.py gf180mcu-sealring ihp-sealring   # needs hefesto-cli (--cli) for `pdk install`
python3 scripts/fetch_pdk.py --print-digest gf180mcu-sealring  # must equal the pin in DATA_SETS
```

| Data set | ciel release | Subset (`-only`) | Tree digest |
|---|---|---|---|
| `gf180mcu-sealring` | `gf180mcu-792ef67037d74c8c51811eab3ce23cf793491296` | `gf180mcuD/libs.tech/klayout/tech/{scripts,pymacros/sealring_cells,drc}` (188 files, 17 MB) | `7c7013277573b7fcb6a09905cda46173821471b5e5adf721bcb5c6de65dbb61a` |
| `ihp-sealring` | `ihp-sg13g2-5e6d592e4002946a4616f798c357f0f3c06cf3b6` | `ihp-sg13g2/libs.tech/klayout/{python,tech/pymacros,tech/scripts,tech/drc}` (271 files, 105 MB) | `15a68dbea7f53032bb94276b5818376fe243a4618aa26b84940f1ee8bfc5e3e1` |

The `drc/` directories carry the decks' `testing/` data because `pdk install -only` takes directories; it is
what makes `ihp-sealring` 105 MB.

## How each reference was located

- **gf180mcu (Q-TAPEOUT-37).** The wafer.space template `d99f6e1b` installs the PDK with
  `ciel enable $(PDK_COMMIT)` and `PDK_COMMIT ?= 792ef670…` (its `Makefile`), and inserts the ring with
  `+KLayout.SealRing` (`librelane/config.yaml`). LibreLane `8494d4fe` `KLayout.SealRing` runs, for any PDK
  other than IHP, `python3 $KLAYOUT_SEALRING_SCRIPT --input <gds> --output <gds> --die-width <DIE_AREA[2]>
  --die-height <DIE_AREA[3]>` with `PDK_ROOT` and `PDK` set (`librelane/steps/klayout.py:898-1018`,
  `run_generic`). The PDK's LibreLane configuration at `792ef670` sets that variable to
  `libs.tech/klayout/tech/scripts/sealring.py` (open_pdks `gf180mcu/librelane/config.tcl:181`); open_pdks copies
  it from gf180mcu_fd_pr `cells/klayout/scripts/` (`gf180mcu/Makefile.in`, target `klayout-%`; the
  `gf180mcu_fd_pr` commit is in `gf180mcu/gf180mcu.json`'s reference block). The four wafer.space slot sizes are
  the template's `DIE_AREA` values: 3932 × 5122, 1936 × 5122, 3932 × 2531 and 1936 × 2531 µm
  (`librelane/slots/slot_{1x1,0p5x1,1x0p5,0p5x0p5}.yaml`).
- **IHP PCell (Q-TAPEOUT-13).** LibreLane's `KLAYOUT_SEALRING_SCRIPT` for ihp-sg13g2 is
  `libs.tech/klayout/tech/scripts/sealring.py` (`libs.tech/librelane/sg13g2_io/config.tcl:34`); LibreLane runs
  it as `klayout -zz -nc -n sg13g2 -r <script> -rd width=<DIE_AREA[3]> -rd height=<DIE_AREA[2]>` (`run_ihp_sg13g2`).
  The script reads `width` as the Y size and `height` (deprecated for `length`) as the X size, so LibreLane's
  call is not swapped. It places IHP's `sealring` PCell (`sg13g2_pycell_lib/ihp/sealring_code.py`) after
  subtracting the PCell's `edgeBox` (25 µm) from each side.
- **sky130.** The spec pin is open_pdks `c6df28c1`; ciel publishes no release for it, and its stand-in
  `5740c4a8` holds the generator byte for byte (task 2.2 re-checked `sky130_gen_sealring.py` against
  `c6df28c1`). sky130B's `seal_ring_generator/` is the same directory (open_pdks `sky130/Makefile.in:1042`).
- **DRC decks.** gf180mcu and IHP: the decks LibreLane's `KLAYOUT_DRC_RUNSET` names in each PDK's
  configuration. sky130: the deck of the Caravel precheck (mpw_precheck), which open_pdks installs.

## Re-running a reference in the capture image

Each case's `input/reference.sh` is the exact command sequence; `case.toml` stages the pinned trees under
`input/pdk/<variant>/libs.tech/...` and sets `PDK_ROOT={work}/input/pdk` (and `PDK`). To run one case:

```sh
python3 scripts/fetch_pdk.py sky130 ihp gf180mcu gf180mcu-sealring ihp-sealring --cli build/.../hefesto-cli
docker build -f tools/golden/container/Containerfile -t hefesto-golden:local tools/golden
cd tools/golden && python3 capture.py --runner container --image hefesto-golden:local \
    ../../tests/golden/TAPEOUT/cases/TAPEOUT-SEAL-01
```

Only CI captures expected outputs (`gh workflow run golden-capture.yml -f mode=capture -f cases="..."`);
a local run is for debugging a case script. The references run as follows:

- sky130: `python3 …/seal_ring_generator/sky130_gen_sealring.py W H <dir> [-outer] [-force]`; the script runs
  `magic -dnull -noconsole generate_gds.tcl` itself in a `temp/` directory it deletes.
- IHP cells: Magic sources `sealring_side.tcl` and `sealring_corner.tcl` with the PDK's rc file (TAPEOUT-SEAL-06).
- IHP assembly: `python3 …/generate_seal.py W [H [E]]` in the work directory (it reads `PDK_ROOT`), then Magic's
  `input/post.tcl` writes `sealring_complete.gds` and the extent.
- IHP PCell: `klayout -b -r input/ihp_pcell.py -rd klayout=<libs.tech/klayout> -rd length=<X> -rd width=<Y>
  -rd output=<gds>`. Batch mode runs no autorun macros, so the driver registers the `SG13_dev` library the way
  `tech/pymacros/autorun.lym` does, then runs `tech/scripts/sealring.py` unchanged.
- gf180mcu: `klayout -b -r input/gf180_sealring.py -rd script=<sealring.py> -rd input_gds=<gds> -rd output=<gds>
  -rd w=<µm> -rd h=<µm>` runs the pinned script unchanged with LibreLane's arguments (`%f` formatting). The
  script imports `click`, which the image's KLayout Python must provide.
- Per-layer XOR (TAPEOUT-SEAL-07): `klayout -b -r input/xor_layers.py -rd a=<gds> -rd b=<gds> -rd out=<txt>
  -rd align=<L/D>`.
- DRC decks (TAPEOUT-SEAL-14, the CI-only `sealring-validate` mode of task 2.7): `klayout -b -r <deck> -rd
  input=<gds> -rd report=<lyrdb> …`; `input/lyrdb_rules.py` reduces a report to its rule names.

## Comparing

GDS outputs use `stream-geometry` and `stream-hierarchy` with the `gds-dates` mask (BGNLIB and BGNSTR dates are
the only allowed difference); `.mag` outputs use `mag-backup` with `mag-timestamp`; the Magic DRC cases use
`drc-console`. `ring-closed` (`tools/golden/compare/ring_closed.py`) reduces a ring to one topology verdict per
layer (closed annulus, open, several components, self-intersecting, plus overlaps); run it by hand with
`cd tools/golden && python3 -m compare.ring_closed <file.gds> [L/D ...]`.

## Updating a pin

Change the version in `scripts/fetch_pdk.py`, fetch the set, take the new digest from `--print-digest`, update
the `[references.*]` table and this page, and recapture the cases that use it in CI. A different gf180mcu
script also needs a new Q-TAPEOUT-37 `Verified` line before the native generator follows it.
