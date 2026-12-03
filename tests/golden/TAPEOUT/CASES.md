# TAPEOUT golden test-case inventory

These cases cover capabilities `hefesto-pdk-manager`, `tapeout-fill-and-density`, `tapeout-seal-ring`, `tapeout-signoff-checklist` and `tapeout-shuttle-packages`.

Reference outputs are captured later. None of the reference tools has been run yet. The references are:
- Magic 8.3.694 @ `fc5daa9e`, driven by the unmodified open_pdks scripts @ `c6df28c1`: `generate_fill.py`, `check_density.py`, `sky130_gen_sealring.py`
- KLayout, for deck-based cases, running the decks of the pinned PDK
- ciel @ `d2eb3cf1`, for install layout
- the program prechecks: tt-support-tools @ `9d13ff3e`, mpw_precheck @ `0941bdc1`, gf180mcu-precheck @ `9b4e7dab`

The PDKs are:
- S: sky130A
- G: gf180mcuD
- I: ihp-sg13g2

Each PDK is pinned to a recorded version hash.

| ID | capability | input description (tech, layout, commands) | what to capture | requirement(s) covered |
|---|---|---|---|---|
| PDK-01 | hefesto-pdk-manager | selectors `gf180mcu`, `sky130B`, `ihp_sg13g2`, `sky90` | resolved family and variant, or the error | PDK families and variants |
| PDK-02 | hefesto-pdk-manager | library requests `default`, `all`, `sky130_fd_sc_xx` for sky130A and sky130B | resolved library sets, or the error | Library sets per variant |
| PDK-03 | hefesto-pdk-manager | static-web manifest with 3 versions, one without a date, one prerelease | listed order and update offer | Version identity and ordering; PDK catalog; Updates |
| PDK-04 | hefesto-pdk-manager | GitHub releases JSON fixture with `ihp-sg13g2-<hash>` tag only | resolved release and asset list | GitHub releases source compatibility |
| PDK-05 | hefesto-pdk-manager | asset with a wrong sha256; truncated asset; resumed asset | error text; no files under the version directory | Download integrity verification |
| PDK-06 | hefesto-pdk-manager | malicious tar.zst fixtures: `../x`, absolute path, symlink, 10× size bomb | abort, with no residue | Safe archive unpacking |
| PDK-07 | hefesto-pdk-manager | install sky130 at hash H with the default libraries; compare against a ciel install of H | directory tree listing, `SOURCES`, `current`, symlink targets (must be identical to ciel) | Install layout compatible with ciel; Enabling a version |
| PDK-08 | hefesto-pdk-manager | add `sky130_fd_sc_hs` to an installed version | assets fetched (only that library) | Incremental library downloads |
| PDK-09 | hefesto-pdk-manager | `<root>/sky130A` as a real directory, then enable | error; `current` unchanged | Enabling a version |
| PDK-10 | hefesto-pdk-manager | project pins A while `current` = B; project pins a missing version | tech path loaded; install prompt | Per-project version pinning |
| PDK-11 | hefesto-pdk-manager | uninstall the current version; uninstall a pinned version | filesystem after the operation; confirmation prompt | Uninstall and cleanup |
| PDK-12 | hefesto-pdk-manager | dedup on a version with identical sky130A and sky130B files | symlinks created; file contents unchanged | Optional file deduplication |
| PDK-13 | hefesto-pdk-manager | export a pack, then import on an offline host; tamper with one asset | install result; failing asset | Offline PDK packs |
| PDK-14 | hefesto-pdk-manager | iPadOS simulator: install with low free space; background the app mid-download | refusal message; completed install | iPadOS sandbox storage |
| PDK-15 | hefesto-pdk-manager | open a layout using a ciel-installed (external) version | consent prompt shown once per version | Script trust for managed PDKs |
| TAPEOUT-FILL-01 | tapeout-fill-and-density | S: `generate_fill.py chip.gds` on a 2920 × 3520 µm Caravel-like test chip with `FIXED_BBOX` | `chip_fill_pattern.gds.gz` (structures, XOR per layer), tile names, tile `COMMENT` boxes | sky130 tiled fill generation; sky130 wafflefill style semantics |
| TAPEOUT-FILL-02 | tapeout-fill-and-density | S: same as TAPEOUT-FILL-01 with origin at (100 µm, 100 µm) | output, showing the clamp quirk | sky130 tiled fill generation (Q-TAPEOUT-4) |
| TAPEOUT-FILL-03 | tapeout-fill-and-density | S: 100 × 100 µm tile with met1 obstructions leaving 1.5 µm, 2 µm and 4 µm channels; `wafflefill` variant `()` | fill geometry per layer | sky130 wafflefill style semantics |
| TAPEOUT-FILL-04 | tapeout-fill-and-density | S: `generate_fill_mag.py` on a `.mag` top with a vendor abstract | fill output; warning text | sky130 tiled fill generation |
| TAPEOUT-FILL-05 | tapeout-fill-and-density | G: empty 100 × 100 µm top; `cif ostyle metfill`; `cif paint` each fill layer | painted fill types per layer | gf180mcu metfill style (Q-TAPEOUT-6) |
| TAPEOUT-FILL-06 | tapeout-fill-and-density | G: drawn met1/met2 block, then metfill | fill geometry, showing obstructions | gf180mcu metfill style |
| TAPEOUT-FILL-07 | tapeout-fill-and-density | I: 1000 × 1000 µm chip with 5% Metal2; native fill; then the IHP KLayout density deck | per-window density; deck result | Native fill for KLayout-only PDKs; Density rule sets |
| TAPEOUT-FILL-08 | tapeout-fill-and-density | S: instance marked "no fill over"; `fillblock` paint | fill absent over both regions | Fill blockage and protected regions |
| TAPEOUT-FILL-09 | tapeout-fill-and-density | S: regenerate after an edit; undo | fill cell replaced; stale flag; undo restores | Fill output and regeneration |
| TAPEOUT-FILL-10 | tapeout-fill-and-density | G: 2 × 2 mm chip with 10% Metal2 and a COMP block; `gf180mcu-native` fill; then the PDK's KLayout density deck | deck verdict and per-window values | Fill recipe registry; Native fill for KLayout-only PDKs (Q-TAPEOUT-7) |
| TAPEOUT-FILL-11 | tapeout-fill-and-density | S: TAPEOUT-FILL-01 input with `gds_layers` x99 and x28; Tiny Tapeout precheck layer check on each output | check verdicts; layer list | Fill recipe registry (Q-TAPEOUT-9) |
| TAPEOUT-FILL-DEN-01 | tapeout-fill-and-density | S: `cif list coverage m1_all box` on known 70 µm boxes (0%, 50%, 100%, empty) | returned float | Window coverage measurement |
| TAPEOUT-FILL-DEN-02 | tapeout-fill-and-density | S: `check_density.py` on a 700 × 700 µm uniform-density layout | full stdout | sky130 stepped density check |
| TAPEOUT-FILL-DEN-03 | tapeout-fill-and-density | S: `check_density.py` on a 735 × 700 µm layout | full stdout (xfrac 0.500, A = 95, A_g = 105) | sky130 stepped density check |
| TAPEOUT-FILL-DEN-04 | tapeout-fill-and-density | S: `check_density.py` on a 500 × 900 µm layout | error output | sky130 stepped density check |
| TAPEOUT-FILL-DEN-05 | tapeout-fill-and-density | S: tile with sparse content in one corner | per-tile value vs. true-window value | sky130 stepped density check (Q-TAPEOUT-5) |
| TAPEOUT-FILL-DEN-06 | tapeout-fill-and-density | S: mpw_precheck `met_min_ca_density.lydrc` on a chip with overlapping met2 and met2fill | KLayout result vs. Hefesto merged and unmerged densities | Density rule sets (Q-TAPEOUT-10) |
| TAPEOUT-FILL-DEN-07 | tapeout-fill-and-density | I: IHP `density.drc` on 1000 × 1000 µm and 1700 × 900 µm chips | `.lyrdb` windows, including backup edge windows | Density rule sets; Density boundary selection |
| TAPEOUT-FILL-DEN-08 | tapeout-fill-and-density | S/I: top with no boundary layer; IHP with differing prBoundary and EdgeSeal | boundary source reported; warning | Density boundary selection |
| TAPEOUT-FILL-DEN-09 | tapeout-fill-and-density | S: TAPEOUT-FILL-DEN-03 input; Hefesto JSON report | window order and values | Density report |
| TAPEOUT-FILL-DEN-10 | tapeout-fill-and-density | G: the PDK's KLayout density deck on generated layouts that step each layer's density across its bounds | rule names, layer expressions, window, step and bounds (`rules.json`) | Density rule sets (Q-TAPEOUT-7) |
| TAPEOUT-SEAL-01 | tapeout-seal-ring | S: `sky130_gen_sealring.py 1000 1000 out`; Hefesto `sealring generate sky130A 1000 1000 -dir out` | `advSeal_6um_gen.gds` (geometry, hierarchy), `advSeal_6um_gen.mag`, `seal_ring_corner_abstract.mag` | sky130 seal ring dimensions; sky130 seal ring assembly; Reference generator host mechanics; Seal ring command |
| TAPEOUT-SEAL-02 | tapeout-seal-ring | S: `sky130_gen_sealring.py 2932 3532 out -outer` | as TAPEOUT-SEAL-01 | sky130 seal ring dimensions; Seal ring command |
| TAPEOUT-SEAL-03 | tapeout-seal-ring | S: `sky130_gen_sealring.py 1000.0049 1000 out` and `1000.0075 1000 out_mismatch`; Hefesto with `-exact` | both rings as TAPEOUT-SEAL-01 (swidth/dwidth agree, then disagree by one unit); the TAPEOUT-SEALRING-004 warning is not compared yet (unit-tested; task 2.6) | sky130 seal ring dimensions; Seal ring input validation (Q-TAPEOUT-12) |
| TAPEOUT-SEAL-04 | tapeout-seal-ring | S: rerun into a folder with outputs (1000, then 1200 without and with `-force`) | the files after each run (unchanged, then replaced); messages (deviation: Hefesto's coded text) | sky130 seal ring assembly; Seal ring command (Q-TAPEOUT-39) |
| TAPEOUT-SEAL-05 | tapeout-seal-ring | S: chip 1000 x 1000 um; reference: generator + `getcell` at (0, 0) and (6, 6) um; Hefesto `sealring wrap sky130A` | `chip_sealed.mag`, `chip.mag`, extent | sky130 seal ring placement; Wrap chip for every recipe |
| TAPEOUT-SEAL-06 | tapeout-seal-ring | I: source `sealring_side.tcl` (default and `sealring_width 50000`, suffix `_long`) and `sealring_corner.tcl` in Magic | `.mag` of each cell | IHP seal ring cells |
| TAPEOUT-SEAL-07 | tapeout-seal-ring | I: `generate_seal.py` (Magic) and the KLayout `sealring` PCell, 2 x 2 mm and 1 x 3 mm | XOR per layer between the two references (Q-TAPEOUT-13); Hefesto against the chosen one | IHP seal ring assembly; IHP seal ring cells (Q-TAPEOUT-13) |
| TAPEOUT-SEAL-08 | tapeout-seal-ring | G: KLayout `sealring.py` (LibreLane KLayout.SealRing) for the four wafer.space slots (3932 x 5122, 1936 x 5122, 3932 x 2531, 1936 x 2531 um) and 500 x 500 um | per-layer geometry (zero XOR), 167/5 present | Native gf180mcu seal ring (Q-TAPEOUT-11) |
| TAPEOUT-SEAL-09 | tapeout-seal-ring | S: W = 20 | error with the minimum width (hand-derived oracle: 38 um) | Seal ring input validation |
| TAPEOUT-SEAL-10 | tapeout-seal-ring | I: `generate_seal.py 1000` (square) | `sealring_complete.mag`, cells; GDS; ring continuity (`ring-closed`) and extent | IHP seal ring assembly (Q-TAPEOUT-33, verify) |
| TAPEOUT-SEAL-11 | tapeout-seal-ring | I: `generate_seal.py 1000 1000.0` | cell names (every `.mag`; documented deviation) | IHP seal ring assembly (Q-TAPEOUT-34) |
| TAPEOUT-SEAL-12 | tapeout-seal-ring | I: `generate_seal.py 1000 1500 5` | every `.mag`; GDS; ring continuity and extent | IHP seal ring assembly |
| TAPEOUT-SEAL-13 | tapeout-seal-ring | S: Magic DRC of a 100 x 100 um chip sealed by the reference generator (D12) | `drc check`, `drc listall why`, `drc count total` (`drc-console`) | Seal ring DRC cleanliness (Q-TAPEOUT-43) |
| TAPEOUT-SEAL-14 | tapeout-seal-ring | all: `sealring-validate` (CI only): the KLayout decks on the reference and Hefesto rings | rule names reported (Hefesto's a subset of the reference's) | Seal ring DRC cleanliness (Q-TAPEOUT-43) |
| TAPEOUT-SEAL-15 | tapeout-seal-ring | S: `sky130_gen_sealring.py 1000 1000 out` with sky130B | as TAPEOUT-SEAL-01 (the abstract's `tech` line) | sky130 seal ring dimensions; sky130 seal ring assembly |
| TAPEOUT-SEAL-16 | tapeout-seal-ring | G: wrap: reference ring for the 3932 x 5122 um die + `proj` (3880 x 5070 um) at (26, 26) um | extent, geometry | Native gf180mcu seal ring; Wrap chip for every recipe |
| TAPEOUT-SEAL-17 | tapeout-seal-ring | I: Magic DRC of a 300 x 400 um chip sealed by `generate_seal.py` | `drc-console` | Seal ring DRC cleanliness (Q-TAPEOUT-43) |
| TAPEOUT-SEAL-18 | tapeout-seal-ring | G: Magic DRC of a 200 x 200 um chip sealed by the reference ring (252 x 252 um die) | `drc-console` | Seal ring DRC cleanliness (Q-TAPEOUT-43) |
| TAPEOUT-SIGNOFF-01 | tapeout-signoff-checklist | GDS with two top cells (`alpha`, `beta` over `leaf`); GDS with no structure | item 1 result and listed names; later items `not-run` | Top-cell rules; Default check order |
| TAPEOUT-SIGNOFF-02 | tapeout-signoff-checklist | TT profile; file `tt_um_alice_counter.gds` whose top is `counter` | top-name message | Top-cell rules |
| TAPEOUT-SIGNOFF-03 | tapeout-signoff-checklist | structures `a#b`, `top/inv`; a second file with two STRNAME records `dup` | offender set; spec messages | Cell-name legality and uniqueness |
| TAPEOUT-SIGNOFF-04 | tapeout-signoff-checklist | S: 68/99 and met5 (72/20) on a TT tile; G: MetalTop (53/0) on a wafer.space chip | listed pairs; forbidden-layer messages | Layer-map sanity |
| TAPEOUT-SIGNOFF-05 | tapeout-signoff-checklist | TT sky130 1x1 tile: met1 reaching x = 161.20 um; no prBoundary; correct tile | messages | Boundary and size |
| TAPEOUT-SIGNOFF-06 | tapeout-signoff-checklist | wafer.space chips of the four slot sizes; the 1x1 chip checked as 0p5x1 | required width and height | Boundary and size |
| TAPEOUT-SIGNOFF-07 | tapeout-signoff-checklist | vendor cell with a zero-area BOUNDARY, a zero-area BOX, a two-point path of equal points and an off-grid vertex (x = 1.002 um) | offenders listed | Zero-area and off-grid geometry; Sign-off run isolation and execution |
| TAPEOUT-SIGNOFF-08 | tapeout-signoff-checklist | TT template DEF and LEF: missing pin `uo_out[0]`, `ui_in[0]` moved 1 um, `VGND` without `USE GROUND` | messages | Pin and power-pin checks; Results from other capabilities |
| TAPEOUT-SIGNOFF-09 | tapeout-signoff-checklist | S: tt `magic_drc.tcl` on a clean tile and on a tile with 3 known errors (met1 0.10 um wide) | report file text (COUNT, coordinates `%.3f`) | Magic DRC sign-off run |
| TAPEOUT-SIGNOFF-10 | tapeout-signoff-checklist | G (wafer.space 0p5x0p5): three Metal1 shapes 0.20 um wide | item severities; ready state | Magic DRC sign-off run; Position on KLayout DRC decks |
| TAPEOUT-SIGNOFF-11 | tapeout-signoff-checklist | I: three Metal2 bars 0.15 um apart (two M2.b violations); same with no tool runner | imported markers; not-run state | Position on KLayout DRC decks; KLayout deck invocation and report import |
| TAPEOUT-SIGNOFF-12 | tapeout-signoff-checklist | S: an nfet gate on a 2 x 400 um met1 antenna; G: the same on gf180mcuD | item results and violation list | Antenna check item |
| TAPEOUT-SIGNOFF-13 | tapeout-signoff-checklist | G (wafer.space): fill cell `ws_chip_fill` instanced, no 167/5 and no seal ring cell | item results | Density, fill and seal ring items; Results from other capabilities |
| TAPEOUT-SIGNOFF-14 | tapeout-signoff-checklist | LVS of a two-stage buffer whose layout netlist merges net `mid` into `Y` | item result and report link | LVS item; Results from other capabilities |
| TAPEOUT-SIGNOFF-15 | tapeout-signoff-checklist | waive a DRC marker, move its geometry by 5 nm; try to waive a TT boundary item | waiver lapse; refusal | Waivers; Waiver store |
| TAPEOUT-SIGNOFF-16 | tapeout-signoff-checklist | headless run without `klayout`; the same with an unknown profile | `results.json`, `results.md`, `results.xml`; exit code | Sign-off reports; Checklist model; Run folders and report details; Sign-off command and headless mode |
| TAPEOUT-SIGNOFF-17 | tapeout-signoff-checklist | blocking failure in item 2; Magic DRC and density failing in one run | `not-run` chain; both failures | Default check order; Checklist model |
| TAPEOUT-SIGNOFF-18 | tapeout-signoff-checklist | run key change; reference netlist change; waiver change | stale flags per item | Sign-off input identity and freshness; Checklist model |
| TAPEOUT-SIGNOFF-19 | tapeout-signoff-checklist | attached `.lyrdb`: sidecar hash; top cell and size; different top | accept, "matched by top cell and size", refusal | KLayout deck invocation and report import; Position on KLayout DRC decks |
| TAPEOUT-SIGNOFF-20 | tapeout-signoff-checklist | cells `Inv` and `inv` of different content; user cell `adder` without prefix; a PDK cell | warnings and rename list | Cell-name legality and uniqueness; Export-dependent findings |
| TAPEOUT-SIGNOFF-21 | tapeout-signoff-checklist | the same layout as `.gds`, `.gds.gz` and `.oas` | identical item results; hashes | Sign-off input identity and freshness; Sign-off run isolation and execution |
| TAPEOUT-SIGNOFF-22 | tapeout-signoff-checklist | one small layout per PDK with its generic profile, on desktop without `klayout` | results and `ready` | Checklist profiles; Position on KLayout DRC decks |
| TAPEOUT-SHUTTLE-01 | tapeout-shuttle-packages | profiles: unknown key, schema error, non-manufacturable PDK, `../` path, over-deep JSON | accept/reject, codes | Program profile format; Package input limits (Q-TAPEOUT-24) |
| TAPEOUT-SHUTTLE-02 | tapeout-shuttle-packages | sky130A TT `tiles: 1x1`, `2x2` | die area, forbidden layers | Built-in program profiles |
| TAPEOUT-SHUTTLE-03 | tapeout-shuttle-packages | pin template selection: analog with and without VAPWR (sky130A, gf180mcuD), IHP digital, gf180 digital, sky130 digital | DEF path | Tiny Tapeout pin template selection |
| TAPEOUT-SHUTTLE-04 | tapeout-shuttle-packages | `info.yaml` edit: change `tiles` and `top_module` of the template file, keep comments and an unknown key | file, loader verdict | Tiny Tapeout metadata |
| TAPEOUT-SHUTTLE-05 | tapeout-shuttle-packages | `uses_vapwr: true`, `analog_pins: 0`; missing pinout key; `top_module` without `tt_um_` | error texts | Tiny Tapeout metadata |
| TAPEOUT-SHUTTLE-06 | tapeout-shuttle-packages | sky130A digital tile (inverter chain) exported into a ttsky-verilog-template clone | file list, untouched `.github/`, precheck check names, order and verdicts, GDS (stream comparators), LEF (`lef-text`) | Package layout templates; Generated companion views; Reproduced program prechecks |
| TAPEOUT-SHUTTLE-07 | tapeout-shuttle-packages | sky130A analog tile with `ua[0]`, VAPWR | `src/project.v`, verdicts | Generated companion views (Q-TAPEOUT-29) |
| TAPEOUT-SHUTTLE-08 | tapeout-shuttle-packages | ihp-sg13g2 digital `2x2` | template DEF, verdicts | Tiny Tapeout pin template selection; Reproduced program prechecks |
| TAPEOUT-SHUTTLE-09 | tapeout-shuttle-packages | ChipFoundry wrapper export | file list, verdicts | Built-in program profiles; Reproduced program prechecks (Q-TAPEOUT-19) |
| TAPEOUT-SHUTTLE-10 | tapeout-shuttle-packages | ChipFoundry `verilog/gl/<top>.v` without `vccd1` | error | Generated companion views |
| TAPEOUT-SHUTTLE-11 | tapeout-shuttle-packages | wafer.space 0.5×1 chip, `.gds.gz` | verdicts | Built-in program profiles; Final layout assembly (Q-TAPEOUT-20) |
| TAPEOUT-SHUTTLE-12 | tapeout-shuttle-packages | wafer.space CoB without marker; complete CoB | error, instance counts | Final layout assembly |
| TAPEOUT-SHUTTLE-13 | tapeout-shuttle-packages | IHP export `IHP__OPA1234` | tree (paths), `doc/info.json` keys and merged values | IHP Open-Silicon-MPW metadata (Q-TAPEOUT-18, Q-TAPEOUT-31) |
| TAPEOUT-SHUTTLE-14 | tapeout-shuttle-packages | TAPEOUT-SHUTTLE-06 package (R1: a hand-assembled Tiny Tapeout package) | `MANIFEST.sha256` (bytes) | Package layout templates |
| TAPEOUT-SHUTTLE-15 | tapeout-shuttle-packages | `.zip` of TAPEOUT-SHUTTLE-06 | archive bytes | Package layout templates (Q-TAPEOUT-28) |
| TAPEOUT-SHUTTLE-16 | tapeout-shuttle-packages | readiness with the stub sign-off port and an unverified IHP fact; `hefesto-cli --shuttle` exit statuses | summary text, exit status | Submission readiness summary; Shuttle export command; Program sources and verification (Q-TAPEOUT-15, Q-TAPEOUT-25) |
