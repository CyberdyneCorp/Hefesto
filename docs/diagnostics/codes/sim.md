# Diagnostic codes: sim area

Codes `SIM-<TOPIC>-<NNN>` emitted by `src/core/src/sim/` (simulation: the
engine interface and job manager, deck preparation, results, probes, the
`sim` command, run sets and measurements;
`openspec/changes/m9-lvs-simulation/design.md` D3). Conventions and the
renderings are described in [../codes.md](../codes.md).

The area's table is assembled by `src/core/src/sim/codes.cpp` (owner:
SCAFFOLD) from one fragment per subdirectory, each owned by its workstream.
The rows are sorted while compiling (`src/core/src/diag/sorted_codes.hpp`):

| Fragment | Topics | Owner |
|---|---|---|
| `src/core/src/sim/engine/codes.inc` | `SIM-ENGINE-*` | SIMENG |
| `src/core/src/sim/deck/codes.inc` | `SIM-DECK-*` | SIMDECK |
| `src/core/src/sim/result/codes.inc` | `SIM-RESULT-*` | SIMRES |
| `src/core/src/sim/probe/codes.inc` | `SIM-PROBE-*` | SIMPROBE |
| `src/core/src/sim/cmd/codes.inc` | `SIM-CMD-*` | SIMCMD |
| `src/core/src/sim/runset/codes.inc` | `SIM-RUNSET-*` | SIMADV |
| `src/core/src/sim/meas/codes.inc` | `SIM-MEAS-*` | SIMMEAS |

The M9 scaffold (tasks.md 4.1, 4.2) declared no code. While M9 was in
progress, a function the scaffold declared before its workstream implemented
it failed with the core code `CORE-NOTIMPL-009` ([../codes.md](../codes.md)).
That code is retired (M9 round 11): no sim path reports it, and `sim opt`,
the last user, answers `SIM-CMD-016` until M11.

Each resource cap of design D18 (prepared deck, deck include depth, IPC
frame, worker start-up and heartbeat, result memory, points per run set,
Monte Carlo samples, raw import) gets its own code from the workstream that
enforces it.

## SIMENG

Codes of the engine interface, the worker client, the job manager and the
worker pool (`sim/engine/`; capability simulation-engine-embedding).

`SIM-ENGINE-001` to `-029` belong to the worker client of SIMD
(`sim/engine/worker_engine.cpp`, task 5.4) and the developer-build
in-process host (`src/simd/devhost/`); `-030` to `-059` to SIMENG (the job
manager and the pool, task 5.5).

- `SIM-ENGINE-001`: `make_worker_engine` got no worker host, or the
  developer host could not load the plugin or create the engine (one per
  process). A host that cannot create processes reports the platform's
  `PLATFORM-UNSUPPORTED-001` instead.
- `SIM-ENGINE-002` to `-008`: the faults of "Crash containment on desktop"
  and "Worker channel limits". The worker is terminated, `on_state` reports
  `failed`, and every later call fails with the same diagnostic, whose text
  starts with `simulation engine terminated` and ends with the worker's last
  error-stream lines (at most 50). `-002` no handshake within 10 s, `-003`
  another protocol version, `-004` a malformed frame (also a second hello, a
  frame of the core's direction, an inconsistent vector chunk or count),
  `-005` a frame above the 64 MiB limit, `-006` an unknown frame kind,
  `-007` no heartbeat for 10 s, `-008` the worker exited or crashed or its
  engine faulted (controlled exit, cancellation timeout).
- `SIM-ENGINE-009`, `-010`: the engine rejected the deck or a command; the
  text is the engine's message. The engine stays healthy: the job manager
  fails a job whose deck was rejected (with its error lines) and keeps the
  worker, and returns a rejected pause or resume to the caller without
  changing the job.
- `SIM-ENGINE-011`: `engine busy`, a command other than a halt while the
  background analysis runs ("Engine threading model").
- `SIM-ENGINE-012`: `vectors()` before any run has ended.
- `SIM-ENGINE-013`: the worker sent more result vectors before `VectorsDone`
  than the result budget (4 GiB by default; each vector counts its values
  and 64 bytes); a fault like `-002` to `-008`.
- `SIM-ENGINE-030` `simulation engine terminated`: a fault of the job's
  engine (a crash, a controlled exit, a missed heartbeat or a bad frame,
  reported as `EngineState::failed`, or an error returned by an engine call
  other than `-009` to `-011`). The job fails, the engine is discarded, and
  the next job runs in a new one (D-25 (a)). The cause (the engine's own
  diagnostic, first line) and the job's error lines follow as further
  diagnostics.
- `SIM-ENGINE-031` `simulation engine unavailable: <reason>`: no engine could
  be started for the job (no engine host, or the host failed).
- `SIM-ENGINE-032`: one error-stream line of a failed job (ngspice's
  `stderr ` lines, the last 50; for a completed run only those starting with
  `Error`).
- `SIM-ENGINE-033` `worker count <k> is above the maximum <N> of this host;
  the pool keeps <N> workers`: a worker setting larger than the pool formula
  allows is refused ("Setting cannot raise the pool").
- `SIM-ENGINE-034` `no job <id>`; `SIM-ENGINE-035` `job <id> is not running`
  (or `not paused`) for cancel, pause and resume; `SIM-ENGINE-036` `job <id>
  already exists` for a run-set point id in use.
- `SIM-ENGINE-037` `the run produced no plot`: the run ended without `Error`
  lines but left no result vectors, so the job fails ("Job lifecycle").

M9 R2: no new SIMENG code. A worker that floods state frames is bounded by
coalescing, not by a diagnostic: past `kMaxQueuedStateEvents` (4096) state
events between two polls, a connection's later states collapse into
`running` and its last state (or `failed`), so the job ends as the full
sequence would end it. A job cancelled while it loads ends `cancelled`
without a diagnostic; the factory's failure on the loader thread is still
`SIM-ENGINE-031`.

M9 R2 fix pass:
- `SIM-ENGINE-038` `job id '<id>' is not a single safe path component`: a
  job id (from the testbench and corner, or a run-set point id) names the
  job's folder in the result store, so it must be 1 to 255 bytes, not `.`
  or `..`, with no `/`, backslash, `:` or control character.
- `poll()` applies at most 4 batches of events (`kMaxPollPasses`) and
  returns, so a worker that keeps sending cannot hold the owning thread.

M9 R3 (Q-SIM-25, approved 2026-11-27):
- `SIM-ENGINE-039` `<limit> <value> is refused: it must be between 1 and
  twice the default <default>`: `JobManagerOptions::max_log_bytes` (default
  64 MiB, the in-memory job log; later lines are counted in `log_dropped`)
  or `result_budget` (default 4 GiB) is zero or above twice its default
  (design D18). The default is used and the diagnostic is
  `JobManager::limits_diagnostic()`.
- A run-set point id whose job ended `failed` or `cancelled` may be
  submitted again (resuming a run set, "re-run point").

## SIMDECK

Codes of deck preparation (`sim/deck/`; capability
simulation-netlist-preparation). M9 R2 (task 13.1): the `spice` and `raw`
sources.

- `SIM-DECK-001` `File not found: <path> (<file>:<line>)`: an `.include`
  that does not resolve (relative paths against the including file's
  directory, the deck's against the testbench folder), or one that names no
  file.
- `SIM-DECK-002` `include depth limit <n> exceeded by <path> (<file>:<line>)`
  ("Deck limits": 32 by default, set by `DeckLimits`); an include loop
  ends here. The top file is the first level: the raw deck, or the DUT file
  of a `spice` source (M9 R2 fix pass; before, a raw deck was level 0).
- `SIM-DECK-003` `prepared deck larger than the limit of <n> bytes in <file>`
  ("Deck limits": 256 MiB by default).
- `SIM-DECK-004` `Control command '<cmd>' is not allowed in simulation decks`
  (Q-SIM-9): `shell`, `cd`, `codemodel`, `osdi`, `pre_osdi`, `load`,
  `source`, `write`, `wrdata` or `quit` in a `.control` section, also in an
  included file and also with `allowControl` on; since M9 R11 (R10-SEC-5)
  also `edit`, `aspice`, `rspice`, `gnuplot`, `hardcopy` and `set unixcom`
  in any case, and `Output redirection '<redirection> <target>' outside the
  job folder is not allowed in simulation decks` for a `>`, `>>`, `>&` or
  `>>&` whose target is absolute, `~`, a `$` variable or has a `..` part.
- `SIM-DECK-005` (warning) `Removed .control section (lines <a>-<b>)`.
- `SIM-DECK-006`: a `.subckt` without its `.ends`, or an `.ends` without its
  `.subckt`.
- `SIM-DECK-007` `undefined subcircuit '<name>' called at line <n>`; not
  checked in a deck with `.lib` lines (a deviation: the spec exempts only
  the names PDK libraries define, which are not known before task 13.2).
- `SIM-DECK-008` `Deck has no analysis`; `SIM-DECK-009` `Deck does not end
  with .end` ("Raw decks").
- `SIM-DECK-010` `Source <name>: <reason>` ("Stimulus definitions": a
  decreasing PWL, a negative PULSE tr, tf or pw, a missing node, a name not
  starting with V or I, a name used twice, a wrong value count).
- `SIM-DECK-011` `Unknown DUT port <name>`; `SIM-DECK-012` (warning) `Port
  <port> left unconnected` ("Testbench composition").
- `SIM-DECK-013`: the DUT file does not define the testbench's subcircuit,
  or the deck context has no file system.

M9 R2 fix pass (review of PR #132):
- `SIM-DECK-014` `include count limit <n> exceeded by <path> (<file>:<line>)`:
  more than 65 536 include reads in one deck (`DeckLimits::max_includes`;
  the standing rule on crafted-input limits, as `LVS-READ-025`).
- `SIM-DECK-015` `line <n> of the deck holds a newline, carriage return or
  NUL character`: checked on the whole deck before sanitisation, so no
  testbench string can carry lines past Q-SIM-9.
- `SIM-DECK-016` `.lib file <path> is outside the PDK store (<file>:<line>)`:
  until task 13.2 inlines and sanitises library files, a `.lib <file>
  <section>` must name a file below `DeckContext::pdk_store`. A relative
  file is made absolute against the directory of the file that holds it.
- `SIM-DECK-017` `<limit> limit <n> is zero or above twice its default <d>`:
  a deck limit may be lowered, or raised up to twice its default (D18).

M9 R5 (task 13.4): the `layout <cell>` source. `SIM-DECK-013` also covers
`a layout source needs the editor and a file system` and `subcircuit <cell>
is not defined in the netlist of layout <cell>`; `SIM-DECK-017` also covers
the `net map` limit.
- `SIM-DECK-018` (warning) `Renamed node <old> to <new> (case collision)` or
  `Renamed instance <old> to <new> (case collision)` ("Case-collision
  handling", Q-SIM-6).
- `SIM-DECK-019` (warning) `Simulating stale extraction of <cell>`: the
  testbench reuses the existing extraction (`sim dut layout <cell> -reuse`).
- `SIM-DECK-020` (warning) `net <name>: no layout name (<reason>)`, `net
  <name>: the netlister's map has no layout point`: the map entry keeps an
  empty layout name ("Net name map").
- `SIM-DECK-021` `resistance extraction of <cell> failed`: mode `rc`'s
  `extresist` run failed without a message of its own (otherwise its
  message is the diagnostic).
- `SIM-DECK-022` `net map limit <n> exceeded by layout <cell>`: more than
  4 194 304 net-name map entries and subcircuit instances
  (`DeckLimits::max_map_entries`; standing rule on crafted-input limits).

M9 R7 (SIMCORE, tasks 13.1 and 13.2): model library resolution and the
bundled descriptors.

- `SIM-DECK-023` `Unresolved variable $<VAR> in <file>`: an `.include` or
  `.lib` file starts with a variable other than `$PDK_ROOT` (the PDK store)
  or `$PDKPATH` (the PDK's folder in it); the process environment is never
  read ("Model library resolution", Q-SIM-13). `$PDK_ROOT` or `$PDKPATH`
  without a PDK store gives `Unresolved variable $<VAR> in <file>: no PDK
  store` (M9 R7 fix pass; the path is never taken from the filesystem
  root).
- `SIM-DECK-024` (warning) `Cannot find included file <f> (from <file>);
  the line is commented out`: a schematic source's deck names a file found
  neither next to its including file, nor in the descriptor's model folder,
  nor in the project folder; the line becomes `* hefesto unresolved: <line>`
  (proposed row R7-SIMCORE-2). Other decks fail with `SIM-DECK-001` or
  `SIM-DECK-016` as before.
- `SIM-DECK-025` `no bundled model descriptor for PDK <pdk>`:
  `ModelDescriptor::load` knows sky130A/B, gf180mcuC/D and sg13g2 (also
  `ihp-sg13g2`). A testbench with another PDK name is prepared without a
  descriptor (no model lines, `set ngbehavior=hsa`).
- `SIM-DECK-026` `PDK descriptor command not allowed: <cmd>`: a descriptor
  init command other than `set`, `unset` or `option` ("PDK initialisation
  commands"); since M9 R11 also `pdk import` of a version whose variant
  ships `libs.tech/hefesto/simulation.json` with such a command (the
  imported version is uninstalled again).
- `SIM-DECK-027` `PDK descriptor <path> is malformed: <reason>` (M9 R11):
  that file is not a JSON object whose optional `initCommands` is an array
  of strings, or is larger than 1 MiB (a crafted-input limit, both modes).

## SIMRES

Codes of result storage, raw files, CSV export and waveform measurements
(`sim/result/`; capability simulation-analyses-and-results). M9 R2 (task
13.3).

- `SIM-RESULT-001` `<file>:<line>: expected "<token>"`: a malformed raw file
  ("Raw file import").
- `SIM-RESULT-002` `<file>: binary data ends after point <k> of <n>`.
- `SIM-RESULT-003`: a raw file above the import limit (4 GiB), or one whose
  declared plots would take more than the result budget once loaded; refused
  before anything is allocated for them (design D18, Q-SIM-25). The budget
  counts each variable's vector object and its name and type as well as its
  values (M9 R2 fix pass): `<file>: <v> variables of <p> points exceed ...`
  or `<file>: the names of <k> variables exceed ...`.
- `SIM-RESULT-004`: a plot without vectors, or with a complex vector whose
  real and imaginary parts differ in length, cannot be written as raw or
  CSV. Since M9 R15 a vector shorter than the plot's longest is written
  padded with zeros, as ngspice's `write` does, not refused.
- `SIM-RESULT-005`: no such vector in the plot.
- `SIM-RESULT-006`: invalid measurement arguments (`value_at` outside the
  scale, an empty range, a missing argument).
- `SIM-RESULT-007` `no crossing of <level> (<dir>, k=<k>)`.
- `SIM-RESULT-008`: an unknown measurement function.
- `SIM-RESULT-009`: a result file cannot be read or written (or the store
  has no file system, or the job id is not one path component).
- `SIM-RESULT-010` `<analysis>: <parameter> ...`: an invalid analysis
  ("Supported analyses"), e.g. `ac: fstart must be > 0 for dec sweep`.
- `SIM-RESULT-011` `result memory budget exceeded (<estimate> > <B>)`
  ("Saved vectors and memory budget", Q-SIM-16; M9 R3): the values a run
  streamed (8 bytes each) or its final vectors (8 bytes a point, 16 when
  complex) passed the job's result budget. A streaming run is cancelled in
  its engine; the job ends `failed`, keeps its vectors and is marked
  `partial`. The budget is 4 GiB on desktop until Q-SIM-25 decides it.

## SIMPROBE

Codes of node naming, probes, operating-point annotation and the 3D feed
(`sim/probe/`; capability simulation-ui-and-crossprobe).

- `SIM-PROBE-001` `Net <name> is not in the netlist of this run`: neither
  the net-name map's `layout_name` index nor its points on the selected node
  give an entry ("Probing a layout net", step 3).
- `SIM-PROBE-002`: node naming was called without a root cell, a
  technology or an extraction style.
- `SIM-PROBE-003` `no instance <element> in cell <cell>`: an element of the
  probe's use path does not exist.
- `SIM-PROBE-004` `no paint at (<x>, <y>) in cell <cell>`: the probe point
  lies on no paint.

Added in M9 R5 (probes, trace highlighting, operating-point annotation and
the 3D feed read a completed job's stored vectors; nothing is re-simulated):

- `SIM-PROBE-005` `job <id> has no completed result`: the job is not
  `completed`, or kept no vectors.
- `SIM-PROBE-006` `time <t> is outside the plot scale (<first> to <last>)`:
  the 3D feed or an annotation was asked for a time the transient or DC plot
  does not cover (never clamped); an `op` plot ignores the time.
- `SIM-PROBE-007` `job <id> has no net name map (a raw or imported deck)`:
  the 3D feed and the annotation need a layout DUT's map.
- `SIM-PROBE-008` `Layout window shows <root>, but job simulated <dut>`:
  "Probing a layout net", step 2.
- `SIM-PROBE-009` `Net <name> was not saved in this run`: "Probing a layout
  net", step 4 (the viewer then offers to save the vector and run again).
- `SIM-PROBE-010` `No current saved for device <name>; enable "save
  currents" and run again`: "Probing device currents".
- `SIM-PROBE-011` (warning) `No layout net for <vector>`: "Highlighting the
  layout net of a trace" for a current or a raw-deck vector.
- `SIM-PROBE-012` `a complex plot (ac, noise) has no overlay values`: the 3D
  feed and the annotation take real plots (`op`, `dc`, `tran`).

## SIMCMD

Codes of the `sim` command (`sim/cmd/`; capability simulation-command, and
the run-set options of simulation-sweeps, simulation-corners and
simulation-monte-carlo; M9 R4). Every failure raises a script error and
leaves the testbench unchanged. The run-set options also report the
`SIM-RUNSET-*` codes of the library, and the job options the
`SIM-ENGINE-*`, `SIM-DECK-*` and `SIM-RESULT-*` codes of the job.

- `SIM-CMD-001` `Usage: sim <option> <syntax>`: missing or malformed
  arguments, with the syntax from the "Subcommand table" (or the owning
  capability's table for the delegated options).
- `SIM-CMD-002` `sim: ambiguous option "<w>"`.
- `SIM-CMD-003` `sim: unknown option "<w>". Use "sim help".`
- `SIM-CMD-004` `sim: bad number "<w>"`: not a number of "Numeric argument
  syntax", or a numeric word longer than 256 bytes (crafted-input limit,
  both compat modes; the message shows the first 64 bytes). Also `sim
  vector: -columns must be a whole number from 1 to 100000` for a `sim
  vector -columns <n>` width out of range (M9, SIM-UI-03).
- `SIM-CMD-005`: no current testbench (`sim: no testbench; use "sim
  testbench new <name>"`), an unknown or existing testbench, or a name that
  is not one safe path component of at most 128 bytes (it names the folder
  `simulations/<name>/`).
- `SIM-CMD-006`: no such job, plot or vector (`sim: no job <id>`).
- `SIM-CMD-007` `sim: job <id> <state>: <diagnostic>`: `run -wait` (or
  `run -all -wait`) for the first job, in submission order, that did not
  complete; the diagnostic is the job's first `Error` line, else its first
  diagnostic.
- `SIM-CMD-008` `sim <option>: requires a layout or waveform window`:
  `probe -selection`, `probe -device`, `view`, `cursor` and `annotate`
  without a waveform window (always headless; in the desktop until the
  waveform viewer of task 17.2 attaches).
- `SIM-CMD-009`: `simulation engine unavailable: <reason>` (the platform
  cannot start the worker), or a refused `sim engine workers` count.
- `SIM-CMD-010` `sim: list has more than 100000 items`: a comma or script
  list above the item limit, refused before anything is parsed
  (crafted-input limit, both compat modes).
- `SIM-CMD-011`: `simulations/<tb>/testbench.json` cannot be written; the
  edit is not applied.
- `SIM-CMD-012`: no such run set, or `sim: run set <id> <state>` when a
  `runset run -wait` (or `mc run -wait`, `corners run -wait`) run set did
  not complete.
- `SIM-CMD-013`: a bad keyword value, e.g. `sim dut: bad parasitics "x" (none,
  c or rc)`.
- `SIM-CMD-014`: `sim deck write` or `sim export` cannot write its file.
- `SIM-CMD-015` (warning): the result files of a finished job (`result.raw`,
  `log.txt`, `deck.spice` under `sim/<job>/`) could not be written.
- `SIM-CMD-016` `sim opt: not available before M11 (simulation-optimization-hooks)`:
  every `sim opt` call until M11 lands the optimisation sessions, in both
  compat modes (M9 R11 decision R11-DEC-2; it replaced `CORE-NOTIMPL-009`).

`SIM-ENGINE-040` (SIMENG, added for `sim engine workers` and `sim engine
reset`): the pool size or the engines cannot change while a job loads, runs
or is paused.

`SIM-ENGINE-041` (M9 R15, row R15-SIM-2, `sim engine kill`): the engine has no
worker process to kill (the in-process engine); the job's load is not
counted as a crash and the engine is kept.

## SIMADV

Codes of run sets, sweeps, corners and Monte Carlo (`sim/runset/`;
capabilities simulation-sweeps, simulation-corners, simulation-monte-carlo;
M9 R3).

- `SIM-RUNSET-001` `Run set has <N> points; the limit is <L>`: the product
  of the dimensions' levels (or one sweep's or DOE block's levels) is above
  the point limit (100 000, lowerable); refused before any level or job is
  made, so a crafted step of 1e-300 allocates nothing.
- `SIM-RUNSET-002` `Run set has no points`.
- `SIM-RUNSET-003` `Sweep <var>: <problem>`, e.g. `Sweep param:wn: dec
  start must be > 0`.
- `SIM-RUNSET-004`: an unknown sweep variable (`corner` is not one), two
  dimensions of one variable, `temp` or `supply` swept with a corner set
  (`Sweep supply conflicts with the corner supply`), a `source:` stimulus
  that is not DC (`Sweep source:Vin: only dc stimuli can be swept; use a
  parameter`), or a Monte Carlo dimension that is not innermost.
- `SIM-RUNSET-005` `Parameter <name> is defined more than once at top
  level` (Q-SIMADV-9).
- `SIM-RUNSET-006`: an invalid DOE block, or a factor that is not
  `<var>:<lo>:<hi>[:log][:<levels>]` (the `sim doe` usage line).
- `SIM-RUNSET-007`: no bundled table for the PDK, an unknown corner or set,
  `Duplicate corner <name> in corner set <set>`, or `Corner <name>: section
  <word> not found in <file>`.
- `SIM-RUNSET-008` `sim corners: <var> has no section <word>`.
- `SIM-RUNSET-009` `<PDK> does not define Monte Carlo mode <mode>` or
  `Monte Carlo mode <mode> is not defined at corner <c>` (Q-SIMADV-8 (a)).
- `SIM-RUNSET-010` `sim mc: runs must be between 1 and <limit>`, the base
  seed range, the stop target, or a statistical parameter's argument count.
- `SIM-RUNSET-011` `<variable> is not supported in Monte Carlo runs`
  (`stat_param_as_func`, `statlocal`).
- `SIM-RUNSET-012` (warning) `Removed seed setting on line <n>; Monte Carlo
  seeds are set by Hefesto`.
- `SIM-RUNSET-013` (warning) `Testbench corner <name> overrides the PDK
  corner`.
- `SIM-RUNSET-014` (warning) `Monte Carlo mismatch: instance <name> has
  mm_ok=0; it will not vary` (sg13g2).
- `SIM-RUNSET-015`: a run-set limit setting (points, samples) of zero or
  above twice its default.
- `SIM-RUNSET-016`: `runset.json`, `base.spice` or `points.csv` cannot be
  written.
- `SIM-RUNSET-017` `Mismatch parameter <name> needs a layout or netlist
  DUT`.
- `SIM-RUNSET-018`: a run-set command in the wrong state (pause of a run set
  that is not running, resume of one that is neither paused nor cancelled),
  or a point index outside the run set.

## SIMMEAS

Codes of measurements, specifications and statistics (`sim/meas/`,
`sim/cmd/meas_cmds.cpp`; capability simulation-measurements-and-statistics;
M9 R10, task 15.4).

- `SIM-MEAS-001` a measurement definition is malformed: its name (not
  `[A-Za-z_][A-Za-z0-9_]*`, a function name, or used twice), plot, kind or
  the kind's arguments (`Measure <m>: ...`).
- `SIM-MEAS-002` an expression names neither a measurement nor a dimension
  value (`Measure <m>: unknown name <n>`); also `sim meas delete` of a
  measurement an expression still names.
- `SIM-MEAS-003` expression measurements refer to each other in a cycle
  (`Measure <m>: circular reference`).
- `SIM-MEAS-004` expression syntax error, with the offset.
- `SIM-MEAS-005` warning: a `.meas` form Hefesto does not map
  (`Measure <m>: form not supported; computed by ngspice only`).
- `SIM-MEAS-006` a specification or statistics argument is invalid (limit
  syntax, `range` with lo >= hi, `target` with tol <= 0, `-scale`, histogram
  bins above 1 000, export format).
- `SIM-MEAS-007` unknown measurement, specification, run set or column.
- `SIM-MEAS-008` warning (debug builds): Hefesto's and ngspice's value of a
  measurement differ by more than its tolerance; Hefesto's is used.
- `SIM-MEAS-009` `sim stats export` cannot write its file.
- `SIM-MEAS-010` a crafted-input limit: an expression longer than 4 096
  bytes or nested deeper than 64 levels, more than 10 000 measurements, or
  more than 10 000 `.meas` statements in a deck (decision row R10-SIM-1).

## Table

The table below is generated from the fragments:

```sh
hefesto-cli --diagnostic-codes=sim
```

The unit test `each area's code table matches its document and prefix`
fails when the two disagree.

<!-- BEGIN DIAGNOSTIC CODES (generated by `hefesto-cli --diagnostic-codes=sim`) -->
| Code | Default severity | Meaning |
|---|---|---|
| `SIM-CMD-001` | error | sim usage error: missing or malformed arguments of an option. |
| `SIM-CMD-002` | error | sim option prefix matches more than one option. |
| `SIM-CMD-003` | error | Unknown sim option. |
| `SIM-CMD-004` | error | Bad number in a sim argument. |
| `SIM-CMD-005` | error | No current testbench, an unknown or existing testbench, or a bad testbench name. |
| `SIM-CMD-006` | error | No such job, plot or vector. |
| `SIM-CMD-007` | error | A waited-for job did not complete. |
| `SIM-CMD-008` | error | A viewer option needs a layout or waveform window. |
| `SIM-CMD-009` | error | Simulation engine unavailable, or an engine setting refused. |
| `SIM-CMD-010` | error | List argument above the item limit refused. |
| `SIM-CMD-011` | error | testbench.json cannot be written; the testbench is unchanged. |
| `SIM-CMD-012` | error | No such run set, or a waited-for run set did not complete. |
| `SIM-CMD-013` | error | Bad keyword value of a sim option. |
| `SIM-CMD-014` | error | A file sim writes (deck or export) cannot be written. |
| `SIM-CMD-015` | warning | A finished job's results could not be stored. |
| `SIM-CMD-016` | error | sim opt is not available before M11 (simulation-optimization-hooks). |
| `SIM-DECK-001` | error | A file the deck includes cannot be read. |
| `SIM-DECK-002` | error | Deck include depth limit exceeded. |
| `SIM-DECK-003` | error | Prepared deck size limit exceeded. |
| `SIM-DECK-004` | error | A forbidden command in a .control section of a simulation deck. |
| `SIM-DECK-005` | warning | A .control section was removed from the deck. |
| `SIM-DECK-006` | error | A .subckt without its .ends, or an .ends without its .subckt. |
| `SIM-DECK-007` | error | An instance calls an undefined subcircuit. |
| `SIM-DECK-008` | error | Deck has no analysis. |
| `SIM-DECK-009` | error | Raw deck does not end with .end. |
| `SIM-DECK-010` | error | Invalid stimulus source. |
| `SIM-DECK-011` | error | Unknown DUT port in a binding. |
| `SIM-DECK-012` | warning | A DUT port was left unconnected. |
| `SIM-DECK-013` | error | The DUT netlist or the deck context is missing. |
| `SIM-DECK-014` | error | Deck include count limit exceeded. |
| `SIM-DECK-015` | error | A deck line holds a newline, carriage return or NUL character. |
| `SIM-DECK-016` | error | A .lib file outside the PDK store (until model library resolution). |
| `SIM-DECK-017` | error | A deck limit setting is zero or above twice its default. |
| `SIM-DECK-018` | warning | A node or instance of a layout DUT was renamed for a case collision. |
| `SIM-DECK-019` | warning | A layout DUT is simulated from its existing extraction (reuse). |
| `SIM-DECK-020` | warning | A net of a layout DUT has no layout name. |
| `SIM-DECK-021` | error | The resistance extraction of a layout DUT failed. |
| `SIM-DECK-022` | error | The net-name map limit of a layout DUT was exceeded. |
| `SIM-DECK-023` | error | A deck file reference names an environment variable other than $PDK_ROOT or $PDKPATH. |
| `SIM-DECK-024` | warning | A file reference of a schematic deck resolves nowhere and is commented out. |
| `SIM-DECK-025` | error | No bundled model descriptor for the PDK. |
| `SIM-DECK-026` | error | A PDK descriptor command other than set, unset or option. |
| `SIM-DECK-027` | error | A PDK simulation descriptor file is malformed or larger than 1 MiB. |
| `SIM-ENGINE-001` | error | No worker host or engine plugin is available on this platform; simulation is unavailable. |
| `SIM-ENGINE-002` | error | Simulation engine terminated: the worker did not complete its version handshake in time. |
| `SIM-ENGINE-003` | error | Simulation engine terminated: the worker speaks another protocol version. |
| `SIM-ENGINE-004` | error | Simulation engine terminated: the worker sent a malformed frame. |
| `SIM-ENGINE-005` | error | Simulation engine terminated: the worker sent a frame larger than the frame limit. |
| `SIM-ENGINE-006` | error | Simulation engine terminated: the worker sent a frame of an unknown kind. |
| `SIM-ENGINE-007` | error | Simulation engine terminated: the worker missed its heartbeat. |
| `SIM-ENGINE-008` | error | Simulation engine terminated: the worker crashed, exited, or its engine faulted. |
| `SIM-ENGINE-009` | error | The simulation engine rejected the deck. |
| `SIM-ENGINE-010` | error | The simulation engine rejected a command. |
| `SIM-ENGINE-011` | error | Engine busy: the command is not accepted while the analysis runs. |
| `SIM-ENGINE-012` | error | No result vectors are available: no run has ended. |
| `SIM-ENGINE-013` | error | Simulation engine terminated: the worker sent more result data than the job's result budget. |
| `SIM-ENGINE-030` | error | Simulation engine terminated: the job failed and the worker is replaced. |
| `SIM-ENGINE-031` | error | Simulation engine unavailable: no engine could be started. |
| `SIM-ENGINE-032` | error | An error-stream line of a failed job. |
| `SIM-ENGINE-033` | error | Worker count above the pool maximum of this host refused. |
| `SIM-ENGINE-034` | error | No job with this id. |
| `SIM-ENGINE-035` | error | Job not in the state the command needs. |
| `SIM-ENGINE-036` | error | Run-set point job id already in use. |
| `SIM-ENGINE-037` | error | The run produced no plot, so the job failed. |
| `SIM-ENGINE-038` | error | Job id is not a single safe path component. |
| `SIM-ENGINE-039` | error | Job limit setting of zero or above twice its default refused; the default is used. |
| `SIM-ENGINE-040` | error | Engine settings cannot change while a job loads, runs or is paused. |
| `SIM-ENGINE-041` | error | The engine has no worker process that sim engine kill could kill. |
| `SIM-MEAS-001` | error | Invalid measurement definition. |
| `SIM-MEAS-002` | error | Measurement expression names an unknown measurement or dimension. |
| `SIM-MEAS-003` | error | Circular reference between expression measurements. |
| `SIM-MEAS-004` | error | Measurement expression syntax error. |
| `SIM-MEAS-005` | warning | ngspice measure form not supported; computed by ngspice only. |
| `SIM-MEAS-006` | error | Invalid specification or statistics argument. |
| `SIM-MEAS-007` | error | Unknown measurement, specification, run set or column. |
| `SIM-MEAS-008` | warning | Hefesto and ngspice measure values differ by more than the tolerance. |
| `SIM-MEAS-009` | error | Result export cannot be written. |
| `SIM-MEAS-010` | error | Measurement input above a crafted-input limit. |
| `SIM-PROBE-001` | error | Net is not in the netlist of this run. |
| `SIM-PROBE-002` | error | Node naming needs a root cell, a technology and an extraction style. |
| `SIM-PROBE-003` | error | Instance of the probe's use path not found. |
| `SIM-PROBE-004` | error | No paint at the probe point. |
| `SIM-PROBE-005` | error | The job has no completed result to probe, annotate or feed to the 3D overlays. |
| `SIM-PROBE-006` | error | Time outside the plot scale of the job. |
| `SIM-PROBE-007` | error | The job has no net name map (a raw, imported or SPICE-source deck). |
| `SIM-PROBE-008` | error | The layout window shows another cell than the job's DUT. |
| `SIM-PROBE-009` | error | Net was not saved in this run. |
| `SIM-PROBE-010` | error | No current saved for the device. |
| `SIM-PROBE-011` | warning | No layout net for the trace's vector. |
| `SIM-PROBE-012` | error | A complex plot (ac, noise) has no overlay or annotation values. |
| `SIM-RESULT-001` | error | Malformed raw file: a line does not hold the expected token. |
| `SIM-RESULT-002` | error | Truncated raw file: the binary data ends before the declared points. |
| `SIM-RESULT-003` | error | Raw import above the import limit or the result budget. |
| `SIM-RESULT-004` | error | A plot cannot be written: no vectors, or a complex vector whose parts differ in length. |
| `SIM-RESULT-005` | error | No such vector in the plot. |
| `SIM-RESULT-006` | error | Invalid waveform measurement arguments. |
| `SIM-RESULT-007` | error | No crossing of the level for the measurement. |
| `SIM-RESULT-008` | error | Unknown waveform measurement. |
| `SIM-RESULT-009` | error | A result file cannot be read or written. |
| `SIM-RESULT-010` | error | Invalid analysis parameter. |
| `SIM-RESULT-011` | error | Result memory budget exceeded: the job failed and keeps its partial result. |
| `SIM-RUNSET-001` | error | Run set above the point (or level) limit refused before any job is created. |
| `SIM-RUNSET-002` | error | Run set has no points. |
| `SIM-RUNSET-003` | error | Invalid sweep definition (the dimension and the parameter are named). |
| `SIM-RUNSET-004` | error | Invalid sweep variable, duplicate variable, or a variable the corner dimension sets. |
| `SIM-RUNSET-005` | error | Swept parameter defined more than once at top level. |
| `SIM-RUNSET-006` | error | Invalid design-of-experiments block. |
| `SIM-RUNSET-007` | error | Corner table error: unknown corner or set, duplicate corner, or a section the library lacks. |
| `SIM-RUNSET-008` | error | Unknown section word for a corner variable. |
| `SIM-RUNSET-009` | error | Monte Carlo mode not defined by the PDK or at the corner. |
| `SIM-RUNSET-010` | error | Invalid Monte Carlo settings: run count, base seed, stop target or statistical parameter. |
| `SIM-RUNSET-011` | error | A Monte Carlo deck sets a variable Monte Carlo runs do not support. |
| `SIM-RUNSET-012` | warning | Seed setting removed from a Monte Carlo deck. |
| `SIM-RUNSET-013` | warning | Testbench corner overrides the PDK corner of the same name. |
| `SIM-RUNSET-014` | warning | Monte Carlo mismatch: a PDK device instance has mm_ok=0 and will not vary. |
| `SIM-RUNSET-015` | error | Run-set limit setting of zero or above twice its default refused. |
| `SIM-RUNSET-016` | error | Run-set storage cannot be written. |
| `SIM-RUNSET-017` | error | Mismatch statistical parameter needs a layout or netlist DUT. |
| `SIM-RUNSET-018` | error | Run set or point not in the state the command needs. |
<!-- END DIAGNOSTIC CODES -->
