# LVS golden test-case inventory

These cases will be captured later by running netgen 1.5.327 (`RTimothyEdwards/netgen` @ `93dcda14d36349d0b0ca63168d3cbbab20fe2ece`) in batch mode, on Linux (see Q-LVS-8). A typical invocation is `netgen -batch lvs "<f1> <c1>" "<f2> <c2>" <setup> comp.out -json`. Some cases instead source a short Tcl script of netgen commands; their results are captured with `puts`.

**Inputs.** Inputs are small hand-written SPICE, CDL, Verilog or `.sim` netlists, plus either an inline setup file or an unmodified open_pdks setup file (sky130A, gf180mcuD, sg13g2) pinned to a recorded open_pdks commit.

**What is captured.** Each case captures:
- `comp.out`
- `comp.json`, where `-json` is used
- console stdout and stderr
- returned Tcl values

**How outputs are compared.** Captured outputs are compared according to capability `lvs-reports`, Requirement "Canonical golden comparison":
- the final-result block and classifications byte for byte
- reordered sections as sets

Hefesto runs each case through `hefesto-cli` with the same inputs.

| ID | capability | input description (tech, layout, commands) | what to capture | requirement(s) covered |
|---|---|---|---|---|
| NG-READ-01 | lvs-netlist-input | `readnet` on `x.spice`, `x.cir`, `x.v`, `x.sim`; extensionless file starting `*`; extensionless file starting `\|`; extensionless file starting `#` | returned file numbers, error text | Format selection |
| NG-READ-02 | lvs-netlist-input | read `a.spice` twice; then `readnet a.spice 5` | return values, error `File is already loaded as a different file number.` | Format selection |
| NG-READ-03 | lvs-netlist-input | SPICE with `+` continuation, interleaved `*` comment, backslash-EOL, quoted expression with spaces, `.control/.endc`, an unknown card repeated 102 times | `cells`/`describe` output, warnings (100 cap) | SPICE lexical structure |
| NG-READ-04 | lvs-netlist-input | `.subckt` with `PARAMS:` and `k=v`, no-port subckt, nested subckt, missing `.ends`, stray `.ends` | `ports`, `property <cell>` lists, messages | SPICE subcircuit definitions |
| NG-READ-05 | lvs-netlist-input | CDL file defining `buf` three times | cell list (`buf[[0]]`, `buf[[1]]`, `buf`), messages | SPICE subcircuit definitions |
| NG-READ-06 | lvs-netlist-input | one card of each of M Q D C R L T V I E (with and without model, CDL `$[model]`, value tokens `1k`, `1meg`, `10pF`, `2kohms`, `3x`) | instance names, model cells, ports, properties of interest, `describe` | SPICE primitive device cards; SI value parsing |
| NG-READ-07 | lvs-netlist-input | X calls: CDL `/ cell`, prefixed name `Xinv_1 … inv`, undefined subckt, too many/few nodes, self-instance | placeholder ports `1..k`, instance names, messages | SPICE subcircuit calls and placeholders |
| NG-READ-08 | lvs-netlist-input | `.include` relative and absolute, `.global` before/after use, `*.GLOBAL`, `.param` used in `W='2*wp'` | resulting nets/globals, resolved property values | Globals, includes and parameters |
| NG-READ-09 | lvs-netlist-input | Verilog read first (instancing `inv` with named pins), then SPICE `.subckt inv` with different pin order | `Verilog placeholder inv replaced by SPICE definition`, final pin order of instances | SPICE subcircuit definitions; Structural Verilog input |
| NG-READ-10 | lvs-netlist-input | structural Verilog: ANSI/non-ANSI ports, buses, `assign`, concatenation, `` `define ``, `generate for`, `specify` | nets, bus bit names, instance connections | Structural Verilog input |
| NG-READ-11 | lvs-netlist-input | `.sim` with `\| units: 100`, n/p/c/r/e/b records with and without positions | devices, property values (`length`, `width`, `value`) | .sim input |
| NG-READ-12 | lvs-netlist-input | `readlib spice lib.spice`, then a netlist using lib cells; `model blackbox on` then an empty subckt | classes (`model <c>` query) | Library and black-box reads |
| NG-READ-13 | lvs-netlist-input | Magic 8.3 `.ext` with `device mosfet` records read by `readnet ext` | `describe` (no devices) | Legacy .ext input |
| NG-NAME-01 | lvs-netlist-input | SPICE vs SPICE with nets `Vdd`/`VDD`, `d[3]`/`D<3>` | match result | Name matching and case sensitivity |
| NG-NAME-02 | lvs-netlist-input | Verilog vs SPICE with `Vdd`/`VDD`; escaped `\a[1] ` vs `a[1]` | match result, warning text | Name matching and case sensitivity |
| NG-NAME-03 | lvs-netlist-input | net names containing bytes ≥ 0x80 (UTF-8) | match result (Q-LVS-3) | Name matching and case sensitivity |
| NG-SET-01 | lvs-setup-file | setup with syntax error on line 3, unknown cell on line 7, multi-line `foreach` | stderr `Error setup.tcl:N (ignoring), …`, warning line | Setup file evaluation |
| NG-SET-02 | lvs-setup-file | `lvs` with setup `""`, `nosetup`, missing `foo.tcl` | console text, whether comparison ran | Setup file evaluation |
| NG-SET-03 | lvs-setup-file | each cell-reference form (`-circuit1 x`, `{x 0}`, `{0 x}`, `{file x}`, `{* x}`, `-current`, bad forms) with `property` | effects, error texts | Cell reference syntax |
| NG-SET-04 | lvs-setup-file | `permute`, `permute default`, `permute capacitors`, `permute x 1 2`, `permute forget x 1 2`, missing pin | messages; match of swapped pins | permute command; Permutable pins in matching |
| NG-SET-05 | lvs-setup-file | `property default` then `property <fet>` / `<res>` / `<cap>` query | key/type/tolerance lists, combination flags | property default |
| NG-SET-06 | lvs-setup-file | `property c add w`, `{nf integer}`, `{w 0.02}`, `{m integer 1}`, `{model string 3}`, duplicate add | `property c` list | property add and type declarations |
| NG-SET-07 | lvs-setup-file | `property c tolerance {w inf} {l 0.05}`, `delete mult`, `remove` (all), bad pair | `property c` list; match effect | property remove, tolerance and associate |
| NG-SET-08 | lvs-setup-file | sky130-style `series enable`, `series {w critical}`, `series {l add}`, `parallel {value par}`, `property parallel none/all/connected/open`, `series none/all`, deprecated `merge` | combination results on test circuits | property series and parallel controls |
| NG-SET-09 | lvs-setup-file | `equate classes` plain, `-unique`, 6-word pin-list form (valid and each error) | messages, matching | equate classes |
| NG-SET-10 | lvs-setup-file | `ignore class` fill cells, `ignore shorted` on a decap tied to one net | device counts | ignore command |
| NG-SET-11 | lvs-setup-file | `model x resistor` on 2- and 3-port cells, wrong port count, `model x copy`, `model blackbox` query | `model x` result, errors | model command |
| NG-SET-12 | lvs-setup-file | `global top VDD*`, `convert inv` | return count, ports of `inv` | global and convert commands |
| NG-SET-13 | lvs-setup-file | `format 30`, `format 50 30`, `format 0`, `format` | returned widths, comp.out line widths | Query and output commands available to setup files; Two-column layout |
| NG-ALG-01 | lvs-comparison-algorithm | identical inverters (no setup) | comp.out, JSON | Initial partition; Match verification; Final result |
| NG-ALG-02 | lvs-comparison-algorithm | layout with an extra nmos | comp.out device/net fragments, final result | Partition legality; Device mismatch report |
| NG-ALG-03 | lvs-comparison-algorithm | NAND2 with gate inputs swapped between two NANDs | net mismatch fragments, `Netlists do not match.` | Iterative refinement; Net mismatch report |
| NG-ALG-04 | lvs-comparison-algorithm | four identical parallel inverters, `property parallel none` | `Resolving symmetries …` lines, final result | Symmetry resolution |
| NG-ALG-05 | lvs-comparison-algorithm | symmetric pins A/B of a NAND resolved by name; then with A/B renamed in one netlist | pairing, result | Symmetry resolution |
| NG-ALG-06 | lvs-comparison-algorithm | extra disconnected port `TEST` in layout top | `uniquely with port errors`, final result | Match verification |
| NG-ALG-07 | lvs-comparison-algorithm | manual: `compare`, `iterate` ×3, `verify`, `equate nodes`, `equate elements`, `restart`, `run converge`, `verify equivalent/unique/only` | return values, messages | verify command; Forced equivalences; Reset and stepping commands |
| NG-RED-01 | lvs-device-reduction | 4 parallel fingers vs 1 device with `M=4` (non-top cell) | `Merged 3 parallel devices.`, summary `(4->1)` | Parallel combination; Merged-device counts in the summary |
| NG-RED-02 | lvs-device-reduction | source/drain-swapped parallel devices | merge count | Parallel combination |
| NG-RED-03 | lvs-device-reduction | resistor chain of 3 vs single resistor (sum), port on middle node variant | `Merged … series devices.`, property result | Series combination |
| NG-RED-04 | lvs-device-reduction | series-then-parallel nested network (2×2 resistors) | merge messages per pass | Reduction schedule |
| NG-RED-05 | lvs-device-reduction | open (no-connect) drains on parallel fingers in non-top and top cells; `property parallel connected` | merge counts | Parallel combination (Q-LVS-26) |
| NG-RED-06 | lvs-device-reduction | schematic `R1 a b 0` vs layout with a=b merged | `Removing zero-valued device …` | Zero-valued device removal |
| NG-PROP-01 | lvs-property-matching | W differs by 0.4% and by 5%, tolerance 0.01 | property block lines | Tolerance rules |
| NG-PROP-02 | lvs-property-matching | integer `nf` mismatch; string `model` exact and `{model string 3}` | report lines | Tolerance rules |
| NG-PROP-03 | lvs-property-matching | `M=1` vs missing M; `M=2` vs missing M; property only in one netlist | match / report lines | Missing properties |
| NG-PROP-04 | lvs-property-matching | W given as `1u` vs `1e-6` vs `1` (type promotion) | match result | Value types and promotion |
| NG-PROP-05 | lvs-property-matching | fingers {W=1}×2 vs {W=2}, with `{w add}{l critical}` and with `property default` | match vs property error | Series/parallel network reconciliation |
| NG-PROP-06 | lvs-property-matching | `as`/`ad` associated to source/drain, flipped device | match result | Pin-associated properties |
| NG-PROP-07 | lvs-property-matching | values 0 vs 0, 1 vs −1, −1 vs −2 (Q-LVS-7) | match result | Tolerance rules |
| NG-PROP-08 | lvs-property-matching | unresolved expression property | `(unresolved expressions.)` | Tolerance rules |
| NG-PROP-09 | lvs-property-matching | `property topology strict` with S>1 and M>1 records | result | Strict and relaxed topology |
| NG-PROP-10 | lvs-property-matching | parallel records where one lacks a double property with default (Q-LVS-18) | result | Series/parallel network reconciliation |
| NG-PROP-11 | lvs-property-matching | `property x derive area w l` | `property x` list, match on area | property topology and derive |
| NG-PROP-12 | lvs-property-matching | parallel nmos with no-connect drains in circuit 1, tied drains in circuit 2 | `Parallelized instances disagree on pin connections.` with `(1)` and `(0)` (OI-4) | When properties are checked |
| NG-HIER-01 | lvs-hierarchy | top→mid→inv in both netlists | queue order in log, per-pair blocks | Compare queue construction; lvs per-pair flow |
| NG-HIER-02 | lvs-hierarchy | layout-only wrapper cell `filler_x` | `Flattening unmatched subcell …` | Preparing a cell pair |
| NG-HIER-03 | lvs-hierarchy | layout `top` with 2 `pair` (each 2 inv) vs schematic `top` with 4 inv | `… makes a better match` | Pre-match flattening |
| NG-HIER-04 | lvs-hierarchy | mismatched `nand2` subcell; same with `-noflatten={nand2}` | flatten lines, final result lists | lvs per-pair flow; Black boxes and flattening prohibitions |
| NG-HIER-05 | lvs-hierarchy | `equate classes` for prefixed layout cells (`XY_inv`↔`inv`) | queue, result | Compare queue construction |
| NG-HIER-06 | lvs-hierarchy | `-blackbox` with empty `adc` subckt in both; one-sided empty | messages, pin table | Black boxes and flattening prohibitions |
| NG-HIER-07 | lvs-hierarchy | duplicate pins (same name) and shorted ports (`Y1`,`Y2`) | console messages, matching | Duplicate and shorted pins |
| NG-HIER-08 | lvs-hierarchy | flattened net names `/x1/n1` visible in mismatch report | fragment net names | Flattening semantics |
| NG-HIER-09 | lvs-hierarchy | global VDD in subcells, ports elsewhere | conversion, match | Preparing a cell pair |
| NG-HIER-10 | lvs-hierarchy | `-noflatten={nand.*}` with a mismatched `nand2` | console only: whether the list takes a pattern (no `comp.out`) | Black boxes and flattening prohibitions |
| NG-HIER-11 | lvs-hierarchy | `-noflatten=<file>` with a `#` comment line and `nand2` | black-boxed `nand2` (file form) | Black boxes and flattening prohibitions |
| NG-HIER-12 | lvs-hierarchy | `-noflatten={and2}` with a mismatched `nand2` | `nand2` flattened or kept (anchoring) | Black boxes and flattening prohibitions |
| NG-HIER-13 | lvs-hierarchy | layout-only `sub w=1` with `cdev v='w*2'`, called `w=3`, vs flat `cdev v=6` | match or property error (expressions evaluated with instance parameters) | Flattening semantics |
| NG-PIN-01 | lvs-hierarchy | port order differs (`Y A VDD VSS` vs `A Y VSS VDD`) | pin table, `Cell pin lists are equivalent.` | Pin matching |
| NG-PIN-02 | lvs-hierarchy | schematic top has connected `EN` missing in layout | pin table, `Top level cell failed pin matching.` | Pin matching; Final result |
| NG-PIN-03 | lvs-hierarchy | subcell pin missing in layout (proxy pin) | `altered to match`, parent result | Pin matching |
| NG-PIN-04 | lvs-hierarchy | pins named `VDD!`, `\A ` vs `A` | pin table | Pin matching |
| NG-PIN-05 | lvs-hierarchy | port net class with unequal port counts | `Port connection errors found:` block | Pin matching |
| NG-PIN-06 | lvs-hierarchy | non-placeholder cell with array pin `a[0]` vs `a` (Q-LVS-24) | pin table | Pin matching |
| NG-PIN-07 | lvs-hierarchy | mismatched `sub` kept by `-noflatten={sub}`, ports in another order | forced pin table by name | Pin matching; Black boxes and flattening prohibitions |
| NG-PIN-08 | lvs-hierarchy | connected subcell port `C` in the layout only | `proxyC` in circuit 2, parent result | Pin matching |
| NG-PIN-09 | lvs-hierarchy | connected subcell port `C` in the schematic only | `proxyC` in circuit 1, parent result | Pin matching |
| NG-REP-01 | lvs-reports | NG-ALG-01 inputs with `-json` and log `comp.out`; log `comp` | exact JSON bytes; JSON file name | JSON file; Structured list result |
| NG-REP-02 | lvs-reports | NG-ALG-02 inputs with `-json` | `badnets`/`badelements` JSON | JSON file |
| NG-REP-03 | lvs-reports | NG-PROP-01 inputs with `-json` | `properties` JSON | JSON file |
| NG-REP-04 | lvs-reports | net/cell names containing `%` and `"` (Q-LVS-12, Q-LVS-13) | comp.out, JSON validity | Two-column layout; JSON file |
| NG-REP-05 | lvs-reports | `log file x.log; log start; log put hello; log echo off; log end`; error cases | file contents, messages | Log and console routing |
| NG-PDK-01 | lvs-hierarchy | sky130A `sky130A_setup.tcl`, Magic-extracted `inv` (`ext2spice lvs`) vs xschem netlist | full comp.out, JSON | all lvs-* (integration) |
| NG-PDK-02 | lvs-hierarchy | gf180mcuD setup, standard-cell block with fill/decap cells | full comp.out | ignore command; Compare queue construction |
| NG-PDK-03 | lvs-hierarchy | `ihp-sg13g2_setup.tcl` (Q-LVS-31), resistor/capacitor PCells with series/parallel segments | full comp.out | Series/parallel network reconciliation |
| NG-CMD-01 | lvs-command | `lvs -layout sky130_fd_sc_hd__inv_1` vs netgen on Magic's `ext2spice lvs` netlist of the same cell (M9 R9: the capture image runs Magic, then netgen) against a Hefesto-authored schematic netlist, `sky130A_setup.tcl` | equality of result and canonical comp.out | Layout netlist from extraction |

## As authored (M9 R3, task 3.5)

Written by the LVS implementation team (branch `m9-round3-lvsinput`) from the specs only, with `tools/golden/authoring/lvs_cases.py`; rerun it after editing a case. Each case is `cases/<ID>/` with `case.toml` (tool `netgen`, `provenance`, requirement tags of its capability) and `input/`:
- `input/run.tcl` is what the capture runs (`netgen -batch source input/run.tcl` in `/work`): each command is wrapped in `catch` and prints `[<n>] code <c>: <value>`, so returned values are on stdout and an error never stops the script; it ends with `exit 0`.
- Outputs: stdout, stderr and the exit status (`bytes`), plus `comp.out` and, with `-json`, `comp.json` (`lvs-canonical`) when the case runs `lvs`; NG-REP-01 and NG-REP-05 also keep the log files they write.
- Replay runs the same script through `hefesto-cli` once the `lvs` command exists (`requires_commands = ["lvs"]`).

Differences from the table above:
- NG-PROP-11 is tagged `lvs-setup-file` ("property topology and derive" is a heading of that capability).
- Requirement names of other capabilities were dropped from NG-ALG-01..03 (Final result, Device mismatch report, Net mismatch report), NG-SET-04 (Permutable pins in matching) and NG-SET-13 (Two-column layout): a case carries one capability.
- NG-PDK-01 compares a hand-written netlist in the shape of an `ext2spice lvs` netlist (not one extracted by Magic) with a schematic-style netlist; NG-PDK-02 and -03 use small hand-written blocks with the PDK device names. Their setup file is staged unmodified from the pinned data set (`sky130-xschem`, `gf180mcu-netgen`, `ihp-netgen`).
- Left out after the first capture (run 46050777576), because netgen 1.5.327 crashed (exit 139): `ignore <unknown keyword>` in NG-SET-10 (Q-LVS-22's uninitialised option index; with it, the wildcard form `ignore shorted {* decap}` also crashed in run 46054592794, so NG-SET-10 names each circuit), and a stray `.ends` before any definition in NG-READ-04 (now after the first definition). Hefesto's behaviour for both is covered by unit tests. NG-REP-05 compares only the console streams (netgen wrote no `x.log` in `/work`).
- NG-REP-04 uses `%%` in net names only: netgen writes report names through printf (Q-LVS-12), and the first `%x` in a cell name printed an address that changed between captures. Hefesto writes names literally, so its `comp.out` differs from netgen's there by design (Q-LVS-12 fix).
- Cases that run `lvs` more than once separate the runs with `reset`, which netgen 1.5.327 does not have: its line records `invalid command name "reset"` and the next `lvs` reads its netlists again, as the captures show. Replay must give the same error.
- The stdout comparison masks netgen's banner time (`regex:compiled on ...`).
- Capture-blocked: NG-SET-10, because netgen 1.5.327 still exits 139 on its `ignore` commands with the wildcard and the unknown keyword removed (run 46058187767); NG-PDK-02 and -03 until `tools/golden/goldenlib/external.py` accepts the `gf180mcu-netgen` and `ihp-netgen` sets. NG-CMD-01 was blocked until M9 R9, when its driver (`input/run.sh`) has Magic write `inv_ext.spice` for the sky130 `inv_1` cell before netgen runs; Hefesto replays `input/replay.tcl` (`lvs -layout`).

## Replay (M9 R4, LVS implementation team)

`tools/golden/replay.py` runs each captured case through `hefesto-cli --no-log {input}/run.tcl`. The LVS block of `tests/golden/deviations.toml` (written by `lvs_cases.py`) lists per case only the outputs that do not replay yet.

**Replays and is compared** (`lvs-canonical`): `comp.out` of NG-ALG-01, -02, -03, -05, -06, NG-HIER-01, -02, -03, -05, -09, NG-NAME-01, NG-PIN-01, -06, NG-PROP-01, -02, -03, -04, -08, -09, NG-RED-01, -02, -06, NG-REP-01, -02, -03, NG-SET-01, -02, -04, and `comp.json` of NG-ALG-01 and NG-REP-01.

**Still deferred, every case:** stdout, stderr and the exit status. `hefesto-cli` does not print netgen's banner or its `Warning: netgen command ...` lines, writes its own startup line to stderr, does not offer the netgen commands other than `lvs` at top level (`readnet`, `compare`, `property`, ...), and refuses `exit` in the script sandbox (exit status 1). These belong to LVSCMD (task 12.1, the `netgen` namespace of D-34) and to `src/cli` (the quit status, M8 round 8). The cases without `comp.out` (NG-READ-*, NG-SET-03, -05, -06, -07, -11, -12, NG-ALG-07, NG-REP-05) therefore stay deferred whole.

**Still deferred, per output** (reason in each entry):
- The second `lvs` run of a script reads the netlists again in netgen (files 2 and 3, after its failed `reset`): NG-HIER-04, -06, NG-PROP-05, -07, NG-RED-03, -05.
- Structural Verilog (task 6.3): NG-NAME-02, NG-PIN-04.
- Spec versus capture, asked of the LVS spec team: NG-NAME-03 (the binary-input rule), NG-PROP-06 (pin-associated `as`/`ad`), NG-HIER-07 (shorted ports after zero-valued removal), NG-HIER-08 (record order of a series merge after a parallel merge).
- Not matched yet: NG-ALG-04 (symmetry verdict), NG-PIN-02 (fragment grouping, R3-9), NG-PIN-03, -05 (pin matching and the per-pair flow), NG-PROP-10, NG-SET-08 (pre-match flattening, Q-LVS-11), NG-PROP-11 (`property derive`), NG-RED-04 (Q-LVS-10 failure path), NG-REP-02, -03 `comp.json` (pin order and JSON value text), NG-SET-09 (`equate classes` pin-list form).

**Decided:** NG-SET-13 (`format 0`, Q-LVS-16; R3-10 e) and NG-REP-04 (names written literally, Q-LVS-12; valid JSON, Q-LVS-13).

NG-SET-10 stays capture-blocked (NG-CMD-01: captured in M9 R9). M9 R15: re-authored and no longer capture-blocked (see "Re-authored in M9 R15" below).

## Added in M9 R6 (LVSFLOW, LVS implementation team)

NG-HIER-10..13, NG-PIN-07..09 and NG-PROP-12 were written from the specs only by `lvs_cases.py` (provenance `hefesto`) for the behaviours the LVS spec team could not establish: the `-noflatten` pattern syntax and its file form, flattening with instance parameters, forced pin pairing by name, `proxy<name>` ports, and the `(<flag>)` values of `Parallelized instances disagree on pin connections` (OI-4). Each runs `lvs` once (no `reset`), so its `comp.out` is the only run's.

Captures (netgen 1.5.327): `golden-capture.yml` run 46467964752 (NG-HIER-11..13, NG-PIN-07..09, NG-PROP-12) and run 46475473633 (NG-HIER-10, console only); verified on a fresh image build by run 46536547955. What they establish:
- NG-HIER-10: `-noflatten={nand.*}` matches `nand2` but netgen then looks the entry up as a cell name and `lvs` fails with `No such cell or bad file number!` (no `comp.out`). NG-HIER-12: `{and2}` does not match `nand2` (anchored). NG-HIER-11: the file form with a `#` line works.
- NG-HIER-13: `flatten` does not evaluate `v='w*2'` with the instance's `w=3`; the subcircuit default `w=1` gives 2.
- NG-PIN-07: a black-boxed pair is pin-matched by name and logs the placeholder warning twice; the failed-subcell list prints `sub\"(0)\"`.
- NG-PIN-08, -09: the proxy pin added to an instance sits on a new parent net `dummy_<n>`; a circuit-2 port on a net partnered with a circuit-1 net without a port shows `(no pin, node is <net1>)`.
- NG-PROP-12: the OI-4 flags are `(1)` for no connects and `(0)` for tied pins.

Replay after M9 R6 (LVSFLOW): `comp.out` of NG-HIER-11, NG-PIN-03, -07, NG-PROP-10 and NG-SET-08 now replays and is compared; NG-PDK-01 (both outputs) replays on the ci.yml legs that stage the sky130-xschem set. Still deferred, with the reason in `lvs_cases.py`: NG-HIER-07 (lvs/reduce), NG-HIER-12, NG-PIN-02, -05 (pin matching of a pair that is not equivalent needs lvs/cmp's class partition), NG-HIER-13 (`property add` default tolerance, lvs/setup), NG-PIN-08 (lvs/cmp), NG-PIN-09, NG-PROP-12 (lvs/prop), NG-REP-02, -03 `comp.json` (property values, lvs/hier/fragments.cpp), NG-PDK-02, -03 (no ci.yml leg stages their sets).

## Added in M9 R8 (LVSCORE, LVS implementation team)

Written from the specs only by `lvs_cases.py` (`r8_cases()`, provenance `hefesto`) for the round-7 capture-case proposals P7-1..P7-12 of `docs/decisions/m9-decision-table.md`, R6-28 and the round-4/6 items the spec team could not establish. Each runs `lvs` at most once, so its `comp.out` is the only run's.

| ID | capability | input description (tech, layout, commands) | what to capture | requirement(s) covered |
|---|---|---|---|---|
| NG-PROP-13 | lvs-property-matching | `R1 1k` in series with the parallel pair `2k`, `3k` against one `1k` (P7-1, R6-3) | `circuit2:` value | Series/parallel network reconciliation |
| NG-PROP-14 | lvs-property-matching | the parallel pair `2k`, `3k` before the series `1k` (P7-1, R6-3) | `circuit2:` value | Series/parallel network reconciliation |
| NG-PROP-15 | lvs-property-matching | two parallel pairs (`1k`, `2k`; `3k`, `6k`) in series (P7-1, R6-3) | `circuit2:` value | Series/parallel network reconciliation |
| NG-RED-07 | lvs-device-reduction | NG-RED-04 with one branch `1k`, `2k`, `property default` (P7-2, R6-5) | network dump, compared values | Reduction schedule |
| NG-PROP-16 | lvs-property-matching | NG-PROP-06's setup, only `AS` differing, no flip (P7-3, R6-4) | detail lines | Pin-associated properties |
| NG-PROP-17 | lvs-property-matching | NG-PROP-06's flip without `associate` (P7-3, R6-4) | detail lines | Pin-associated properties |
| NG-PROP-18 | lvs-property-matching | NG-PROP-12 with the circuits swapped (R3-7 d, OI-4) | `(<flag>)` per circuit | When properties are checked |
| NG-SET-14 | lvs-setup-file | pin-list `equate classes`, one-entry lists, same order, non-empty cells (P7-4, R6-7) | pin table, `ports` | equate classes |
| NG-SET-15 | lvs-setup-file | the same with swapped order (P7-4, R6-7) | pin table, `ports` | equate classes |
| NG-SET-16 | lvs-setup-file | the same with `{name index}` entries (P7-4, R6-7) | pin table, `ports` | equate classes |
| NG-SET-17 | lvs-setup-file | `parallel {value add}` then `{value par}` on `1k` ∥ `3k` (P7-5) | compared value | property series and parallel controls |
| NG-SET-18 | lvs-setup-file | the reverse order (P7-5) | compared value | property series and parallel controls |
| NG-SET-19 | lvs-setup-file | `permute default` with a resistor-class subcircuit lacking `end_b` (P7-6) | messages, permutation | permute command |
| NG-ALG-08 | lvs-comparison-algorithm | `equate nodes`/`equate elements` in a setup file (P7-7) | stdout, stderr, `Error` lines | Forced equivalences |
| NG-NAME-04 | lvs-netlist-input | unknown card with a mostly non-ASCII first token; a net name of the same bytes (P7-8, R6-1) | `appears to be binary`, where reading stops | SPICE lexical structure |
| NG-READ-14 | lvs-netlist-input | `p=x"1 + 2"` and `q=y'1 + 2'` on calls (P7-9) | the parameter token | SPICE lexical structure |
| NG-HIER-14 | lvs-hierarchy | NG-PROP-10 with the files swapped (P7-10) | the `Verify:  cell <c>` name | Final result |
| NG-HIER-15 | lvs-hierarchy | NG-PROP-10 after `readnet` of a third file (P7-10) | the `Verify:  cell <c>` name | Final result |
| NG-HIER-16 | lvs-hierarchy | subcell pair where only circuit 2 has no devices (P7-11) | summary, `Netlists` line | lvs per-pair flow |
| NG-HIER-17 | lvs-hierarchy | NG-HIER-07 with the ports in the order `Y2 Y1` (P7-12) | `Pins … are shorted` order | Duplicate and shorted pins |
| NG-HIER-18 | lvs-hierarchy | setup `flatten class` on a cell with an expression property | the compared value | Flattening semantics |
| NG-PIN-10 | lvs-hierarchy | forced pin pairing by name, one name without a partner | pin table | Pin matching; Black boxes and flattening prohibitions |
| NG-REP-06 | lvs-reports | two series-merged resistors against one, `-json` (R6-28) | merged `M` in `comp.json` | JSON file |
| NG-REP-07 | lvs-reports | NG-REP-04 without `%` in the names | pin table, JSON pins | Device mismatch report; JSON file |
| NG-REP-08 | lvs-reports | two series-merged resistors against one of another value, `-json` (R6-28; NG-REP-06 matched, so its JSON lists no properties) | merged `M` and value in `properties` | JSON file |
| NG-ALG-09 | lvs-comparison-algorithm | `print`, `exhaustive`, `symmetries`, `automorphisms`, `matching` and `reinitialize` at the console, before and after `compare` of a cell with symmetric nets (M9 R14, task 12.1) | messages, return values, the reset | Reset and stepping commands |

Captures (netgen 1.5.327): `golden-capture.yml` run 46793954631 (the 24 cases above NG-REP-08) and run 46797821327 (NG-REP-08); verified on a fresh image build by run 46797836174 (24 of 24 match) and run 46799331551 (NG-REP-08). What they establish is recorded under task 3.8 in `openspec/changes/m9-lvs-simulation/tasks.md` (round 8). Replay after M9 R8: `comp.out` of NG-PROP-13..15, NG-SET-14, -15, -17..19, NG-ALG-08, NG-HIER-14, NG-REP-06 (and its `comp.json`), NG-REP-08, and of NG-PROP-06, -12, -18 replays and is compared; the other new outputs are in `COMP_DEFERRED` with a reason each, NG-HIER-17 (R6-25) and NG-REP-07 `comp.json` (Q-LVS-13) in `COMP_DECIDED`.

## Console replay (M9 R9, LVSCMD, LVS implementation team)

Every NG case replays through `hefesto-cli --netgen --no-log {input}/run.tcl` (lvs-command "netgen command namespace": netgen's banner with `netgen-compat` ON, bare console text with the run's output on stdout and warnings and errors on stderr, no result echo, `exit <n>`). The exit status of every captured case and the stderr of all but the cases in `lvs_cases.py` `STDERR_DEFERRED` replay; stdout stays deferred for every case (`DEFERRAL_REASON`: console texts written by lvs/hier, lvs/report, lvs/setup and lvs/read, and the netgen commands other than `lvs` at top level). NG-CMD-01 was captured by `golden-capture.yml` run 46934124974 (Magic extracts `sky130_fd_sc_hd__inv_1`, netgen compares it with the Hefesto-authored schematic netlist: `Circuits match uniquely.`); Hefesto's `lvs -layout` replay gives the same canonical `comp.out`, stderr and exit status.
## Added in M9 R9 (CORE, LVS implementation team)

Written from the specs only by `lvs_cases.py` (`r9_cases()`, provenance `hefesto`) for the capture proposal P8-4 of `docs/decisions/m9-decision-table.md` (R8-3: the value `netgen-compat` ON compares when a merged network's partner is a series chain or a parallel pair). Each runs `lvs` once.

| ID | capability | input description (tech, layout, commands) | what to capture | requirement(s) covered |
|---|---|---|---|---|
| NG-PROP-19 | lvs-property-matching | series chain `1k` + `1k` (circuit 1) against the parallel pair `3k`, `6k` (P8-4, R8-3) | both compared values | Series/parallel network reconciliation |
| NG-PROP-20 | lvs-property-matching | NG-PROP-19 with the circuits swapped (P8-4, R8-3) | both compared values | Series/parallel network reconciliation |
| NG-PROP-21 | lvs-property-matching | NG-HIER-08 flat: chain `1k` + `1k` against `1k` in series with `2k` ∥ `1k` (P8-4, R8-3) | both compared values | Series/parallel network reconciliation |
| NG-PROP-22 | lvs-property-matching | NG-PROP-21 with the parallel pair first (P8-4, R8-3) | both compared values | Series/parallel network reconciliation |
| NG-PROP-23 | lvs-property-matching | two series chains `1k` + `1k` against `1k` + `3k` (P8-4, R8-3) | both compared values | Series/parallel network reconciliation |

Captures (netgen 1.5.327): `golden-capture.yml` run 46933453545 (NG-PROP-19..23); verified with NG-HIER-08 by run 46935431578. Each agrees with R8-3 (A): against a partner that is a series chain every record is summed (NG-PROP-19, -20: 9000 against 2000; NG-PROP-21, -22, -23: 4000 against 2000). Replay after M9 R9: the `comp.out` of NG-PROP-19..23 and of NG-HIER-08 (left `COMP_DEFERRED`) replays and is compared.

## Added in M9 R10 (LVS implementation team)

Written from the specs only by `lvs_cases.py` (`r10_cases()`, provenance `hefesto`): the NG-RED-04 variants that decision table row R6-5 asks for (the reconciliation order of `netgen-compat` ON for a 2x2 resistor network against one resistor; NG-RED-04 "capture with tolerance 100 %"). Each runs `lvs` once with a setup file.

| ID | capability | input description (tech, layout, commands) | what to capture | requirement(s) covered |
|---|---|---|---|---|
| NG-RED-08 | lvs-device-reduction | NG-RED-04's 2x2 network against one `1k`, `property default` and `property {* r} tolerance {value 1.0}` (R6-5) | whether the property error remains; compared values | Reduction schedule |
| NG-RED-09 | lvs-device-reduction | NG-RED-04's 2x2 network against one `1k`, `property default` and `property parallel none` (R6-5) | series merges alone; compared values | Reduction schedule |

## Console replay (M9 R10, LVS implementation team)

`stdout.txt` of every NG case compares through `lvs-canonical` (`tools/golden/compare/lvs_canonical.py` rule 6): the console's `Contents of circuit N:` class lists and the setup's `No property` lines are in netgen's hash order, which Q-LVS-2 does not copy, so those runs compare as sets and every other line byte for byte. The cases whose stdout still differs are listed with their reason in `lvs_cases.py` `STDOUT_DEFERRED`.

## Re-authored in M9 R15 (LVS implementation team)

NG-SET-10: `golden-capture.yml` run 51986905993 captured each `ignore` line of the case on its own (probe cases on branch `m9-round15-lvs-probe`, not committed): netgen 1.5.327 exits 139 on `ignore shorted "-circuit1 decap"` (which removes circuit 1's shorted `X3 vss vss decap`), alone, with the other lines and as `ignore shorted decap`; `ignore class "-circuit1 fill_2"`, `ignore shorted "-circuit2 decap"` and the one-word `ignore decap` complete. The case keeps those three lines (decision row R15-LVS-6) and is captured by `golden-capture.yml` run 51994601620 (exit 0) and replays.

## Added in M9 R16 (LVS implementation team)

Written from the specs only by `lvs_cases.py` (`r16_cases()`, provenance `hefesto`): six of the fourteen probe variants of NG-PIN-08, -09 and NG-PROP-05 that `golden-capture.yml` run 52021737409 captured on a temporary branch (deleted) to settle decision rows R16-LVS-1 to -3 of `docs/decisions/m9-decision-table.md`. Each case runs `lvs` once (NG-PROP-24, -25: twice, on the kept databases).

| ID | capability | input description (tech, layout, commands) | what to capture | requirement(s) covered |
|---|---|---|---|---|
| NG-PIN-11 | lvs-hierarchy | NG-PIN-08 with circuit 2's dangling resistor first (R16-LVS-2) | resolution stages, pin table | Pin matching |
| NG-PIN-12 | lvs-hierarchy | NG-PIN-09 with circuit 1's dangling net on the resistor's first pin (R16-LVS-1) | pin-connection lines | Pin matching |
| NG-PIN-13 | lvs-hierarchy | a dangling resistor in both circuits, second in circuit 1 and first in circuit 2 (R16-LVS-2) | resolution stages, no pin-connection error | Pin matching |
| NG-PIN-14 | lvs-hierarchy | NG-PIN-09's files compared at `sub`, a top cell (R16-LVS-1) | pin-connection lines | Pin matching |
| NG-PROP-24 | lvs-property-matching | fingers `W=1u` x2 against `W=3u` with `{W add}{L critical}`, then `property default` on the kept databases (R16-LVS-3) | the second run's summary and values | Series/parallel network reconciliation |
| NG-PROP-25 | lvs-property-matching | NG-PROP-05 with the circuits swapped (R16-LVS-3) | the second run's summary | Series/parallel network reconciliation |

Captures (netgen 1.5.327): `golden-capture.yml` run 52029305238 (NG-PIN-11..14, NG-PROP-24, -25); each replays through `hefesto-cli --netgen` (all outputs) with R16-LVS-1 to -3.
