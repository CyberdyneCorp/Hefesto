# Changelog

User-visible changes to Hefesto, newest first. Milestone details live in
`openspec/changes/` and `docs/roadmap.md`; this file lists what a user of a
release notices.

## Unreleased (M13 tapeout round 4, 2026-12-31)

### Added

- Native fill (`fillgen run`) for IHP SG13G2 and GF180MCU, not yet checked with the KLayout decks. The GF180MCU top metal is not filled yet, so its density rule MT.3 can still fail.
- `shuttle export` fills the layout when the program requires it.
- The settings `tapeout.fill.max-shapes` and `tapeout.fill.recipes`.
- `hefesto-cli --signoff --pdk <variant>`. Without it, and in `signoff run` without `-pdk`, a run uses the profile's first installed variant.
- `signoff run` knows whether the fill is current in a file that `gds write` wrote in the same session.

### Changed

- With a fill generator available, standard-cell fillers no longer pass the shuttle fill step, and stale fill stops the export (TAPEOUT-SHUTTLE-332), draft exports included. Fill made by another tool counts as stale.
- The IHP window density rules fail at exactly their bound, as the PDK's deck does.
- Density rules that are not measured are reported as "not measured", without a pass.

### Fixed

- `fillgen run <layout>` on an edited cell read from GDS writes its output beside the layout.
- sky130 fill made from the open session, and fill made by `shuttle export`, is written on the recipe's layers (x/99, or x/28 on request) instead of always x/28. Only `fillgen run <layout>.mag` keeps the PDK's own `.mag` style.
- Known limit: the sky130 li1 fill blockage (67/10) is not a layer of the editing technology, so reading a GDS file drops it with an error, and fill made from the session can then cover that area with li1 fill.
- `density report` no longer shows a closed session's report.
- `hefesto-cli --shuttle` uses the real seal-ring and fill steps.

## Unreleased (M10 reliability round 4, 2026-12-31)

### Added

- `irdrop -source cosim -prepare` writes the supply networks into the testbench's design, runs the job and reads the node voltages.
- Device-current maps for sky130A/B, sg13g2 and gf180mcuA-D are bundled. They are not yet checked against a reference simulation (REL-IR-15).
- EM and IR runs store branch currents and shortened time series in the run folder. The `ir.current` data set, the time cursor and "show current" use them; runs made before this still open and say the data is not stored.
- Reliability data sets, the heat map with PNG export, the violation list, notes and cross-probing work without the desktop; the desktop screens are not there yet.
- New personal setting `reliability.review-author`, the name written in review notes. It is empty by default and is never filled from the system or git.
- The sign-off item "Electromigration and IR drop" reads the newest stored runs in `signoff run`, in the Sign-off panel and in `hefesto-cli --signoff`. A missing or stale run is "not run", with the reason.

## Unreleased (M10 layout diff and collaboration round 3, 2026-12-31)

### Added

- A side of `diff` can be a git revision of the cell, read without running anything the repository configures. Scripts, plugins and agents may not use such sides (see `docs/user/git.md`).
- The core and view models refuse to save over a file another program changed, and resolve merge conflicts choice by choice. Not yet available in the desktop.
- Resolving a conflict, or choosing Keep mine when another program changed the file, first copies the file it replaces to the user's state folder (`hefesto/replaced-files`) and says where. Without a copy nothing is written. Hefesto never removes these copies.

### Changed

- Diffs no longer report areas waiting for a design-rule check (`checkpaint`) as layout changes; `--metadata` lists them. They never cause a merge conflict.

## Unreleased (M12 plowing round 2, 2026-12-29)

### Added

- The golden suite holds Magic 8.3.694's outputs for LEG-PL-01..36, captured in CI; each case stays deferred to M12 until the plowing engine replays it.
- No command changes yet: the plowing engine's searches and its first 23 rules are in the core with unit tests, and `plow` keeps answering `CORE-NOTIMPL-015` until the box plow and the write-back land.

## Unreleased (M10 reliability round 3, 2026-12-29)

### Changed

- `irdrop` and `emcheck` run in the background: the desktop shows each phase and can cancel a run (nothing is stored, REL-CMD-004); asking for a second run while one is in progress is refused with REL-CMD-005. Headless runs print only the final `run <id> stored in <folder>` line.
- Analysis networks are cached for the session and reused by later IR and EM runs; an unsaved edit of the analysed hierarchy drops them, and a save caches the new state.
- `irdrop -source cosim -job <id>` reads the supply node voltages of a co-simulation job (`<net>.g<k>`) instead of solving the grid; `-prepare` is accepted but not implemented yet.
- `emcheck` takes its window from the cell's setup file when `-window` is not given.

## Unreleased (M12 plowing round 1, 2026-12-27)

### Added

- `plow` is a command of the layout client: `plow help` prints Magic's option list, and a missing, ambiguous or invalid option prints Magic's error lines. The plowing itself (box and selection plows, the settings, the boundary) answers `CORE-NOTIMPL-015` until the next rounds land it; `help` now lists `plow` as Magic's does.
- The technology's `plowing` section is read: its `fixed`, `covered` and `drag` lists (contacts are always fixed), with Magic's `Malformed line` and `Illegal keyword` messages (`PLOW-TECH-001`); a bad line never fails the load.
- Each DRC style now carries the plowing width and spacing rule tables Magic derives from its `width`, `spacing`, `edge` and `edge4way` rules, rescaled with the grid. With `magic-compat` OFF they keep the style's `scalefactor` and its own rules only (Q-LEGACY-154, -155).
- The golden cases LEG-PL-01..36 (plowing in Magic 8.3.694) are authored for capture in CI; the tutorial cells they use are staged from the pinned Magic checkout, which now includes `doc/tutcells`.

## Unreleased (nightly fuzz findings, 2026-12-28)

### Fixed

- `def write` no longer overflows a 32-bit sum when a pin label's corners lie past 2^30 or the label is wider than 2^31 (a DEF read can produce one): the PINS centre and extents are computed in 64 bits, in both `magic-compat` settings. Labels inside that range write the same numbers as before.
- A maze route (`iroute`) whose style has a route layer far more expensive in one direction than the other (an hCost of 6234256 with a vCost of 1) no longer runs for minutes: one route runs at most 65,536 lazy blockage generations and then ends as an interrupt does, reporting `ROUTE-MZ-009` (Q-LEGACY-153, both settings). Ordinary routes make a few dozen.
- The LibreLane configuration editor reads tabs between the entries of a YAML flow mapping (`{<tab>a: 1}`) as spaces, as PyYAML does; a quote after such a tab no longer turned into part of a key, which made an edit lose a neighbouring value starting with `#`.

## Unreleased (M9 exit integration, 2026-12-27)

### Changed

- The LVS golden cases on the gf180mcuD and IHP sg13g2 setup files (NG-PDK-02, NG-PDK-03) now run in CI and match netgen 1.5.327's output; CI stages the `gf180mcu-netgen` and `ihp-netgen` data sets on the golden legs that stage the xschem sets.
- The simulation golden cases run with the engine on Linux arm64 and macOS arm64 as well as Linux x86_64, compared against the same references within the cross-platform tolerances.

## Unreleased (M9 round 16 (LVS), 2026-12-27)

### Changed

- With `netgen-compat` ON, a device that was not merged in parallel but has a pin on an unconnected internal net in the layout netlist is reported as netgen reports it (`Parallelized instances disagree on pin connections.`, `no connects (1)` against `tied together (0)`); the same net in the schematic only is not an error.
- With `netgen-compat` ON, symmetric devices on an unconnected internal net are told apart by `Resolving symmetries by property value.` in the cases where netgen does so, so the log no longer adds `Resolving symmetries by pin name.` there.
- With `netgen-compat` ON, a second `lvs` at the console on the netlists the first one kept sees each parallel-merged device as one record with the combined values, as netgen does: two `W=1u` fingers combined with `{W add}` compare as one `W=2u` device in the next run.

## Unreleased (M9 Desktop Beta close-out, 2026-12-26)

### Added

- The Desktop Beta flow checks the drawn IHP inverter against the PDK's own `sg13g2_inv_1.sch` (`e2e.beta.ihp.lvs-pdkcell`), staged from the pinned IHP release as the new `ihp-xschem-sc` data set (`scripts/fetch_pdk.py ihp-xschem-sc`).
- The Desktop Beta flow checks a broken schematic too (`e2e.beta.<pdk>.lvs-broken-sch`): the clean inverter layout against a `beta_inv.sch` whose pfet drain is cut from Y must report the mismatch on Y, and the schematic cross-probe of Y must land on Y in that schematic.

## Unreleased (M9 round 15 (LVS), 2026-12-26)

### Changed

- With `netgen-compat` ON, the nets next to an illegal device class are grouped as netgen groups them: a mismatch such as a NAND whose second pmos is driven by the other input now lists `B`, `Y` and `VDD` as one mismatch class, with `A` matched.
- With `netgen-compat` ON, a second `lvs` on the console's kept netlists no longer logs `Circuit 1 cell <c> is a black box; will not flatten Circuit 2` for a black box the first run matched.
- With `netgen-compat` ON, a top pair of cells without devices keeps its pin list when circuit 2 has an unconnected extra pin, and a pin paired with its trailing `!` ignored is shown without it (`VDD` | `VDD`).
- With `netgen-compat` ON, a circuit-1 cell whose every pin was removed by pin matching (an empty cell paired by `equate classes` with no common pin) no longer stays in its parent as an instance without pins.
- With `netgen-compat` ON, `ignore` with too few words prints netgen's usage text `ignore [class] valid_cellname`.

### Fixed

- Flattening no longer adds a subcircuit's unconnected internal nets to the parent's net count.
- Pre-match flattening of a subcircuit present in one circuit only now counts only the child classes present in both circuits, so an extra decap cell in the layout is flattened as netgen does.

## Unreleased (M9 simulation currents and substrate overflow fixes, 2026-12-26)

### Fixed

- **A plot with a device current that holds no points is written, padded with zeros.** A sky130 (BSIM4) run with `.options savecurrents` saves `[is]`, `[ig]` and `[ib]` currents the BSIM4 model cannot report, so they keep no points, in ngspice as in Hefesto; `sim export` and `result.raw` refused that plot (`SIM-RESULT-004`). A vector shorter than its plot is now written padded with zeros and marked ` dims=<length>`, as ngspice's `write` does, in both compatibility modes.
- **Substrate extraction of a huge array no longer overflows.** The isolated-substrate pass computed an array element's offset as a 32-bit product, which wrapped for a step times index past 2^31 and could paint a far element's shield onto the plane; it is now a 64-bit product held to the plane's range, in both modes.

## Unreleased (M9 round 15 (SIM), 2026-12-26)

### Added

- **`sim engine kill <point>`** arms a one-shot worker kill for crash-containment tests: the worker that loads the given run-set point (Monte Carlo sample `k` is point `k + 1` when the run set has a nominal sample) is killed before the point runs, the point fails with `simulation engine terminated`, and the run set goes on with a new worker. `sim engine kill` returns the armed point and `sim engine kill off` disarms it. An engine without a worker process refuses with `SIM-ENGINE-041`.

### Fixed

- **Exported raw files name device currents as ngspice does.** A current that `savecurrents` saves (`@m.xdut.m1000[ib]`) is now written `i(@m.xdut.m1000[ib])` by `sim export`, as ngspice's `write` gives it; before, the name was written bare.

## Unreleased (M9 round 14 (SIM), 2026-12-26)

### Added

- **`sim stats given`** computes the statistics of `sim stats` on values given in the call, without a run set: `values` (mean, deviation, percentiles, capability against a limit, yield and the default histogram bin count), `spec` (a value's specification result and margin), `yield` (the Wilson interval and its half-width of given counts), `corr` (Pearson or Spearman of two lists) and `stop` (the Monte Carlo early-stop checkpoint of given failures). A value `-` has no value.

### Fixed

- **An sg13g2 or gf180mcu deck gets the model library of the devices it uses.** A testbench with, for example, an IHP `rppd` resistor now loads `cornerRES.lib` at the corner's word next to the MOSFET library; before, only the always-used MOSFET library was written and the run failed on the unknown subcircuit. A library is added when a device card of the deck names a subcircuit or model its section defines.
- **`sim engine` lists the OSDI modules the engine was built with.** Its `osdi` value was a fixed `psp103_nqs,r3_cmc,mosvar` whatever the build held; it is now the sorted list of the modules compiled in (the six sg13g2 modules in an IHP-enabled build, empty without them).

## Unreleased (M9 round 14 (LVS), 2026-12-26)

### Added

- **The rest of netgen's interactive commands at the `hefesto-cli --netgen` console:** `exhaustive`, `symmetries`, `matching`, `print` and `reinitialize`.

### Changed

- With `netgen-compat` ON the `hefesto-cli --netgen` console writes its output in Latin-1, as netgen's Tcl channels do, so a UTF-8 net name such as `ééx` prints as the bytes `E9 E9 78`; `comp.out` and `comp.json` keep the bytes as read.
- With `netgen-compat` ON a Verilog read prints `Creating placeholder cell definition for module <m>.` for a module it has not seen defined, and a SPICE definition that replaces the placeholder prints the pin table of `_PLACEHOLDER_` against the definition, as netgen does.
- With `netgen-compat` ON a SPICE call of a subcircuit that uses a global net it has no port for prints `No node '<instance>/<net>' found in current cell '<parent>'` (`LVS-READ-031`), as netgen does.
- `.sim` records without a position are named `<type><k>` per type (`p1`, `c1`), and `contents` lists a record's nets in the order the record names them; with `netgen-compat` ON an `e` record keeps no length and width.
- The parent net of a proxy pin is named after the pin's position in its instance (`dummy_4` for a fourth pin).
- `comp.json` lists the values a property check compared, so a series-merged pair shows its merged value (`"2000.0"` against `"3000.0"`).

### Fixed

- A double quote after a letter (`p=x"1 + 2"`) now opens a quoted string when it is closed later on the line, as the SPICE quote rule states; such a value is an expression, and a string in a `(property type mismatch)` line is printed in double quotes.
- `property <cell> {key tolerance}` without `add` returns an empty result instead of netgen's `bad option` text, as lvs-setup-file states.
- A second `lvs` at the `--netgen` console compares a subcell it matched in the first run against a newly read file's cell of that name, instead of flattening the new cell as unmatched.

## Unreleased (M9 round 13 (SIM), 2026-12-25)

### Added

- **`sim export -unpadded`** writes the `unpadded` flag on a raw file's `Flags:` line, as ngspice's `write` does after `set nopadding`.

### Changed

- **A job keeps every plot of its run.** A deck that runs `op` and then `tran` (or a `.noise` analysis, which makes two plots) now keeps both plots: `sim plots` lists them (`op1 tran1`, named per job as a fresh ngspice names them), `result.raw` and `job.json` hold them all, and `sim export` without `-plot` writes every plot to a raw file and the last plot to a CSV file. Before, a job kept only its last plot.
- **`sim run` imports the deck's `.meas` statements** as the testbench's measurements, so `sim meas eval <job>` returns their values; a form Hefesto does not compute is reported once (`SIM-MEAS-005`).
- **Exported raw files use ngspice's variable names** (lower case; a `tf` plot's vectors as `v(...)`), so an exported `tf` plot equals ngspice's.
- **`xschem simulate` with `xschem-compat` ON** also leaves the run's raw file in the netlist folder as `<schematic>.raw`, where an xschem callback reads it, and `xschem raw list` prints one name per line; at the end of a headless session loaded results are unloaded with xschem's `free_rawfile(): clearing data` line.
- A launcher's `simulate` in an interpreter without the `schematic` command is reported as not supported (it said `not implemented yet: simulate (M9)`).

### Fixed

- **A `.meas` statement ngspice cannot evaluate no longer fails the job.** Its `Error: measure ... failed` line is kept in the log; the run is `completed`.
- **Long run sets hold less memory.** With `-keep none` or `measured`, each point keeps only its scale and measured vectors in memory once it ends (a point of the 1 000-element ladder held about 83 MB until the run set ended).
- `xschem raw_read` and the other `xschem` result commands print their console lines (xschem-compat ON) also when no `schematic` command ran before them in `hefesto-cli`.

## Unreleased (M10: digital flow, round 4)

### Added

- **`hefesto::digital_flow_designs <design>` selects a design.** With a design name the Flow Designs window opens with that design selected, as a click on its row does: a live run of the design is re-attached and its progress window opens, and the result names the run. An unknown name fails with `CMD-USAGE-001`; the other Digital window commands take no argument (Q-DIGITAL-120).
- **The LVS results show the blocks' sign-off evidence.** After an LVS run, the comp.out tab of the LVS results ends with "Block sign-off evidence:" and, for each block placed in the edit cell, its LVS and DRC error counts from the block's metrics ("no sign-off evidence" or "not available" when missing), because black-box comparison checks only the block's pins (task 13.4, Q-DIGITAL-84). Nothing is added when the cell has no block.

### Fixed

- **The desktop app remembers flow installations and consents.** The desktop startup did not load the user preferences file, so LibreLane installations registered in an earlier session were missing and every design asked for consent again after a restart. It now loads the file into the user settings layer as `hefesto-cli` does (Q-DIGITAL-121).

### Changed

- **The nightly fuzz shards may run 240 minutes** (was 150): the fuzz build alone now takes about 80 minutes, and seven of sixteen shards were cancelled with a target still running. Every target still runs 10 minutes.

## Unreleased (M11: MCP server for external agents, round 3)

### Added

- **The MCP server in the desktop app.** The `Agent` menu opens the MCP Server window and the MCP Activity window; `edit` and `run` calls show an approval card above the canvas (Allow once, Allow for this connection, Deny, 120 s), the region an edit touched is highlighted, and a scratch connection's cells are reviewed and applied as one undo step. The `hefesto-bench-mcp-desktop` probe measures the desktop frame time and approval latency.

### Changed

- **`drc_check` without `region` lists the error markers on the cell's edge.** The default region is the cell's bounding box grown by the DRC style's halo (its largest rule distance), so a too-narrow strip at the edge, whose marker lies just outside the box, is listed as well as counted, and the listed errors add up to the reported count (Q-AGENT-47). The equivalent script grows the box the same way. Pass `region` to check a smaller area.
- **The MCP guide covers every tool.** `docs/guides/mcp.md` documents the image tools (defaults, the text line, the 4,096-pixel and 16 MiB limits, `path` needing the edit class), the `lvs`, `simulate`, `route` and `place_block` arguments and results, and walks through fixing the DRC errors of a cell; the README links to it.

### Removed

- **`CORE-NOTIMPL-013` is retired.** No MCP path reports it any more; its row in `docs/diagnostics/codes.md` stays and reads "Retired in M11, never reused".

### Fixed

- **Faster non-Manhattan reads.** Painting a triangle no longer allocates a work stack of its own, so CIF and GDS reads with many 45-degree shapes (and the mask rules that copy them) are faster; the result is unchanged.
- **A degenerate read polygon gives up sooner.** A polygon whose diagonal edges split about once per unit stops after 2^22 + 16 n^2 edge visits (was 2^24 + 16 n^2) and is reported as `non-manhattan polygon.`, as before; real layouts stay far below the bound (security.md M5-S11).
- **Huge cell arrays no longer overflow.** An array read from a file whose step times its element count is past the plane's edge (for example an OASIS or GDS array of three million elements 3000 units apart) used to wrap its element offsets when an edit marked it for DRC or when it was drawn; the offsets now stop at the plane's edge (±1073741820). Arrays that fit on the plane are unchanged (security.md M5-S12).


## Unreleased (M9 round 13, 2026-12-25)

### Added

- **Interactive comparison at the `hefesto-cli --netgen` console:** `compare <cell1> <cell2>`, `iterate`, `run`, `verify`, `restart` and `equate nodes|elements` step through a comparison by hand, as netgen's console does.

### Changed

- With `netgen-compat` ON the SPICE reader reports every warning (no `Too many warnings` cap), prints no `File <f> read with <n> warnings.` summary, and follows the `.ENDS`, parameter-list and self-instance messages with `line number <n> = '<line>'`, as netgen does. With it OFF nothing changes.
- The pin table of a compared pair that is not equivalent pairs the nets of each mismatched class in order, so pins on such nets are listed against each other (with `**Mismatch**` when their names differ) instead of as `(no matching pin)`. With `netgen-compat` ON a pair whose circuit 1 has more nets than circuit 2 gets netgen's empty pin table, and its final result is `Netlists do not match.`.
- `ports` prints `(no pins)` for a cell defined without ports.

## Unreleased (M9 round 12, 2026-12-25)

### Fixed

- **Faster LVS on long flat chains.** The comparison's refinement re-checks only the vertices next to a class that changed and sums net keys only for classes that can still split, so a flat 25 000-inverter chain compares about 7.6 x faster (92 s to 11.5 s on an M3 Pro); results and reports are unchanged.

## Unreleased (M9 round 11, 2026-12-22)

### Added

- **netgen's top-level commands at the `hefesto-cli --netgen` console:** `readnet`, `readlib`, `cells`, `ports`, `property`, `permute`, `equate`, `ignore`, `model`, `global`, `convert`, `flatten`, `format`, `log`, `nodes`, `elements`, `instances`, `contents`, `describe`, `leaves`, `writenet`, `canonical` and `help` work on the session's netlists.
- **Waveform viewer commands and views:** `sim view panel|trace|axis|fit` and `sim cursor a|b` drive the desktop viewer; the viewer's panels and traces are saved in `simulations/<testbench>/views.json`; a running job's points are drawn while it runs; the Run set card shows sweep, corner, Monte Carlo and yield results.
- `pdk import` checks each variant's simulation descriptor (`libs.tech/hefesto/simulation.json`, new code `SIM-DECK-027`).
- The IHP sg13g2 compact models (PSP103 and the others its decks use) are built into the Beta engine and loaded for each IHP job.

### Changed

- `sim export` writes ngspice's `Title:`, `Plotname:`, vector order and `grid=3`, so exported files equal ngspice's `write` output.
- `sim opt` answers `SIM-CMD-016` (not available before M11); `CORE-NOTIMPL-009` is retired.
- A simulation deck may not run `edit`, `aspice`, `rspice`, `gnuplot`, `hardcopy` or `set unixcom`, or redirect output outside its job folder (`SIM-DECK-004`).

### Fixed

- A Monte Carlo process parameter that the deck also assigns itself now varies per sample (before, every sample ran the nominal value).
- A transient that stops with ngspice's `Timestep too small` and `run simulation(s) aborted` lines now ends `failed`, not `completed`.
- A SPICE netlist read that stops at binary input keeps what it read.
- Cell-use index bins no longer overflow for cells about 2e9 units wide (found by `fuzz_def_reader`).

## Unreleased (M9 round 10: Beta exit, 2026-12-05)

### Added

- **Post-layout Beta step.** `e2e.beta.<pdk>.postlayout` simulates the hand-drawn inverter with RC parasitics in its FO4 testbench and checks the delay against the schematic run; the Beta chain runs on Linux and macOS with the simulation engine in CI.
- **LVS and simulation benchmarks** (`bench/lvs`, `bench/sim`, `perf.yml`): LVS instruction counts against netgen, simulation overhead against the standalone ngspice executable's batch wall time on the same deck (Q-SIM-32; ngspice's own analysis time reported for information), Monte Carlo scaling.
- **The simulation worker starts before the first job.** Creating or selecting a testbench starts the session's confined workers in the background, so the first `sim run` does not wait for a worker start; a worker that faults while idle is replaced, and the workers end with the session (Q-SIM-31).

### Fixed

- **The simulation worker is confined further:** on Linux it can no longer open Unix sockets or use io_uring, on Linux and macOS it can signal only itself, and a read-only PDK folder inside the job folder is refused on Linux instead of staying writable.
- A simulation job's result reaches the session and `result.raw` faster: the worker frames copy doubles in bulk and are sent from the engine's arrays with one `writev`, the raw writer fills its binary block in point runs, the job manager takes the vectors instead of copying them, and the job store no longer copies them before writing (`sim-bench` rc1000 overhead 39 % to 11.5 % on the M3 Pro together with the worker start before the first job; the 10 % gate is still not met).
- A large simulation result costs the worker and the session less: the worker writes its vector frames in batches of up to 1 MiB and the session reads them through one buffer (rc1000 on the M3 Pro: 2 450 to 900 voluntary context switches), and on Linux the worker keeps ngspice's vectors on transparent huge pages (glibc malloc tunables in its environment).
- `sim-bench` bounds every hefesto-cli and ngspice run (`--timeout`, default 1800 s; the run and its workers are killed and the bench ends with status 2) and logs each run on stderr; the `perf.yml` job's limit is 180 minutes, as the wall-time reference's three ngspice sweeps took the step past 120.
- The Beta `lvs` step compares with the schematic's LVS netlist (the IHP step no longer reports property errors from simulation-only parameters).
## Unreleased (M13: plugins, round 2)

### Added

- **Plugin test harness.** `hefesto-plugin-test --plugin <root>/<id>/<version> [--tech <file>] <test.tcl | dir>...` loads one plugin with its dependencies and runs each Tcl test file in its own headless session, with `expect_ok`, `expect_error <code>`, `expect_result <value>`, `expect_layout_equal <cell> <golden.mag>` (the first differing line is printed; the `timestamp` line is ignored) and `expect_diagnostics <golden.jsonl>`. `--junit <file>` writes JUnit XML, `--fuzz-importer <format-id> --seconds <n>` fuzzes an importer through `import`, and `--sanitize` runs under AddressSanitizer and UndefinedBehaviorSanitizer in a sanitizer build. Exit status 0, 1 (a test failed), 2 (usage) or 3 (a session hung).
- **Plugins board.** `docs/design/mockups/Plugins.dc.html` draws the Plugin Manager, the consent sheets, the crash prompt, developer and safe mode, and plugin panels; the screens are built in later rounds.
- **Script plugins.** A plugin of kind `script` runs Tcl in its own sandboxed interpreter and calls the host through `hefesto::plugin::*` (`register_command`, `register_importer`, `register_exporter`, `run_command`, `post_command`, `emit_diagnostic`, snapshot and stream queries). Each callback has a time limit (`plugins.script.timeLimitSeconds.<id>`, 10 s) and a memory limit (`plugins.script.memoryLimitMiB.<id>`, 512 MiB).
- **Background work for plugins.** `post_command` queues a command that runs between two commands as its own undo step; `submit_task` runs work on a worker with progress and cancellation; exporters run on a worker; a callback longer than 2 s on the command thread warns with `PLUGIN-PERF-001`.
- **Plugin fault handling.** A plugin failing 5 callbacks in a row is disabled for the session (`PLUGIN-FAULT-001`); `hefesto-cli` keeps a crash breadcrumb in `<app state>/plugins/breadcrumb` and names the plugin a crashed session was in at the next start (`PLUGIN-FAULT-002`).
- **Plugin panels and overlays (core).** Plugins can register declarative panels and publish overlay datasets (`register_panel`, `panel_set`, `overlay_publish`, `overlay_clear`); `hefesto-cli` keeps them headless, and the desktop hosts that draw them come in the next round.

### Fixed

- `def write` no longer writes unbounded VIAS sections: the cut arrays of one write hold at most 1,000,000 cuts together, and a via that does not fit gets one cut the size of its area with the error `LEF-VIA-013` (Q-LEFDEF-154, both modes). A 16 KiB LEF had made a 124 MB DEF. VIAS lines are also written about 5x faster.

## Unreleased (M13: plugins, round 1)

### Added

- **Plugin SDK (provisional API 1.0).** `hefesto/plugin.hpp` is a header-only C++20 wrapper over the plugin C ABI `hefesto/plugin.h`. It provides `hf::Plugin`, `hf::CommandBuilder`, `hf::Result`, RAII snapshots and paint iterators, host streams and `HF_PLUGIN`. The wrapper exports no symbol, needs no RTTI, works with exceptions off, and turns an escaping exception into an error status with its text as a diagnostic. The CMake package `find_package(HefestoPluginSDK 1.0)` provides `hefesto_add_plugin`, which builds a plugin that exports only `hf_plugin_entry`, stages it in installed form and adds an export-check test. pkg-config is supported too, and `cmake --install <build> --component PluginSDK` installs the SDK. While the API is provisional, a plugin must be rebuilt against the same Hefesto build.
- **Sample plugins.** `hello-c` (C11), `hello-cpp` (the C++ wrapper) and `rect-csv-io`, an importer and exporter of `layer,x1,y1,x2,y2` rectangles (`import`/`export -format example.rect-csv`). `rect-csv-io` is bounded to 1 000 000 rows and 4 KiB lines, and every refusal carries an `EXAMPLE-CSV-nnn` code. All three are Apache-2.0 and build against an installed SDK alone. `docs/contributing/plugins.md` explains how to write, build, run and test a plugin.
- **Plugin golden cases.** `tests/golden/PLUGIN/cases/` holds the 38 round-1 cases. Six of them compare a plugin's `.mag` with Magic running the same built-in commands, captured in CI. The other 32 carry hand oracles.
- **Native plugins in hefesto-cli.** `--developer-mode`, `--plugin-path`, `--plugin <id>[@<range>]`, `--no-plugins`, `--safe-mode` and `--yes-permissions` load unsigned plugins from development roots; plugins start before the first document. The `plugin` command (`list`, `info`, `enable`, `disable`; `verify` comes with signed packages) and `hefesto-cli plugin list|info` manage them. Plugin commands take `-name value` arguments checked by the host, run as one undo step, are logged in a canonical replayable form and may run built-in commands through `run_command` within their granted command classes. `import -format <id>` and `export -format <id>` run plugin importers and exporters (export writes atomically, inside the project folder when a plugin runs it).

### Fixed

- Commands a plugin command runs are no longer written to the command history next to the plugin's own line, so replaying a history does the work once.

## Unreleased (Raven 0.3.0, 2026-12-05)

### Changed

- **The desktop shell uses Raven 0.3.0** (was 0.2.3), still rendering through Vulkan (MoltenVK on macOS); Raven's new Metal backend is not built.
- **Menus show their keys.** Magic's menu items show the key bound to their command (`d` beside Delete, `^L` beside Redraw) on the macOS menu bar and the in-window bar; the keys still go to the canvas and text fields, not to the menu. The PDK's device menus follow a divider, in the accent color, with their source as the first row.
- **The Tcl console colors its lines:** stderr in the warning color, errors in red, results dimmer, beside their ▲ / ■ marks.
- **Reorder layers selects several rows** (Cmd/Ctrl- and Shift-click); "Group selected" and "Delete layer" act on all of them.
- **On Linux (X11) the PCell dialog, Maze Router panel, Export Image dialog and detached 3D view stay above the Hefesto window only**, not above other applications. macOS and Wayland keep them above every window, as before.

### Fixed

- **VoiceOver can press the custom-drawn controls** (tool rail, panel headers, chips, the 3D side panel): VO-Space acts like a click.
- **Detach view no longer opens the "· 3D" window behind the main window** on the first press after the menu bar or panel drags were used.
- **macOS: no memory growth per rendered frame** from Raven's wake-up event (a backport of Raven's fix).

## Unreleased (M10: digital flow, round 3)

### Added

- **Digital-flow contributor guide and notices.** `docs/contributing/digital-flow.md` describes the digital-flow areas, owners and hooks, the scripted fake `librelane`, the CI-only LibreLane fixture job, how a LibreLane version joins the tested set, golden replay, fuzz targets and benchmarks. `THIRD_PARTY_NOTICES.md` lists the LibreLane 3.0.17 data Hefesto carries (the bundled variable catalogue and step lists, Apache-2.0) and the LibreLane example fixtures used by the tests.
- **Desktop flow screens.** The Digital menu opens Flow Designs (with the configuration editor), Installations, Run (launch sheet with launch warnings, untested-version warning and consent), the run progress view (Cancel with escalation, the close-with-active-run dialog, re-attach), the Runs window with Summary, Logs (filtered paging and follow), Violations (zoom to a violation) and Compare (runs and baseline) tabs, and Export Macro. Each window action is also a desktop command of the same name. The block inspector gains Reveal file (path to the console and the clipboard) and Open DEF view; the Supply panel takes the instance from the selection and the rail point from the box centre.
- **Supply maps follow instances.** Renaming or deleting a block instance by any command, and undo or redo, updates `HEFESTO_BLOCK_SUPPLY` in the same undo step; entries of missing instances are dropped when the cell is read (hook H6).
- **Transistor-level extraction of a block.** `block extraction <name> [abstract|transistor]` chooses how a block is extracted; a block without a GDS view is refused with `DIGITAL-BLOCK-004`.
- **Live LibreLane cases and benchmarks.** DF-RUN-15 (Classic flow on `spm`) and DF-MS-09 (an analog macro in a `spm-user_project_wrapper` variant) run green in the CI-only LibreLane job; the `digital-bench` job of `perf.yml` measures the D18 workloads; `fuzz_digital_commands` fuzzes `block` and `flow` command lines with process starts recorded, never run.

### Changed

- **Switching a block back to full is fast.** `block representation <name> full` after a switch to abstract restores the cell the GDS read built (held while the block is shown abstract) instead of reading the GDS view again; a changed view or a deleted subcell reads it again. The held cell stays in memory while the block is shown abstract.
- **Edits in a subcell of a full block** name the block in the read-only refusal (`HEFESTO_BLOCK_OF`). Attachments are hashed in 64 KiB pieces. `CORE-NOTIMPL-012` is retired: no `block` or `flow` subcommand answers it.

### Fixed

- **Clearing a cell with many instances is no longer quadratic.** Removing the last instance of a cell scanned the whole instance list each time; switching a block with 1 M instances to its abstract representation took over two minutes.
- **Run comparison** counted a row as changed when a delta was not available; a row now counts as changed only when a value differs from the baseline's.

## Unreleased (M10: digital flow, round 2)

### Added

- **LibreLane configuration editing.** `flow design new <dir>` writes a minimal `config.json` (or `-yaml`), refusing a folder that already has a configuration; `flow config get|set <key> [<value>]` reads and edits a JSON or YAML configuration (a dot names a key in a section: `pdk::sky130*.FP_CORE_UTIL`), checking the value against the bundled variable catalogue of the tested LibreLane version and keeping every byte it does not edit, including `dir::` expressions and YAML comments; `flow macro add <block> [<instance> <x> <y> <orientation>]` writes a stored block's `MACROS` entry. YAML outside the supported subset, and legacy `config.tcl`, open read-only.
- **Running your own LibreLane.** `flow install add|remove|list|check` registers an installation (native, Nix or container; never bundled), records its version and warns once for an untested version; `flow run <design dir>` launches it as an external process after a per-design consent, with the PDK from the PDK manager, a tag that never resumes a run silently, live progress (`flow status`), cancellation (interrupt, terminate, kill to the process group; `flow cancel`), `flow resume`, a reproducibility record `hefesto-run.json` with input hashes, and `flow runs|keep|label|delete|cleanup`. Scripts and the agent need the user's approval for each start. `hefesto-cli --flow-run <design dir> --allow-external-flow` runs headless (exit 0 succeeded, 10 failed or completed with errors, 1 other errors).
- **Run results.** `flow results <run dir>` summarizes a LibreLane run (status, duration, version, PDK, sign-off gates from the metrics, per-design gates in `.hefesto/digital.json`), `flow report` reads Magic and KLayout DRC, OpenROAD routing DRC, antenna and Netgen LVS reports and maps their violations to the layout, `flow compare` puts runs side by side and `flow open` opens the final layout. `hefesto-cli --flow-results <run dir> [--json]` prints the summary.
- **Mixed-signal sign-off with digital blocks.** LVS treats placed blocks as black boxes through the M9 `lvs -blackbox` command, with a sign-off evidence line from the block's metrics; `block symbol` draws a block's schematic symbol and `block export` (and `hefesto-cli --macro-export <cell> <dir>`) writes an analog cell as a LibreLane macro package (LEF, GDS, Verilog black box, `macro.json`) after pin checks, refusing an existing output folder.
- **Digital windows (desktop).** The Digital menu opens the Blocks panel and inspector, the Import Block sheet, the Place Block dialog and the Supply panel; the block halo is drawn on the canvas; attachments are re-hashed off the UI thread when a project opens.

## Unreleased (M10: digital flow, round 1)

### Added

- **Digital blocks (`block` command).** A hardened LibreLane macro is imported from a run's `final/` folder, a `MACROS` entry of a LibreLane configuration, or loose files into `blocks/<name>/` with a `block.json` manifest; five consistency checks (LEF macro, GDS top, netlist names, GDS box within the LEF box, LEF pins as netlist ports) and size limits run before anything is written. Blocks load on first use, in a full (read-only GDS annotated with the LEF) or abstract (LEF) representation that switches in one undo step; their cells are read-only (edits name the block; `block detach` makes an editable copy), are never saved as `.mag`, and GDS output is refused while a block without GDS, or shown abstract, is in the hierarchy. `block update` lists pin changes before replacing a block. `hefesto-cli --block-import <source> [--name <n>]` imports from the command line.
- **Placing blocks.** `block place` checks the position against the manufacturing grid (naming the nearest positions) and takes the eight DEF orientations; `block halo` keeps a keep-out ring whose intrusions show in `drc why`; `block supply map|check|strap` maps supply pins to nets, checks them and draws straight straps; `block pdn` writes LibreLane `PDN_MACRO_CONNECTIONS` entries. `block check` lists the halo and supply findings of a cell, and a block's DEF opens as a read-only `<block>__def` inspection cell.
- **Digital menu (desktop).** A Digital menu (Blocks, Import Block…, Place Block…, Supply…, Show Halo) with the Blocks panel, Import Block sheet, Place Block dialog and Supply panel view models; the screens are wired in a later round.
- **Digital-flow golden cases.** `tests/golden/DIGITAL/cases/` holds all 64 DF cases: hand-made block fixtures with hand-derived oracles for block import and placement, Magic and netgen captures of LEF reads, read-only GDS with LEF annotation, black-box extraction, black-box LVS and `lef write -hide`, and manifests for the later rounds. A new `digital-json` comparator compares JSON with member order and number text kept.
- **LibreLane fixtures job (CI only).** `golden-capture.yml` can run the official LibreLane 3.0.17 image, pinned by digest, on the `spm` examples and propose the pruned runs plus the bundled variable catalogue and step lists as a capture PR. LibreLane is never bundled with Hefesto.

## Unreleased (M11: MCP server for external agents, round 1)

### Added

- **`hefesto-cli mcp`: an MCP server for external agents.** Claude Code and other Model Context Protocol clients (MCP 2025-06-18, stdio) can open a project, read cells, layers and the compiled DRC rule table, edit cells, run DRC and extraction, undo and save, through typed tools whose results equal the same commands run as a Tcl script. Off until `hefesto-cli mcp enable --project <dir>` (which grants `read` only; `--classes read,edit,run` widens it); confidential projects need `--acknowledge-confidential`. Every edit call is one undo step, paths stay inside the project sandbox, `--scratch` keeps saves out of the project files, and every call is written to `<project>/.hefesto/mcp/audit/`. Hefesto opens no network connection and calls no model for it (`agent-mcp-server`; the desktop endpoint and approval card follow in round 2).

## Unreleased (macOS sign-off fixes, 2026-12-04)

### Fixed

- **Security: a PDK script reached through `source` asks for consent.** A project `.magicrc` (or any script, `magic::source`, the command line's `source`) that sources a file of an untrusted PDK version, such as the store's `sky130A.magicrc`, now shows the consent prompt first; declined, the file does not run. The files an approved script sources of the same version run without a second question.
- **A project pinned with "Pin to project" loads its PDK at the next launch.** The desktop app started in a folder holding `hefesto.project` opens that project, its pinned version and (after consent) its rc file, as `hefesto-cli` does.
- **`select box` keeps cycling chunk → region → net when the chunk moves the box**, as Magic does (it compares the cursor position, not the box). The maze helper's Verify no longer reports a routed net such as `{D E F}` as not connected.
- **Detach view brings the "· 3D" window to the front with the keyboard**, and the main window is key again after the PCell dialog, the detached 3D window, the Maze Router panel or the Export Image dialog closes (its menus return to the menu bar; the next click is not swallowed).
- **The detached 3D window opens in front of the main window**, not behind it (it was already the key window), and **Cmd-W (Ctrl-W on Linux) closes the key secondary window**: the detached 3D view, the PCell dialog, the Maze Router panel or the Export Image dialog.
- **The key-binding sheet's capture no longer types the captured key into the Command field**: Add binding then `m` leaves the field empty, so Replace no longer binds `m` to the command `m`.
- **The Maze Router's netlist label keeps Fence and Sort in the panel** after Load failed…: a long path is shortened at its start ("…/routes.failed"), the whole path is the tooltip.
- **The DRC panel no longer says "No DRC errors" beside a non-zero error count** (a saved design reopened before `expand`): it reads "Errors not listed" and suggests expanding or Re-check.
- **VoiceOver:** controls are no longer announced as "collapsed" (only expandable ones carry that state; a carried Raven patch), and each panel's collapse button is named by what it does ("Collapse DRC") instead of its hint.
- **LVS browser at 1440 px:** the DRC and LVS chips stay in the top bar (hidden groups free their gaps; the "undo off" chip takes room only while shown), and long cells end in "…" instead of being cut.

## Unreleased (M12 scope cut, 2026-12-03)

### Changed

- **M12 is now "Plowing" only.** Magic's channel router (`route`, `channels`), gate-array router (`garoute`), `net2ir`, netlist window, IRSIM interface, Scheme interpreter and OpenAccess stub are out of scope. Routing comes from the maze router, `iroute`, `mazeroute` and the digital flow; simulation from embedded ngspice; netlist checking from LVS (`docs/roadmap.md`, M12; Q-LEGACY-149).
- **Their commands answer one message.** `route`, `channels`, `garoute`, `getnode`, `netlist`, `*garoute`, `*groute`, `*seeflags`, the netlist window's commands, `specialopen netlist`, `send netlist` and the Tcl `irsim` helper stay registered and fail with `UI-SCOPE-001`: `<cmd>: not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)`, in both magic-compat modes. `help` now lists them, as Magic's does.
- **The `router` technology section is checked.** Malformed lines report Magic's messages (`TECH-ROUTER-001`) and never fail the load; technology files load as before.

## Unreleased (M13: fill and density, round 1)

### Added

- **Fill recipes and density rule sets as data.** JSON files with
  `schema` 1 for sky130, gf180mcu and IHP sg13g2 are bundled; a project
  file and the PDK pack's `libs.tech/hefesto/fill.json` override them per
  id. Unknown fields or bad values reject a file with
  `TAPEOUT-FILLGEN-002`/`TAPEOUT-DENSITY-002`; files over 1 MiB, nested
  deeper than 64 levels or over the count limits stop the lookup.
- **Window coverage and the sky130 stepped density check** in the core,
  following open_pdks `check_density.py` (70 µm tiles, 700 µm windows,
  POLY reported without a bound), with the true-window value next to the
  reference value.
- **`fillgen` and `density` commands registered**; they answer
  `CORE-NOTIMPL-011` until fill generation and the reports land.

## Unreleased (M10: plotting and routing, round 5)

### Changed

- **Faster maze routes.** The maze engine looks points up from recently found tiles, skips blockage paints that change nothing and keeps its point hash in one array; routes, costs and messages are unchanged.

### Fixed

- **`plot pnm` sizes the image as Magic does**: with magic-compat ON a pending DRC check area enters the image's bounding box and DRC error and hint tiles are drawn (sky130A block: 4000 x 796, as Magic); OFF leaves the check area out (Q-MISC-136, Q-MISC-137).
- **A maze route over a large block with a layer that has no width rule no longer runs for hours** (the automatic bounds increment skips layers of pitch 0, Q-LEGACY-146; the derived `irouter` style's search window follows the technology's pitch, Q-LEGACY-147; `iroute verbosity 2` with magic-compat OFF prints the search-memory peak).
- **Export Image's Stop and the maze helper's Interrupt take a click while the export or the Route run goes** (frames are drawn during the job; `PlotRouteJobHost`).
- **The maze router's search-memory peak counts the point hash's whole table**, so the figure `iroute verbosity 2` prints and `router.max-search-memory` checks is no longer about half the table's size after it grows; the maze engine caps route widths and spacings at 2^25 so its derived quantities cannot overflow.

## Unreleased (M10: plotting and routing, round 4)

### Added

- **Contributor guide for plotting and routing.**
  `docs/contributing/plot-route.md` describes the plot, view-export and
  route areas with their owners and tests, the `magic-cairo` capture
  variant, the five plot and route fuzz targets and how to run them, and
  how to regenerate the PNM Lanczos table.
- **File > Export Image… in the desktop.** A dialog for PostScript, PNM,
  SVG and PNG export of the box or the whole cell; each export runs the
  typed `plot` command, echoed in the console. The dialog's Stop does not
  yet take a click while an export runs (open item).
- **Maze helper panel (Options > Maze Router).** Load a netlist, route,
  rip up and verify nets, sort them, build a fence, and save or load the
  failed nets, as Magic's maze-router helper does (Q-LEGACY-138..141,
  Q-SCRIPT-70; the 64 MiB file limit Q-SCRIPT-71, applied to the read
  itself). Sort with magic-compat ON looks nets up in the order of Tcl's
  merge sort, as Magic does.
- **Plot and route benchmarks.** `bench/plot/` and `bench/route/` with the
  `plot-bench` and `route-bench` jobs of `perf.yml`: callgrind counts
  against Magic for `plot postscript`, `plot pnm`, the routed LEG-MZ cases
  and a 20-net `mazeroute`, the `plot pnm` memory and the agent route time.

### Changed

- **Exit check table.** The M10 plotting and routing section of
  `docs/roadmap.md` has an exit table, with one row per item of design
  D24 and its status and run id.
- **CORE-NOTIMPL-010 retired.** The plot and route scaffold stubs are gone;
  the code's row stays, never reused.
- **Plot files are written through a 64 KiB buffer**, so `plot postscript`
  and `plot pnm` no longer write a character at a time.

### Fixed

- **`incr` of a missing variable by a non-integer no longer leaks.**
  Tcl 8.6.16 kept the new 0 it starts the variable from when the increment
  failed (`incr nosuch notanint`), in scripts and LVS setup files alike;
  Hefesto now carries a Tcl patch for it
  (`third_party/patches/tcl/0002-incrobjvar-free-new-zero-on-error.patch`).
- **A walled-in maze-route destination no longer hangs the search.**
  Without a bloom limit, a destination enclosed by other mask data made
  the search run forever, as in Magic; it now ends as an exhausted search
  (`Route failure`), in both modes (Q-LEGACY-130): before the first bloom,
  or, when the first blockage does not reach the wall, at a later check
  that generates the blockage on a copy of the planes. The search-memory
  account of the blockage planes is constant time.
- **The `mzrouter` section's errors are reported on a failed technology
  load** (LEG-MZ-02 replays).

## Unreleased (M10: plotting and routing, round 3)

### Added

- **`iroute route`.** `iroute route` and the bare `iroute` route through
  the maze engine with Magic's options, endpoints, prompts and results;
  `-timeout` is a per-command deadline that never outlives the command
  (Q-LEGACY-41). The `*iroute` and `*mzroute` diagnostics work. A
  sourced script line with a leading `:` runs with magic-compat OFF
  (Q-LEGACY-44).
- **`mazeroute <netfile>`** routes the nets of a netlist file as chains
  of `iroute route` commands, as Magic's script does (`.net` fallback,
  header skipped, nets separated by empty lines). TOOLS-MAZE-001 is
  retired; TOOLS-MAZE-002/-003 report an unreadable file and a file
  over 64 MiB.
- **`plot svg` without style files** draws with the bundled mos 7bit
  display styles when the session has no display styles and no style
  file is reachable, as `plot pnm` does (Q-MISC-120, approved 2026-12-01). The SVG
  export writes a rotated font label's text with its angle and font
  name (Q-MISC-110 (a), Q-MISC-121, approved 2026-12-01).
- **Golden plot validation.** The CI-only `plot-validate` mode of the
  golden capture runs Ghostscript and resvg on the plot files.

### Fixed

- **`iroute route` coordinates** beyond the usable plane, or whose
  expression or unit conversion wraps 32 bits, are refused
  (Q-LEGACY-122). The Magic crash of LEG-MZ-10 (a route after a
  failed label lookup, Q-LEGACY-121) does not occur in Hefesto.
- **`mazeroute` with magic-compat OFF** goes on after a route stopped
  by its `-timeout`, and stops after a user interrupt even when the
  route painted its best path (Q-SCRIPT-61).
- **First `-d XR` window size.** hefesto-cli's first window now uses
  the chrome defaults, so its drawing area is 512 x 484 as Magic's
  (Q-MISC-114 (a)).

## Unreleased (M10: plotting and routing, round 2)

### Added

- **Plotting.** `plot postscript`, `plot pnm` and `plot svg` write the
  box area of the layout window, and `plot parameters` lists and sets
  Magic's plot parameters. PostScript and PNM match Magic 8.3.694 byte
  for byte; files are written atomically, so a failed or interrupted
  plot never leaves a partial file. With magic-compat ON a headless PNM
  plot from display styles is the background only, as Magic's null
  display writes it; with it OFF it has the display colours.
- **View export.** The layout view exports to SVG and PNG with integer
  coordinates and the same bytes on every platform.
- **Maze router engine and `iroute` parameters.** The maze-routing
  engine is in the core; `iroute help`, `version`, `verbosity`,
  `contacts`, `layers`, `search`, `wizard`, `spacings` and
  `saveParameters` work. `iroute route` follows in the next round.
- **Decisions (2026-11-30).** The round-2 plot and routing rows were
  approved with their recommended options: Q-MISC-100..103, -105..108,
  -110, -111, -113, -114 and Q-LEGACY-110..113, -120, and the SVG 1.1
  view-export document. Font-label SVG text stays unrotated until the
  scene carries the label's rotation (Q-MISC-110 (a)); MISC-PLOT-12 is
  re-authored to 512 x 484 windows in a later round (Q-MISC-114 (a)).

## Unreleased (M10: 3D view, phases 1 and 2)

### Fixed

- **Huge `.ext` arrays fail at once.** A `use` array (or arrayed
  `merge`) larger than what is left of the 4 Mi instance (16 Mi merge
  element) cap now fails with EXTFLAT-READ-009 before any element is
  flattened, instead of flattening elements for seconds until the cap.
- **Huge arrays in hierarchical SPICE fail at once.** `ext2spice` with
  `hierarchy on` now fails with EXTFLAT-READ-009 when a `use` array has
  more elements than what is left of the 4 Mi instance cap, before any
  call is stored and without writing a netlist, instead of running out
  of memory.
- **3D view upside down in tilted views.** The isometric, front and side
  views showed the stack from below (wells on top, metals at the
  bottom); every tilted view now looks from above.
- **Layers at the same height flicker in 3D.** Faces of two layers at
  the same height (common in mask-layer mode) showed through each other
  in speckles that moved with the camera; the later layer in the stack
  now wins at every pixel, in both magic-compat modes.
- **Flat mask-layer 3D view with magic-compat ON.** In the desktop 3D
  tab, mask-layer mode now keeps the stack in proportion with
  magic-compat ON, as it already did with it OFF; Magic's own z scale
  (`defaults`, script windows) is unchanged.
- **`antennacheck debug` belongs to its session.** The debug flag was
  shared by every session of the process, so one session's
  `antennacheck debug` printed diagnostics in another session's next
  run; it is now armed per session.

### Added

- **3D view of the layout layers.** `specialopen wind3d [cell]` (and the
  Tcl `magic::render3d`, Options > 3D Display, or the 3D tab of the
  desktop app) opens a 3D window of the cell with Magic's commands:
  `view`, `scroll`, `zoom`, `refresh`, `level`, `defaults`, `cif`,
  `render`, `see`, `cutbox`, `closewindow` and `help`, with Magic's
  messages. Heights and thicknesses come from the technology's extract
  `height` and `planeorder` statements; the cifoutput `render` statement
  is read. Higher layers are drawn in front, in both magic-compat modes
  (Magic's depth test puts lower layers in front in the top view).
- **Desktop 3D tab.** The 3D viewport builds the mesh in the background
  and draws it with Vulkan on Linux and macOS (MoltenVK). The side panel
  lists the layers with their µm ranges and show, hide, isolate and
  transparency toggles, the top, isometric, front and side presets, the
  perspective toggle, "Span connected layers", the level and the cut
  box. Clicking a face picks it: the 2D view selects the material (or
  the subcell use) under it, a 2D selection highlights its faces, and
  "Isolate selected net" highlights the picked net and dims the rest.
- **Board look in the desktop 3D tab.** The tab now draws the approved
  board look in both magic-compat modes: dark theme background, flat
  per-face shading (tops lighter than sides), opening on a framed
  isometric view from above with an x/y/z axis gizmo, and wells,
  implants and other non-conducting area layers ghosted at 20 % (each
  row can be changed). Mode, level, cut box and mesh status sit in a
  toolbar under the view.
  The isometric opening applies to the window the tab opens (`render3d`);
  a `specialopen wind3d` window keeps the top-down view. In mask-layer
  mode the opening z scale follows the output scale factor, so the stack
  keeps its proportions.
- **Script routing with magic-compat ON.** While a 3D window is open and
  current, the layout commands a script runs go to it, as in Magic; with
  magic-compat OFF they go to the layout window.
- **Mask layers in 3D (phase 2).** Mask-layer mode (`cif` in the 3D
  window, the default when an output style is current) now draws the mask
  layers the current output style generates for the cell, with their
  `render` heights, instead of the layout layers under a "phase 2"
  notice. An edit regenerates only the nearby mask geometry.
- **Cross-sections.** The desktop 3D tab's "Cross-section" button cuts
  A–A′ along the layout box (or two clicks in the view), clips the 3D
  view at the line and shows each crossed layer from its height to its
  top in µm in a "Cross-section A–A′" panel.
- **glTF and STL export.** `export3d <file> [-format gltf|glb|stl]
  [-merged] [-zscale k] [-visible|-all]` writes the 3D window's model in
  µm (one glTF node or STL file per layer, or one merged STL); the
  desktop tab's "Export glTF…" asks for the file. The output is
  byte-identical on Linux and macOS.
- **3D tab layout.** The view toolbar floats over the 3D view as on the
  board, the side panel fits a 1280 × 800 window, a substrate slab is
  drawn under the stack ("Substrate" toggle), and every control has a
  screen-reader name and state.
- **Phase 2 features of the 3D view landed (exit check pending).** In mask-layer mode a net selected
  in 2D is drawn as an overlay over the mask layers. "Span connected
  layers" is a property of the 3D window, so `export3d` exports a spanned
  view spanned. The Export menu offers glTF, GLB, STL per layer and STL
  merged. "Detach view" moves the 3D view into its own window. Long layer
  names are ellipsized, with the full name in the tooltip. With
  magic-compat ON, mask generation errors found while building the 3D
  view are printed once per build (never as feedback areas). The net
  overlay is drawn for at most 65,536 boxes (the status says when a net
  was cut) and is computed once per selection, not on every frame.
- **3D overlays (phase 3 start).** The 3D tab's Overlay menu colours
  each net by its total capacitance from the cell's `.ext` file (legend
  in fF with range, opacity 0-100 %), shows coupling capacitors above a
  threshold, and draws `extresist` resistance networks (`.res.ext`) as
  edges labelled in ohms. Entries without data are disabled and name the
  missing file. Crafted or huge `.ext`/`.res.ext` files are capped and
  the legend says when an overlay was cut.
- **3D view phase 2 complete; current density overlay (phase 3).** The
  phase 2 exit check passed: every 3D requirement is covered by tests and
  exported glTF and STL files are byte-identical on Linux and macOS. The
  Overlay menu's current-density entry is enabled once a simulation run
  has finished and reads its edge current densities as they are, without
  recomputing them, at the run's last time point; the legend names the
  run, and a Dataset stepper chooses among an overlay's datasets. Until
  the simulator's overlay feed lands it shows a notice naming the run
  instead of a heat map; the IR-drop and EM overlays follow with the
  reliability analyses.

## Unreleased (M9: LVS and simulation, in progress)

### Added

- **LVS end to end (round 9).** `lvs probe net|device|pin <circuit>
  <name> [<cell>]` and `lvs probe clear` cross-probe a result to the
  layout (use path, point, type) and the schematic (file, object); a
  merged device lists its original devices. `schematic lvs [-layout
  <cell>] [<setup>]` compares the open schematic with a layout cell using
  the schematic PDK's netgen setup, and `schematic lvs -tolayout` /
  `-toschematic` cross-probe its last run. In the desktop app the LVS
  chip opens a result browser card (pairs, mismatches, pins, properties,
  `comp.out`) whose rows highlight their layout and schematic places;
  the Schematic tab's top bar has Run LVS; a schematic edit after a run
  makes the chip stale. `hefesto-cli --netgen` is a netgen-style console
  (netgen's banner and texts with netgen-compat ON, R9-CMD-1 to -4). With
  netgen-compat ON a network summed against a series chain counts every
  record (R8-3, R9-CORE-1), and R8-13 is approved.

### Fixed

- The schematic side of `lvs` is netlisted with `lvs_ignore` on, so
  instances marked `lvs_ignore=true` are no longer compared.
- `lvs` prints `Reading netlist file <file> for <name>` with the name as
  written, prints `-json`/`-list` messages before the reads and reports
  setup error lines as warnings.

### Added (earlier rounds)

- **LVS decisions of 2026-12-01 (round 8).** Setup files can `readnet`
  and `readlib` through the sandboxed file service (at most 256 reads per
  evaluation; `writenet` stays refused); `cells` prints netgen's hash-table
  header and `Cell:` lines; `-current` names the cell read last. With
  netgen-compat ON a zero-valued device joining two ports of circuit 2 is
  kept as netgen keeps it, a `-noflatten` pattern prohibits only its first
  match, and CDL `$[name]` models keep the whole token; with it OFF
  merged series/parallel networks are compared by their electrical value.
  The binary-input check reads only the first token of an unknown card.
  Pin matching by name is linear in the port count. With netgen-compat ON
  an unpaired circuit-2 pin is listed twice in the pin table, as netgen
  lists it, when each cell of the pair is a placeholder or holds no device
  (R8-4, proposed R8-13).
- **M9 decisions (G0).** The M9 decision table (LVS, simulation, advanced
  simulation) is approved and its spec changes are in `openspec/specs/`.
  The simulation engine is pinned to ngspice-47 (`a80f6e3e`) and every
  ngspice trace of the specs was re-checked against it. SCHEM-LVS-01 is
  deferred to M9.
- **netgen clean room.** `docs/contributing/cleanroom.md` extends the
  two-team process to LVS; `scripts/check_cleanroom.py` rejects netgen's
  GPL header, `netgen ref:` traces and LVS golden cases without a valid
  `provenance`; the pull-request template has the LVS items.
- **netgen and ngspice data sets.** `scripts/fetch_pdk.py` installs
  `gf180mcu-netgen`, `ihp-netgen`, `sky130-ngspice`, `gf180mcu-ngspice` and
  `ihp-ngspice`, pinned and digest-checked.
- **Golden comparators** `lvs-canonical`, `raw-tolerance` and `meas-table`.
- **`lvs` and `sim` core areas.** The area-contract headers are in place;
  the `lvs` command exists and answers CORE-NOTIMPL-009 until the LVS
  engine lands. `scripts/check_engine_boundary.py` (run in CI) keeps
  ngspice behind its adapter plugin.
- **Simulation engine library.** `libngspice-hefesto` is built from
  ngspice-47 with the Hefesto patch series (static OSDI and code-model
  registries, portable seeding, deterministic initialisation) behind the
  `HEFESTO_BUILD_NGSPICE` option (default OFF). The golden capture image
  uses the same ngspice (`47-hefesto1`) and adds OpenVAF-reloaded.
- **Statistical `.param` drawn once per load.** Patch 0005 backports the
  upstream ngspice change after release 47: a top-level `.param` with
  `agauss` and similar functions is drawn once per circuit load (one draw per
  die), not at every reference. Engine and capture image are now
  `47-hefesto2`.
- **Simulation reference runs** (`golden-capture.yml` mode `sim-refruns`):
  `.param` precedence per PDK, sky130 `ng_nomodcheck` and the descriptor
  loads, gf180mcu `hs` against `hsa`.
- **Desktop Beta layout cell.** `beta_inv` is drawn with its own transistors
  for sky130, gf180mcu and IHP, DRC-clean with each PDK's Magic tech file and
  written to GDS (ctest `e2e.beta.<pdk>.layout`).
- **LVS comparison engine (library).** Netlist comparison with seeded
  iterative refinement, symmetry resolution, `verify` and stepping; parallel
  and series device reduction with permutable pins; property matching with
  tolerances and series/parallel reconciliation. Written under the netgen
  clean room; the `lvs` command still answers CORE-NOTIMPL-009 until the
  hierarchy, report and setup layers land.
- **`lvs` on two netlist files.** `lvs <name1> <name2> [<setup> [<log>]]
  [-list] [-json] [-blackbox] [-noflatten=...]` compares two SPICE or CDL
  netlists hierarchically (compare queue, flattening, pin matching), writes
  `comp.out` in netgen's two-column layout and `comp.json`, returns the
  `-list` result and runs headless in `hefesto-cli`. Setup files are found
  in the active PDK's `libs.tech/netgen/` by bare PDK name. `lvs -layout`
  and `.sch` netlists still answer CORE-NOTIMPL-009.
- **netgen setup files.** The setup file named in `lvs` (for example the
  PDK's `sky130A_setup.tcl`) runs in a fresh sandboxed Tcl interpreter with
  netgen's `permute`, `property`, `equate`, `ignore`, `model`, `global`,
  `flatten` and `format` commands, bounded in steps and time; a missing
  setup file ends `lvs`, a `nosetup` name compares without one, and
  `hefesto-cli` exits 1 when the netlists do not match and 2 on an input
  error.
- **Simulation decks and results (library).** Deck preparation for SPICE and
  raw sources (testbench composition, include inlining, `.control`
  sanitisation, deck limits), raw-file read and write, CSV export and
  waveform measurements. Worker state events are bounded by count, and worker
  handshakes and deck loads run off the polling thread. The worker ABI is
  version 2 (streamed data points).
- **Sweeps, corners and Monte Carlo (library).** Run sets with sweep, DOE,
  corner and Monte Carlo dimensions, point decks, the bundled corner tables
  of sky130, gf180mcu and IHP sg13g2, pass/fail and the corner matrix,
  Monte Carlo seeds and early stopping, run-set storage and results in point
  order; the same results with one worker or several. The `sim` options come
  with the `sim` command.
- **Built-in IHP compact models.** The six sg13g2 OSDI modules (PSP103,
  `r3_cmc`, `mosvar`, `cap_cmomi`, `cap_cmomf`) are compiled into the engine
  library, so a stale `.osdi` on the host is never loaded.
- **Simulation result budget.** A job whose result passes its memory budget
  (4 GiB on desktop, lowerable) now fails with SIM-RESULT-011 and keeps its
  partial result; the in-memory job log (64 MiB) can be lowered too.
- **`sim` command.** Testbench editing (saved to
  `simulations/<tb>/testbench.json`, one undo step per edit), jobs and
  results, `sim engine`, and the `sweep`, `doe`, `runset`, `corners` and
  `mc` options on top of the run-set library; bundled PDK model lines for
  sky130, gf180mcu and IHP sg13g2. Numeric words over 256 bytes, lists over
  100000 items and unsafe testbench names are refused (SIM-CMD-004, -010,
  -005). `meas`, `spec`, `stats` and `opt` still answer CORE-NOTIMPL-009.
- **Desktop Beta steps.** `run_beta.py --step simulate|extract|lvs` and the
  ctests `e2e.beta.<pdk>.{simulate,extract,lvs}`; extraction and LVS match
  for sky130, gf180mcu and IHP.
- **LVS status chip and non-blocking LVS in the desktop app.** The top bar
  shows the six-state LVS chip of the current layout; an `lvs` run keeps the
  canvas live with progress and Interrupt; a layout edit marks the run
  `LVS stale`; a second `lvs` asks to replace the running one.
- **LVS and simulation of layouts and schematics (round 5).** `lvs -layout`
  extracts the cell when its `.ext` is stale (also after a tech or style
  change) and compares it with a SPICE file or a `.sch` schematic netlisted
  in memory; netlists carry a layout/schematic name map. `sim` simulates a
  layout cell (parasitics none, C or RC, with a net-name map from SPICE
  names to layout nodes) or a schematic testbench; `schematic simulate`,
  `xschem simulate`, `xschem raw` and `xschem raw_read` run and query it.
  Finished runs feed the 3D current-density overlay, layout-net and
  device-current probes, and operating-point annotations.
- **LVS reads structural Verilog, `.sim` and legacy `.ext`.** The LVS
  netlist reader accepts structural Verilog (modules, parameters with
  `#()` overrides, generate blocks, forward references), `.sim` and legacy
  `.ext` files (`use` records flattened). New Verilog input limits (bus
  width, elaborated bits, generate iterations and tokens, nesting
  depth) stop a read with LVS-READ-028 in both modes.
- **Schematic results.** `schematic annotate on [<job>]|off` and `xschem
  annotate_op` show a simulation's operating point in the
  `@spice_get_*` texts (`-` for an unsaved vector, `0.0` on ground);
  `schematic probe` returns the traces of a net or the selection
  (`v(out)`, `i(r2)`); graph boxes, trace-to-net cross-probing, raw file
  export and schematic-to-layout cross-probing through an LVS result
  have their core models. `xschem annotate_op` no longer answers
  "not implemented yet"; with no results it raises SCHEM-SIM-006.

### Changed

- **A second `lvs` while one runs** is refused with LVS-CMD-008 in scripts
  and `hefesto-cli` before anything is read or reset (it used to clear the
  running run's status).
- **LVS follows netgen more closely.** Property re-checks, series and
  parallel record markers, the network dump, zero-valued device removal
  between ports, `V`/`I`/`E` source cards, missing-include errors, the
  `M`/`r`/`c` model property lists and placeholders built from the call's
  parameters now match netgen (decisions R3-7, R3-10); 30 more `comp.out`
  and `comp.json` golden outputs replay.
- **LVS round 6.** Mismatch reports list one class per mismatch class;
  series and parallel merges follow the specified topology markers;
  a typed `equate classes -unique` entry reaches the comparison; per-pair
  pin matching, black boxes, `-noflatten` files and proxy pins follow the
  new netgen captures; `comp.json` writes merged `M` counts and doubles
  such as `1e-6`. 39 `comp.out`/`comp.json` golden outputs now replay.
- **`si` in the command bar** runs `sideways` again with magic-compat ON, as
  in Magic; with it OFF it is ambiguous between `sideways` and `sim`.
- **Layout simulation in parasitic mode `rc`.** The resistor network
  nodes of a net that `extresist` split are mapped as nodes of that net,
  named after the net rather than a well under them, so probes, op labels
  and the 3D overlays find them; each `extresist` resistor gets the width
  and thickness of its wire from the layout, so the 3D view shows current
  density for a layout simulation. The SPICE text is unchanged.
- **Simulation round 7.** The PDK model descriptors of sky130A/B,
  gf180mcuC/D and sg13g2 are bundled (model lines, corners, init commands);
  every job is loaded with exactly one `set ngbehavior=` (`hsa` without a
  PDK). Deck files resolve through `$PDK_ROOT`/`$PDKPATH`, the PDK's model
  folder and the project folder; a schematic deck's missing files are
  commented out with a warning, and analyses inside a kept `.control`
  section count. Every job is stored in `sim/<job-id>/` with `job.json`
  when it ends, also when it was started without `-wait`. A labelled net
  with a dot in its name (`bus.1`) is no longer taken for a resistor
  network node; `$PDK_ROOT` without a PDK store is an error instead of a
  path at the filesystem root; and a graph box's out-of-range `dataset`
  is ignored.
- **`schematic simulate` shares the `sim` job store** (it also writes
  `job.json`) and comments out a testbench's missing include files like
  `sim run`; probing a schematic net finds its vector instead of answering
  "not implemented".

## Unreleased (M8: schematic capture, complete)

### Added

- **xschem-compatible SPICE netlisting through the session.** `schematic
  netlist`, `xschem netlist` and `hefesto-cli --netlist` resolve symbols
  through the session's library search path and `xschemrc` files, so
  `tcleval(...)` values are evaluated. `xschem translate`,
  `abs_sym_path` and `rel_sym_path` are available to scripts.
- **System symbol library.** A clean-room `devices/` library (43 symbols)
  ships under `assets/schematic/xschem_library/devices/`, where the PDK
  `xschemrc` files look for it.
- **Tcl symbol generators** run in a sandboxed interpreter (10 s and
  256 MiB per run, 60 s in total until the symbols are reloaded);
  generators that run external programs are not run (`SCHEM-LIB-011`).
- **Net driver check (M8 round 7).** Netlisting reports undriven nodes
  (`SCHEM-NET-019`, an error: exit status 10), open nets (`SCHEM-NET-020`)
  and shorted outputs (`SCHEM-NET-021`); simulation decks are still built.
  A document with no `xschemrc` uses the system devices library as its
  search path. New `xschem` subcommands: `clear`, `instance`, `copy`,
  `paste`, `saveas`, `get instances|wires`; `get_tok` takes a third
  argument. The Schematic tab hides the layout docks, scales texts with the
  zoom, and gains the `tab` window command and a schematic Reset table.
- **Schematic editing (M8 EDIT).** `schematic place`, `wire`, `label`,
  `line`/`box`/`arc`/`polygon`/`text`, `select`, `delete`, `move`,
  `copy`, `rotate`, `flip`, `align`, `setprop`, `replace`, `symbol`,
  `descend`, `ascend`, `hierarchy`, `hilight`, `undo` and `redo`, with a
  per-document undo history of 200 steps (at most 512 MiB of document
  states; consecutive steps share them). PDK and system-library symbols
  are read-only (`SCHEM-EDIT-001` to `-007`), also for `symbol make` and
  `symbol toschematic`. Non-finite coordinates are refused.
- **Desktop Schematic tab.** The active schematic is drawn read-only with
  its hierarchy breadcrumb; clicking an instance selects it. Headless
  view models for the library browser, properties, messages, netlist
  action and xschem-style key bindings.
- **`schem-bench`** times loading, saving and netlisting of a generated
  10,000-device hierarchy and of PDK testbenches (`bench/schem`).
- **Schematic object order and clipboard.** `schematic order <index>`,
  `clipboard [copy|set <text>]`, `paste <x> <y>` and `merge <file>
  [<x> <y>]`; each paste, merge or order is one undo step
  (`SCHEM-EDIT-001` on a read-only document; `SCHEM-EDIT-008` when the
  clipboard holds no schematic objects). A pasted or merged embedded
  symbol does not redefine a symbol the document's instances already use
  (proposed Q-SCHEM-51).
- **Schematic simulation decks.** The schematic deck is built from the
  netlist with its `.control` blocks translated: `write`/`wrdata` become
  capture points, `quit`/`exit` are removed and host commands (`shell`,
  `cd`, `load`, `source`, ...) are refused (`SCHEM-SIM-001` to `-004`).
  Running the deck arrives with M9.
- **Desktop Schematic tab panels.** Library browser, properties,
  breadcrumb, messages and netlist bar with Interrupt; pan, zoom and
  click-to-select; net highlights drawn in their colours. Symbols are
  resolved off the UI thread and shown as placeholders until ready.
- **Schematic tab: Netlist button, system clipboard, rebindable keys.**
  The top bar's Netlist button shows the Schematic tab and runs the
  netlist. Copy and Paste (Command-C/V on macOS, Ctrl-C/V elsewhere)
  go through the system clipboard; clipboard text above 16 MiB is
  refused, and clipboard text is echoed in the Console as its first line
  and size. `macro schematic KEY "TEXT"` lines of the key-binding sheet
  now reach the table the canvas reads, also with magic-compat on, where
  Magic ignores them (provisional until the key decisions Q-SCHEM-66 and
  -67 are approved). `R` and `F` rotate and flip around the pointer; a
  binding of the Copy or Paste chord overrides the clipboard. The
  Netlist button is disabled with no schematic open and while a netlist
  runs.
- **Schematic scripts.** `schematic rotate` and `flip` without a pivot
  turn around the origin with xschem-compat on (xschem's pointer in a
  run without the editor), around the selection's centre with it off.
  `schematic select ... -remove` and `select connected -stopjunction`
  work. `xschem translate` raises "instance not found" for an instance
  that does not exist (`-1` still substitutes with no instance). A
  refused `schematic save` no longer changes the document's embedded
  symbols.
  The view tabs stay in a 1280 px top bar (the Netlist button gives
  way first), and the CI desktop legs capture the Schematic tab and
  fail unless it is shown.
- **Embedded symbols on save.** `schematic save` writes the block of
  each `embed=true` symbol the file does not embed yet, taken from the
  symbol library.
- **More schematic editing commands (M8 round 8).** `schematic snap`,
  `layer` (the current layer of new graphics; moves selected graphics),
  `cut`, `break`, `trim`, `attach [-prefix]`, `setprop selection` (one
  undo step for every selected object) and `symbol fromschematic
  <file.sch>`. The Schematic tab's properties panel shows one row per
  attribute and edits through `setprop`, with "Apply to all selected".
- **xschem commands (M8 round 8).** `xschem descend` returns 1 or 0
  instead of raising, `xschem resolved_net`, `xschem translate` of
  `@@<pin>` gives the pin's net, and a script that sets
  `XSCHEM_LIBRARY_PATH` changes the search path before the next lookup.
  In the desktop app `xschem clear` asks about a modified document,
  `xschem saveas` with no file opens the save dialog and `xschem paste`
  with no point pastes at the pointer.
- **xschem and schematic commands (M8 round 9).** `xschem search`,
  `xschem selected_set rect|text`, `xschem set header_text` and `xschem
  setprop rect` (one undo step, none when nothing changes); `schematic
  setprop box`, `schematic setprop schematic <text>` (the header text),
  `schematic nets`, `schematic net <instance> <pin>` and `schematic export
  svg <file> [-selection]` (a headless SVG drawing; pdf and png not yet).
- **Schematic netlisting and symbols (M8 round 9).** The flat netlist is rooted
  at a subcircuit named like the top cell with xschem-compat ON, as xschem
  does; `@pinlist` of an instance with `spice_sym_def` follows the included
  `.subckt` port order (warning SCHEM-NET-022 when it cannot be read);
  symbol-generator stderr is captured (SCHEM-LIB-013 with xschem-compat OFF,
  copied as written by a headless ON run); a headless `schematic netlist`
  prints xschem's `has_included_subcircuit` line; `schematic simulate`,
  `annotate` and `probe` name M9 in their error. Schematic tab: redrawn board,
  white dashed selection mark, key sheet on the schematic table, placeholder
  for missing symbols. With xschem-compat ON the flat netlist holds only its
  first comment line, the root body and `.end`; generator stderr warnings
  skip empty lines and stop at 1,000 per run; `xschem search` selects and
  highlights through `schematic select` (new `select box`) and `schematic
  hilight` (new `hilight wire`).
- **Schematic generators, commands and tab (M8 round 10).** Generator
  references substitute the instance's `@` tokens before the lookup, so
  one generator gives a symbol per distinct argument (Q-SCHEM-73, both
  modes); `xschem select instance <id>` takes an index like `getprop`
  (`clear` and `fast` work, the result is 1 or 0); new `schematic deck
  [<file>]` and `schematic vector <net> [-path <path>]` (a `-path` is
  walked through the instances, so ports resolve without descending);
  `schematic export pdf|png` report "after M8" whatever the other
  arguments (deferred, svg stays). Schematic tab: rotated
  texts drawn, wires picked by click, library rows placed by drag, ascend
  and breadcrumb clicks, the properties panel follows the sole selection.
- M8 round 10 decisions: Q-SCHEM-73..78 approved 2026-11-29; 79 records SR9-2; SR9 items
  accepted, export pdf|png deferred past M8.

### Changed

- **Input limits for hostile schematics, in both `xschem-compat` modes.**
  A flat netlist stops substituting at 64 levels or 256 MiB of output
  and is still written to its `.end` (`SCHEM-NET-017`); a schematic used as a symbol stops at 256 MiB when
  flattened (`SCHEM-LIB-009`); the total bus expansion of a netlist run or
  editing session is capped at 4 GiB (`SCHEM-NET-006`).
- **`CAD_ROOT` defaults to the install root.** `hefesto-cli` and the
  desktop app find the system symbol library without `CAD_ROOT`: the
  install root is the first of the executable's folder, `../Resources`
  and `..` that holds `assets/`, located by the operating system (not
  argv[0]). `CAD_ROOT` still overrides it. Project scripts may read only
  its `assets` and `magic` folders, not the whole install prefix.
- **Script limits and reporting in schematics.** A `tcleval` value stops
  after 10 s and the values of one netlist run share 60 s
  (`SCHEM-TCL-003`); sandbox denials in `tcleval` values and generators
  are reported, naming the instance. A generator file over 256 MiB is
  neither read nor run (`SCHEM-LIB-012`, was `SCHEM-LIB-011` without
  `.tcl`).
- **Unknown commands in an `xschemrc` file are Tcl errors**
  (`SCHEM-LIB-006`, earlier settings kept), except the GUI-only commands
  the sky130, GF180MCU and IHP `xschemrc` files call, which do nothing.
- **`schematic reload` and `close` drop the document's editing state**:
  selection, net highlights, undo history and launcher confirmation;
  `reload` also re-reads changed symbol files.
- **`schematic netlist` and `check` can be interrupted** (`SCHEM-CMD-011`,
  no file written).
- **Exit status after a failed `xschem netlist`.** A plain `quit` keeps
  exit status 10; `quit <n>` exits with `n`, `quit 0` included (an
  explicit `quit 0` used to exit 1 after an error). With `xschem-compat`
  ON a failed headless run also prints the driver report on stderr.
- **Schematics used as symbols** draw their pins as xschem does (arrows
  and the pin label), and descending follows the instance's substituted
  `schematic` attribute; highlights cross vector instances bit by bit.
- **Netlist line feeds and flat netlists.** The `S` text and each
  `device_model` value are followed by a line feed as in xschem; flat
  netlists substitute parameters inside expressions, suffix the
  controlling sources of F and H lines and rename nodes in `V(...)`.
- **Netlister fixes found by the SCHEM golden replay**: `@#n:net_name`,
  the `expr` error text, the `tcleval` line end, `#<p>#` name lists, save
  lines, the 130-character quote rule and empty `*.PININFO` lines now
  match xschem.

### Fixed

- **Out-of-range numbers in schematic files (Q-SCHEM-34 to -37, both
  `xschem-compat` modes).** A record whose rotation or flip is outside
  16 bits is skipped; zero or negative bus counts are syntax errors and
  a stepped range with equal ends gives one element; `%` by zero gives
  `nan`; a `Bus tap` short is reported only when the tap's name differs
  from its pin's, naming the tap first. Nested instances whose symbol
  is a file next to the schematic are no longer dropped on open,
  reload or descend.
- **`schematic label` with a quote or backslash** in the name is escaped
  and reads back unchanged; so are the net labels a netlist run stores.
- **Schematic scripts cannot close or move the standard channels**
  (`SCRIPT-SANDBOX-007`).

## Unreleased (M7: extraction and netlisting, complete)

### Added

- **Circuit extraction.** `extract all`, `extract cell`, `extract parents`,
  `extract showparents`, `extract unique` and the `do`/`no`, `warn`,
  `style`, `halo`, `stepsize` and `path` options write Magic's `.ext`
  files, flat and hierarchical (interactions, `merge` records,
  hierarchical coupling, hard-way names, arrays), with subcell device
  priority. A cancelled or failed run keeps the previous `.ext` files.
- **`extresist`** builds and reduces each net's resistor network and
  writes `.res.ext` and `.res.lump`; **`antennacheck`** checks gate
  antenna ratios against the style's rules.
- **`extract length`** writes Magic's `distance` records (ExtLength.c's
  flood); **`extresist geometry`, `fasthenry` and `box`** run, with
  ResFixUpConnections' terminal renaming and devices in subcells.
  `ext2sim` follows the short mode `ext2spice short` sets, as Magic.
- **Extract button.** The desktop top bar's Extract button runs `extract
  all` on the active window's root, echoed in the console like a typed
  command, with the progress card and Interrupt; it is disabled with a
  tooltip when the technology has no extract style.
- **Extraction benches.** `perf.yml` runs `extract-bench` (`extract all`,
  flat and hierarchical `ext2spice`, `ext2sim`; gated at Magic's callgrind
  count) and `extresist-bench` (`extresist all` on a 500-cell sky130 DEF
  block; gated at its baseline + 2 %).

### Fixed

- `extresist` no longer reads past a short `substrate` or parent `connect`
  record, and a parent `use` far from the origin no longer overflows;
  layout devices add their gate and S/D capacitance to the Elmore delay.
- Hierarchical layout searches over a large array use (`extract length`,
  `extresist`, `def write` nets, `lef write` pins, the 3D view's net
  picking) visit only the elements under the search area instead of
  every element; a 10^6-element array no longer hangs.
- An unreadable `-S` symbol file is reported with the OS reason
  (`Permission denied`, `Not a directory`), as Magic does; a `-S`
  directory adds no symbols and prints nothing, as in Magic.
- `lef write` and `def write` use the selected extract style (`extract
  style`), as Magic, instead of the technology's first style.
- A netlister flag the tool rejects (`ext2spice -T`) is followed by an
  empty line before the common usage text, as Magic.
- **PDK extraction units.** With a PDK rc that runs `scalegrid 1 2`
  before `tech load` (sky130A), the extract section's micron values are
  converted with the cifoutput scale of the lambda grid, as Magic: area
  capacitances were a quarter and perimeter and fringe terms half of
  Magic's, and devices of 0.42-0.83 um were written as
  `special_nfet_01v8`. `extract style` behaves the same.
- Node capacitance to substrate is summed in Magic's flood order, so a
  shielded node keeps Magic's near-zero value.
- Netlisters on a PDK grid: device `ad`/`as`/`pd`/`ps` and the `.sim`
  `units` line use the style in use; hierarchical SPICE writes perimeters
  in microns and rounds resistor `w`/`l` as Magic; `.sim` numbers print
  the same on macOS and Linux. The netlists of the sky130, gf180mcu and
  sg13g2 standard cells now match Magic's.
- `extract` is faster (about 2.5x fewer instructions on the extraction bench), and
  `ext2spice` and `ext2sim` now run in fewer instructions than Magic.
- **Interrupting a desktop extraction.** Ctrl-C and the Interrupt card
  now cancel the running Extract job before interrupting the console, and
  the job sees the cancel inside the cell being extracted: the previous
  `.ext` is kept and no temporary file is left.
- **sky130 `sdfrbp_1` substrate name.** With magic-compat ON a substrate
  label over space beside a substrate port is renamed by `extract do
  unique` as Magic does (`VNB_uq0`); with it OFF the substrate keeps one
  name (`VNB`) (Q-EXTRACT-47, compat, approved 2026-11-30). The sky130
  standard-cell extraction now matches Magic apart from the approved
  `probec_p_8` width.
- `.res.ext` reading stops with a diagnostic past 2^24 records or 2^27
  tokens (2^22 records and 2^25 tokens for the 3D resistance overlay).

### Changed

- **`extract`, `ext`, `ext2spice`, `exttospice`, `ext2sim`, `exttosim`,
  `extresist` and `antennacheck` are registered commands.** They take
  Magic's option tables and print Magic's help and invalid-option
  messages. Every option is now implemented, and the scaffold code
  `CORE-NOTIMPL-008` is retired (never reused).
- **M7 closed (2026-11-30).** Q-EXTRACT-47 was approved on 2026-11-30
  with its recommended option, so no M7 decision is pending and the change
  is archived as `openspec/changes/archive/2026-11-30-m7-extraction`. The
  `.res.ext` record and token limits and the interim `extract` gate (at or
  below Magic stays the target, next extraction round) are confirmed.

## Unreleased (M6: LEF/DEF and OASIS, complete)

### Added

- **`lef read`, `lef write`, `lef writeall`, `def read` and `def write`.**
  They take Magic's options and print Magic's messages. `lef read` reads a
  technology LEF and cell LEF into abstract views (`-annotate` adds
  ports to existing cells), `lef write`/`writeall` write them back, `def
  read` builds a placed-and-routed layout (or annotates labels), and `def
  write` writes components, pins, vias and the nets it flattens from the
  `.ext` files of the cell. The technology file's `lef` section maps LEF
  layer names and vias. With `magic-compat` on Hefesto copies Magic's
  quirks; with it off it applies the documented fixes.
- **`oasis read` and `oasis write`.** OASIS (SEMI P39) read and write,
  equivalent to the GDS path: `oasis` takes the `gds` options plus
  `strict`, `validation`, `repetitions`, `layernames` and `circlepoints`,
  and shares the read settings with `gds`. Writes are deterministic, use
  CBLOCK compression and detect shape repetitions. The outputs are checked
  with KLayout and gdstk.
- **GDS and OASIS transcoding of read-only cells.** A read-only GDS cell
  can be written as OASIS and a read-only OASIS cell as GDS, so a vendor
  view keeps its content when it is written in the other format.
- **Opening an OASIS file.** The desktop app's File > Open and drag and
  drop recognise an OASIS file by its content, even when it is named
  `.gds`. OASIS reads and writes, `def read` and the LEF/DEF writes run on
  the Interrupt card (`def read` and OASIS show progress; `lef read` shows
  none yet).
- **`.ext` reading and flattening** (pulled forward from M7), used by `def
  write`.
- **LEF/DEF and OASIS benches.** `perf.yml` measures each workload in
  callgrind instructions (`lefdef-bench` against Magic, `oasis-bench`
  against Hefesto's GDS path) and gates it at its own baseline + 2 %
  (the baselines were recorded at the M6 exit round, from a Performance
  run on the round-6 branch).

### Changed

- **Startup prints the technology line after the command-line files.**
  `hefesto-cli` prints `Using technology "<name>", version <v>` once,
  after the files named on the command line, as Magic's Tcl startup does,
  including `Using technology "minimum", version 0.0` when nothing supplies
  a technology.
- **`lef write` and `def read -annotate` print the cells they read in
  Magic's order.** `Cell <c> read from path ...` now comes inside the
  macro's messages (after `Writing LEF output`) and between the DEF
  section counts, instead of before the command's other lines.
- **Technology lines of more than 30 words.** The first 30 words are read
  and the dropped words are reported as error `TECH-READ-002`; the load
  goes on (Magic overflows its word buffer there).
- **Input limits on hostile files.** An OASIS point list or explicit
  repetition of more than 2^24 entries drops its element
  (`OASIS-CODEC-030`); a `.ext` line of more than 128 tokens is ignored
  with warning `EXTFLAT-READ-011`; the other read and write caps are in
  `docs/contributing/security.md`.
- **`CORE-NOTIMPL-006` is retired.** Every `lef` and `def` option is
  implemented, and the code is never reused.

## Unreleased (M5: mask generation, GDS and CIF, complete)

### Added

- **Read GDS and Write GDS in the desktop app.** The File menu's Read GDS
  and Write GDS items are enabled. The native file dialogs filter
  `*.gds`, `*.strm`, `*.cal`, `*.cif` and `*.mag` (wrapper.tcl's Tk
  extension lists matched no file there). A long `gds`/`cif` read or write from the menu or the
  console keeps the window drawing: the Interrupt card shows "Writing
  chip.gds · N s" and "Completed N%", Interrupt stops the job without
  leaving an output file, and lines typed meanwhile wait until it ends.
  The card also covers a write's loading of unread cells, which Interrupt
  stops before any file is opened.
- **GDS throughput gate.** `perf.yml` measures `gds read` of
  `sky130_fd_sc_hd.gds` and the all-cells block write (with and without
  `gds merge`) in callgrind instructions against Magic (`bench/gds/`), and
  a `gds-roundtrip` job reads and writes every sky130, gf180mcu and IHP
  library GDS (decision P-24). Both tools write with the same outline
  fonts, and the gate fails when their outputs differ.

- **`gds write` and `cif write`.** `gds write` (and a bare `gds`) writes
  the window's root cell as GDS II, byte for byte as Magic does: structure
  order and names, SREF/AREF, merged polygons (`gds merge`), labels and
  label layers, read-only vendor cells copied verbatim from their source
  GDS, full library dumps, `addendum`, `abstract` and compressed output.
  `cif write` and `cif flat` write CIF with Magic's header, symbol numbering
  and call order. Neither writer changes the layout: with `magic-compat`
  OFF the UNITS follow each write's style (Q-MASK-201), colliding structure
  names are renamed with a warning (Q-MASK-209), no file is created without
  an output style (Q-MASK-219), and coordinates or array counts that do not
  fit 32 bits fail the write instead of wrapping (Q-MASK-222).
- **`gds read` and the read options.** `gds read` finds `<name>.gds`,
  `.gds.gz`, `.strm` or the name itself, and every `gds` read option
  (`flatten`, `flatglob`, `readonly`, `magscale`, `maskhints`, `rescale`,
  `warning`, `polygon subcells`, `path subcells`, `unique`, ...) works with
  Magic's argument forms. `cif read`, `cif see`, `cif paint`, `cif
  coverage`, `cif statistics` and the remaining `cif` options work too.
- **`cif unfracture`.** Merges the split tiles of each generated layer
  before output. With `magic-compat` ON the value is Magic's fourth word
  (a three-word `cif unfracture yes` only warns, Q-MASK-413) and the merge
  covers Magic's internal-unit search area; with it OFF `cif unfracture
  yes` sets it and the whole generated layer is merged (Q-MASK-415).
- **`gds-time-zone` setting.** A POSIX TZ string (for example
  `--setting gds-time-zone=UTC0`) pins the zone of GDS dates and the CIF
  header date; unset, the host zone is used, as in Magic (Q-MASK-132).

### Changed

- **Interaction operators with `magic-compat` ON.** `overlapping`,
  `nonoverlapping`, `interacting` and `noninteracting` give an empty layer,
  as Magic's cifInteractingRegions does (Q-MASK-417, compat); OFF keeps the
  region filter. MASK-OP-021 replays.
- **`squares`, `squares-grid` and `slots` with `magic-compat` ON** leave an
  earlier region's tiles marked after its cuts, as Magic's
  cifSquaresFillArea does, so a later ring-shaped region lays its own,
  overlapping cut grid over them (Q-MASK-418, compat). OFF clears each
  region. The sky130_fd_io round trips MASK-RT-sky130_fd_io-f01/-f09
  now match Magic's GDS.
- **`expand` and `unexpand` with `magic-compat` ON** follow Magic's
  dbExpandFunc: they act below instances that stay unexpanded, use its
  surround test, test only the first array element under the box, and
  `expand all toggle` expands (Q-MASK-419, compat). With OFF an expanded
  array is now searched under every element the box overlaps, not only its
  first, and each instance is acted on once per command, so `expand
  toggle` no longer undoes itself on an instance under two elements.
- **`maxrect` with `magic-compat` ON** leaves an earlier region's tiles
  marked after its rectangle, as Magic's cifRectBoundingBox does, so a
  later non-simple region's largest rectangle can lie on them (Q-MASK-420,
  compat). OFF clears each region, as before.
- **Selected instances below array elements** are found by `edit`,
  `expand selection`, `flatten -doinplace` and the `cellname` options, and
  with `magic-compat` ON they are taken in Magic's SelEnumCells order (the
  `array` queries report them in its reverse, as Magic does). With
  `magic-compat` OFF the instance id must match too, so of two coincident
  instances of one cell the selected one is used.
  `flatten`, the wiring commands and `select cell` search each cell's use
  index as Magic does.

- **File prompts and `writeall` with `magic-compat` OFF.** `promptload
  gds` reads the picked file when its root name does not find it
  (Q-MASK-136); `writeall` writes an undefined cell as an empty, stamped
  `.mag` (Q-MASK-235); and the copied SNAMEs of a renamed read-only vendor
  child are rewritten through the child's `GDS_FILE` name (Q-MASK-216).
  `promptsave gds` writes the chosen file (Q-MASK-320), and background
  DRC pauses while a GDS or CIF write runs (Q-MASK-414).
- **`gds rescale` and `cif rescale` are one setting**, as Magic's
  CIFRescaleAllow is, and a CIF read resets the once-per-read grid
  message.
- **Read messages match Magic.** GDS read errors give Magic's byte
  positions, polygons with fewer than four points and non-Manhattan
  polygons are reported (MASK-INPUT-020), labels moved onto their paint
  print Magic's "Moving label" lines (MASK-INPUT-019), and the split tiles
  of read polygons keep Magic's fragmentation (also after `scalegrid`).
- **`writeall` after a GDS or CIF read.** A modified `(UNNAMED)` cell is
  no longer written to `(UNNAMED).mag`: `writeall force` reports `Can't
  write file named '(UNNAMED)'`, and a chosen write asks for a file name.
  With `magic-compat` ON a used but undefined cell is written as Magic
  writes it (an empty cell whose timestamp stays 0).
- **Generation errors become feedback.** The errors of `gds write`, `cif
  write`, `cif flat` and the `cif` previews ("parent and child disagree on
  CIF") are added as feedback areas when the command finishes, and every
  write counts in `cif statistics`.
- **`cif see` and the other previews read unread subcells** within the box
  before generating, as Magic does.
- **Saving restamps read-only vendor cells.** `save` and `writeall`
  recompute a read-only cell's content-hash timestamp from the GDS file its
  `GDS_FILE` names, as Magic's DBUpdateStamps does.
- **Generated mask layers keep their split tiles apart.** Mask planes are
  painted without merging collinear triangles, as Magic's CIF planes are,
  so GDS boundary counts and CIF polygons of non-Manhattan layouts match
  Magic's.

- **Use enumeration order follows Magic's bplane.** Searches over cells
  with ten or more uses now enumerate them in Magic's binned order after a
  partial search, and a use whose child's bounding box changes is
  re-placed when its new box differs from the old extended box, as Magic
  does; GDS SREF and CIF call order will follow it. With `magic-compat` OFF
  uses enumerate in reverse creation order, and the DRC interaction area no
  longer includes Magic's phantom area at the origin (Q-MASK-400). The
  `.mag` read's id uniquification, flatten, selection, `what`, hints and
  the DRC reports now enumerate in the index order as well; connectivity
  searches still keep the M4 order.
- **The cifinput section is read at tech load.** Its messages are printed
  at load, the input styles follow every grid change (tech load lambda,
  `scalegrid`, a finer-grid `.mag` read), and `cif istyle <name>` selects
  an input style by unique prefix, or by exact name when it is a prefix of
  several (Q-MASK-303, a fixed deviation from Magic: `cif istyle gds`
  with a `gds2` style present selects `gds`). `cif list istyle`,
  `cif listall istyle` and `cif scale in` read the loaded styles. Changing
  `magic-compat` re-reads the section (Q-MASK-300, Q-MASK-302). A
  cifinput statement before the first `style` line now fails the load
  with `magic-compat` ON, as in Magic; with it OFF the statement is
  ignored with a warning (MASK-INPUT-018, Q-MASK-32).
- **DRC checks mask-layer rules.** The drc section's `cifwidth`,
  `cifspacing`, `cifarea` and `cifmaxwidth` rules (for example sky130's
  `cifmaxwidth` and `cifspacing` rules) now report errors, generated on
  the bound cifoutput style as Magic's drcCifCheck does. With
  `magic-compat` OFF error boxes are rounded outward to the internal grid
  instead of truncated (Q-DRC-13). Coordinate units in DRC output follow
  the current `cif ostyle`. Under `drc euclidean on` a mask-layer corner
  distance of 4096 mask units or more keeps its full value with
  `magic-compat` OFF; ON still wraps it modulo 4096, as Magic does
  (Q-DRC-27).
- **The cifoutput section is read at tech load.** Its messages are printed
  at load, before the drc section's, and a cifoutput statement before the
  first `style` line fails the load (Q-MASK-17), as in Magic. The DRC
  `cif*` style catalog is read through the same reader: a style without a
  `scalefactor` now has reducer 0 and the `slots` values count in the
  reducer, as in Magic. `cif ostyle <name>` reloads a DRC style whose
  `cifstyle` names the selected style, as Magic's DRCReloadCurStyle does.
  Grow, shrink, bridge and bloat distances past the usable plane
  (1073741818) are rejected with a message instead of overflowing, in both
  `magic-compat` settings (Q-MASK-30, a fixed deviation from Magic).
  The native gridlimit warning (MASK-STYLE-004) now applies only to
  styles that use `bloat-all`, so `cif ostyle density` and
  `cif ostyle metfill` on the PDKs are quiet (Q-MASK-8). A unit
  normalisation that truncates a style's scale factor, as Magic's does
  (a 10/10 `bloat-all` style under `scalegrid 1 3` becomes 3/10), is
  reported with `magic-compat` OFF (MASK-STYLE-007, Q-MASK-29).
- **GDS stream layer and vendor content stamps.** The GDS record layer
  (gzip input, `real8` and date encoding) and the content stamps of vendor
  GDS cells are in place for the coming `gds read`.

### Fixed

- **GDS and CIF reads of nearly parallel 45-degree edges** tile the read
  planes as Magic does: read-plane triangles get their own budget (up to
  1024 pieces each from a per-read pool) instead of the 512-piece database
  limit, which filled long chains as rectangles and changed the derived
  layers of gf180mcu_fd_io's POWER_RAIL_COR_1 (Q-MODEL-37, fix). A
  read-unit rescale and a flatten copy repaint the read planes' triangles
  with the same budget.
- **Operator errors of a write reach the feedback list.** A
  `no room for contacts in area!` from `squares`, `squares-grid` or `slots`
  during `gds write` or `cif write` is now a feedback entry, as in Magic,
  not only a line on the console.

- **GDS read of rotated or mirrored arrays.** Flatten copies and
  copy-up copies of an AREF land on the right elements: the element
  offset is applied in the child's coordinates, as Magic does. Before,
  a rotated array's copies went onto other paint (159 extra "no room for
  contacts" problems in sky130_fd_io's hvc_clampv2).
- **The `5000 uses` progress line of a GDS read** is printed for every
  structure that reaches 5000 uses, not only for the first.
- **`cif statistics` counts the tiles OR-ed into existing planes**, as
  Magic's CIFGen does, so its tile-operation counts match Magic's.
- **`writeall` and `save` of an unavailable cell read its existing
  `.mag` first**, so the written file keeps the cell's paint (Q-MASK-234,
  both `magic-compat` settings).
- **`expand` searches the use index under the box**, as Magic's
  DBExpandAll does, so after a partial `expand` `gds write` and `cif
  write` emit sibling structures in Magic's order. `select` at a point
  and `delete`, `copy` and `move` of selected cells make Magic's searches
  of the use index too.
- **Every hierarchical search goes through the use index of each cell it
  descends into**, as Magic's DBTreeSrTiles, DBTreeSrLabels and
  DBTreeSrCells do: `select area`, `what` and the connectivity searches
  bin a cell's index as Magic's do. `delete`, `move`, `identify` and the
  array report find a selected cell from its first element's corner,
  through every child there, as Magic's SelEnumCells does. With
  `magic-compat` ON, `expand` and `unexpand` also search below unexpanded
  instances, in the frame of the first array element under the box.
- **A GDS read finds a duplicate placement after a grid subdivision** in
  the same structure ("placed on top of itself"); it was kept before.
- **The desktop's background DRC link to GDS and CIF writes is undone
  before the DRC pump goes away**, so a write ending while the window
  closes no longer resumes a destroyed pump.
- **Array overlap no longer overflows.** The use index and the DRC
  computed the array elements under an area in 32 bits; one 64-bit
  routine now serves the use index, DRC, mask flattening and the writers.
- **Writing a deep hierarchy is no longer exponential.** Loading the cells
  under the written cell re-descended into every use, as Magic does, so a
  cell placed twice at every level of a deep hierarchy took 2^depth steps;
  `gds write` and `cif write` now skip visits that cannot change anything,
  with the same cells read in the same order. Placing a cell in such a
  hierarchy (the recursion check) was exponential too. A write can be
  cancelled while it loads cells, and the hierarchy depth limit of the
  writers is now 1024 levels, the mask generators' limit.
- **GDS writes fail cleanly on values outside 32 bits.** A merged polygon
  or label whose coordinates do not fit no longer leaves a partial element
  in the file, and the error names the cell and the exact value.
- **CIF label layers with a scale factor.** With `magic-compat` ON a
  `labellayer` tile is written as Magic writes it, multiplied by the
  style's scale factor (Q-MASK-338); with it OFF it is written in
  the units of the geometry. `cif flat` with `magic-compat` ON processes
  timestamp mismatches after the write, as Magic does.
- **Large inputs.** `cif read` refuses a file larger than 2 GiB before
  reading it (CIF-READ-010), and copying a read-only vendor cell streams its
  records instead of holding the whole structure in memory.
- **Reading many huge triangles no longer takes seconds or minutes.** A
  paint repainted each contact image under it as a paint of its own, each
  allowed the full 512 pieces over crossed triangles, and a record of a
  type-list section paints every type, so a 354-byte `.mag` file with a
  large `magscale` took about 12 s to read and a few kilobytes of such
  records over two minutes. A paint now shares its 512 pieces with the
  images it repaints, and the paints of one `.mag` read share a pool of 512
  pieces plus 16 per record; such files read in about 0.1 s. Ordinary
  triangles use at most 16 pieces and paint exactly as before (Q-MODEL-36,
  a fixed deviation from Magic).
- **Reading a huge triangle no longer takes seconds.** Each piece a
  triangle paint descends into over crossed triangles works next to the
  tiles the pieces before it left, so one paint cost the square of the
  4096-piece limit, and a `.mag` file with a large `magscale` that paints
  such triangles on several layers took about 10 s to read. The limit is
  now 512 pieces, and the merge after a paint no longer moves the plane's
  search hint onto a large tile far from the next contact image to
  repaint; the file reads in 0.3 s. Ordinary triangles never come near
  the limit and paint exactly as before (Q-MODEL-35, a fixed deviation
  from Magic).
- **Painting a huge triangle no longer overflows the stack.** Painting a
  triangle over existing triangles on the opposite diagonal recursed once
  per piece left on the diagonal, as Magic does, and that depth grows with
  the triangle's size: a `.mag` file with a large `magscale` crashed on
  read. The pieces are now kept on a heap stack and processed in the same
  order, so ordinary triangles paint exactly as before. One paint
  processes at most 4096 such pieces; past that a piece is filled as a
  rectangle and reported off grid, as for a piece too small to quarter
  (Q-MODEL-34, a fixed deviation from Magic).
- **Painting up to the edge of the plane no longer crashes.** A paint or
  erase that touched the plane's edge without covering the whole plane
  dereferenced the boundary tiles while merging split tiles.
- **Malformed CIF and GDS input stays bounded.** CIF integers saturate at
  2^61, so box, flash, area-label and call-translation sums cannot overflow;
  redefining one CIF symbol many times no longer takes quadratic time; a
  vendor `.gds.gz` is scanned for content stamps one record at a time
  instead of being inflated whole; a `GDS_START` of -2^63 and an oversized
  temporary read scale no longer overflow; and a gzip member boundary one
  byte before the edge of the 1 GiB inflate window no longer ends the
  stream early. Flatten copies of a GDS read share one budget of 2^26 tile
  paints, so a large `gds flatglob` cell in big arrays is skipped with
  GDS-READ-011 instead of repainting without bound.
- **Contact-cut values past the plane are refused.** A `squares`,
  `squares-grid` or `slots` value above 1073741818 in a `cifoutput` style
  is an error (`Square border must be at most 1073741818.` and the like)
  and the statement is dropped, rescaling keeps the values within that
  bound, and the cut operators compute their sums in 64 bits, so mask
  generation no longer overflows on them. A `cifoutput` `scalefactor`
  above 1073741818 is refused as a `cifinput` one is, and the style uses 1
  (Q-MASK-35, approved; Magic overflows there).
- **A huge `repeat` count no longer hangs a technology load.** One read
  spends at most 100000 lines in `repeat` passes; past that the load
  warns (TECH-REPEAT-003) and reads the rest of the file once. Real PDK
  files repeat about a hundred lines (Q-TECH-33, approved).
- **Grow distances past the plane are refused in `cifinput` styles.** A
  `grow`, `grow-grid` or `shrink` distance above 1073741818 is an error
  (`Grow/shrink distance must be at most 1073741818.`) and the statement
  is dropped, as in `cifoutput` styles; a read's grid subdivisions and
  rescales keep input distances within that bound, and the grow, shrink
  and grow-min operators compute their edges in 64 bits, so a GDS or CIF
  read no longer overflows growing a layer (Q-MASK-36, approved; Magic
  overflows there).

### Security

- **Deep hierarchies no longer overflow the stack in `expand` or the
  selection's instance search.** Both descend at most 1024 levels;
  `expand` and `unexpand` report VIEW-EXPAND-003 when they stop.
- **Compressed GDS input is capped.** A `.gds.gz` inflates to at most 256
  times its compressed size (at least 1 GiB); past that the read stops
  with GDS-STREAM-006 instead of filling memory. New fuzz targets cover
  the GDS and CIF readers and the `cifoutput`/`cifinput` sections
  (`docs/contributing/security.md` "Layout input").
- **Placing many uses in one cell is no longer quadratic in the use
  index.** Each placement made the index rescan the cell's whole use
  list (M5-S3): reading a GDS structure with about 105 000 uses took
  more than 1200 s. The GDS reader also checks duplicate placements
  against the uses it placed in the structure being read, and places a
  use without generating a default id first (Magic's reader makes the use
  with no id), so such a read now takes seconds.

## Unreleased (M4: scripting)

### Changed

- **Confirmations that cannot be asked follow `magic-compat`.** In a
  session with nobody to answer (a `-dnull` script, a headless run),
  `tech load` over painted layout, `save NAME` over another existing file,
  `flush` of a changed cell, losing an edited color map on `quit` or `load`,
  and `quit` with modified cells go ahead with it ON, as Magic does, and are
  declined with it OFF. An answered "no" declines in both.
- **`quit` asks before losing modified cells.** Without `-noprompt` it
  asks `N Magic cells have been modified. Do you want to exit magic and
  lose them?`, as Magic does; "no" keeps the session (on iPadOS, the
  project stays open).
- **`cellname list childinst` and the `save` file-name answer follow
  `magic-compat`.** With it ON the children are listed in Magic's
  instance-identifier hash order and an answered file name keeps its first
  7 characters, as in Magic; with it OFF the list is in placement order and
  the whole answer is the name.
- **DRC throughput is gated on instruction count.** CI fails when one DRC
  pass of the reference block takes more than the M3 baseline of 12.14
  billion instructions + 2 %; the time ratio to Magic is reported for
  information.
- **`cellname list filepath` and `readspice` bus brackets follow
  `magic-compat`.** With it ON, `cellname list filepath` returns the whole
  stored path, as Magic does, and a netlist pin `D[0]` never matches the
  layout port `D<0>` (Magic's bracket-map typo). With it OFF, the first
  returns the directory and the bracket map works as intended.
- **The eight IHP sg13g2 fixed devices are native generators.** With
  `magic-compat` ON the result is Magic's; with it OFF the device is placed
  in the edit cell and the window, edit cell and box are kept.
- **GUI scripts run headless in `hefesto-cli --magic -d X11`.** A model of
  Tk's widget tree stands in for the wrapper window, so wrapper.tcl's tags,
  menus and dialogs work without a display.

- **Desktop: Place device has a filter field; the label popover closes on
  a click outside.** Both are now Raven popovers (Raven is pinned at
  v0.2.3). In Place device, typing filters the PDK's devices, Up/Down move
  the highlighted device and Return places it; Escape or a click outside
  closes it. The label popover also closes on a click outside, issuing
  nothing, like Escape and Cancel.
- **Desktop: dragging a panel header shows where it will dock.** A dashed
  band at the dock edge ("Drop to dock on the right"), the outline of a
  floating target, and the dock the panel came from. A panel docked again
  after floating now takes its dock's size and position (it sat offset in
  an oversized dock before).
- **Desktop: the script consent prompt is an alert sheet.** It has the
  shield icon, the PDK's origin in an inset block, and Don't run on the
  left. The Interrupt card sits at the top centre of the canvas. In the
  PDK panel, each row's install state no longer covers its scripts state.
- **Desktop: the PCell dialog, text helper, reorder dialog and Cells
  manager follow their design boards** (compact keys, monospaced values,
  buttons on the right; the Cells list fits the cell name).
- **Desktop: scripted input and captures for checks.** `--input 'move X,Y;
  down X,Y; up X,Y; key [MOD+]NAME; text T; wait MS'` plays pointer and key
  events and prints where each panel ended up. `--press X,Y` holds the left
  button (to open a menu). `--menu-bar-in-window` draws the menu bar inside
  the window on macOS. `--capture-window pcell|texthelper|reorder` saves a
  utility window.

- **Desktop: the undo history names each step after the command that made
  it** ("↶ paint metal1", "Undid paint metal1 · 3 more steps"), and pressing
  and holding Undo for half a second opens it (a shorter press still
  undoes).
- **Desktop: Tab completes in the Tcl console** the command, procedure or
  `$variable` name before the cursor from the project's interpreter; several
  matches are listed in the transcript.
- **Desktop: a script that runs longer than 2 s dims the canvas** under its
  Interrupt card, and the canvas shows the script's edits as it goes. The
  script-consent prompt names what the startup file runs next ("sky130A.tcl +
  8 part files") and whether the store release's digest verified.

- **`hefesto-cli` runs `-c`, script files, standard input and
  `--interactive` as Tcl outside `--magic` mode too.** Each complete command
  runs in the project's sandboxed interpreter and its non-empty result is
  printed, as in a Tcl console (`-c "tech name"` prints the name). Before M4
  these lines went through Hefesto's own command reader with no Tcl
  substitution or result printing. In `--magic` mode only `puts` prints, as
  in Magic's batch mode. A Tcl error stops that source at its line, and a
  command that fails quietly still makes the run exit 1. See
  `docs/building.md`, `hefesto-cli`.
- **Lines typed in the desktop command bar and console are Tcl.** Braces,
  double quotes, `$` and `[...]` follow Tcl's quoting rules, as in Magic's
  Tcl console: `label {two words}` labels with two words, and a `$` or `[`
  meant literally needs braces or a backslash.
- **`shell` runs nothing, from any origin.** Magic's `shell` runs a command
  in an operating-system shell. Hefesto runs no external program (decision
  X-3), so `shell` now fails with `SCRIPT-SANDBOX-001` ("process execution
  is not permitted") when you type it in the console, the command bar or
  hefesto-cli, as it already did for scripts, key macros and plugins. The
  default `L` key macro (`shell ls`) reports the same error.
- **Key and button macros, key-binding files, menu items and manager
  buttons are Tcl too.** `$`, `[...]` and backslashes follow Tcl's rules in
  them. A key-binding file runs only its `macro` and `imacro` lines; any
  other command in it is reported (`UI-USAGE-001`) and does nothing. A
  quiet engine failure still shows the line as failed.
- **While a script runs, the layout takes no input.** A long PDK script, a
  menu callback or a console command now draws frames as it runs; after 2 s
  an Interrupt card (also Ctrl-C) stops it. Clicks, key macros and menu
  items in the meantime run nothing (`SCRIPT-TCL-004`); lines typed in the
  console or command bar wait and run after it. The edits of an
  interrupted console command are undone in one step.
- **A layout whose PDK scripts you declined is read-only.** It opens with
  the `minimum` technology, the editing tools and File › Save are off, and
  nothing writes it (`SCRIPT-TRUST-005`). "Review scripts…" asks again and
  reopens it with its technology when you allow the scripts.
- **Layer toolbar reorder dialog.** "Group selected" makes the selected
  layers adjacent in the first one's toolbar row, and "Move layer" moves a
  layer to a new position; Magic's two buttons only print the selection.
  Groups affect the order only, and the dialog selects one row at a time.
- **PCell dialog.** Create with the default instance name issues
  `magic::gencell_create <type> <lib> {k v …}`, because Magic's
  `magic::gencell <lib>::<type> {} k v …` only opens the dialog. A named
  instance issues `magic::gencell <lib>::<type> <inst> k v …`. The dialog
  stays above every window, not only Hefesto's, until the Raven toolkit has
  owned utility windows.

### Fixed

- **A `.mag` subcell placed outside the usable plane is ignored with an
  error** instead of overflowing coordinates. A `use` block whose
  `transform` translation or `box` lies beyond ±1073741818 (after scaling)
  is skipped with `Ignoring subcell C of P: its transform or box lies
  outside the usable plane`, and the rest of the cell is read.
- **The color-map size limit is checked by the reader itself.** A `.cmap`
  that declares more entries than the limit (2^24, or a smaller limit the
  caller sets) reports `Color map file "F.cmap" has too many colors` before
  any memory is allocated, including when the index sits on the second
  part of a line longer than 127 characters.
- **Background DRC no longer stalls after `drc on`.** If the checker found
  nothing to do (for example with DRC off) at the same moment a command woke
  it, it could go to sleep with squares still pending, until the next edit.
- **"(UNNAMED)" no longer stays in the Cells manager** when the desktop
  app is started with a cell on the command line: the window's empty
  startup cell is replaced by the loaded cell, as in Magic.
- **The canvas keeps its view when it is resized after you start working
  in it.** Opening the console (for example on an error) between a wiring
  press and the pointer moves refitted the view, so the leg went south
  instead of east. The view is now refitted on resize only until the first
  press in the canvas; after that the layout under every pixel stays put.
- **DRC on sky130 standard cells is fast again.** Copying mask hints into
  the DRC's interaction area cost quadratic time in the number of hinted
  cells; a block check is back to about 0.7 × Magic's time on x86.
- **Tag scripts run in the frame of the code that ran the command**, as in
  Magic: a tag fired from a procedure sees `info level` and its locals.
  GUI sessions no longer print "Box tool must be present" twice when a
  PCell is placed without a box.
- **`array`, `delete`, `copy`, `move`, `stretch`, `clockwise`, the flips and
  `orient` without a box print "Box must be present"**, as Magic does.

- **Moving, copying, deleting, rotating or arraying before anything was
  ever selected no longer crashes.** `box 0 0 0 0; delete` in a fresh
  session (or a device script that runs `array` first) crashed
  `hefesto-cli`; these commands now see an empty selection, as in Magic.
- **`cellname create` of an existing cell does nothing**, as in Magic,
  instead of failing with `cell "..." already exists` (a second generated
  device with the same parameters hit it).
- **Commands that need the box in the edit cell print Magic's text.**
  `paint`, `erase`, `label`, `port` and the other editing commands say `Box
  must be present` when there is no box; `box`, `select box` and `element
  inbox` keep `Box tool must be present`.
- **`readspice` and `mazeroute` are global Tcl commands**, as Magic's
  `readspice.tcl` and `mazeroute.tcl` define them, so scripts can call them
  unqualified.
- **`--diagnostics=magic` no longer prints the native-generator fallback
  note** (`PCELL-NATIVE-001`), which Magic has no equivalent of.
- **A cell named on the command line that does not exist is reported as
  Magic reports it**, without the extra "The cell was already read and
  points to conflicting location" message, and a `.mag.gz` name is shown
  without its extensions (`File /w/inv couldn't be read`).
- **`load` removes the untouched `(UNNAMED)` cell when a display is
  running**, as Magic does under X11, so the desktop's Cells manager no
  longer lists it; `hefesto-cli` (no display) keeps it, as `magic -dnull`
  does.
- **`hefesto-cli --interactive` with standard input from a character
  device such as `/dev/null` ends at end of input on macOS** instead of
  waiting forever.
- **`file link NAME` and `file readlink NAME` with a NUL character in NAME
  fail with "no such file or directory"** instead of crashing: Tcl 8.6.16
  passes a NULL path to `readlink()` there.
- **Outline fonts with far-apart curve control points** no longer trigger
  undefined integer overflow while flattening Bézier curves; the points
  wrap as Magic's C arithmetic does.

### Security

- **A script can no longer corrupt memory with `catch`.** In the embedded
  Tcl 8.6.16, `catch body var` where `var` cannot be set (for example
  `catch nosuchcmd nosuchns::v`) read the interpreter result after it had
  been freed. Hefesto now carries a fix for Tcl
  (`third_party/patches/tcl/`); the script gets Tcl's usual
  `can't set "nosuchns::v": parent namespace doesn't exist` error.
- `--trust-pdk <family|variant>` also trusts a copy of that PDK found
  outside the PDK store, for example a tree named by `-rcfile` or
  `PDKPATH`. This is a documented, accepted limit (S-12 in
  `docs/contributing/security.md`): name only PDKs you mean to run.
