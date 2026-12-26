# Simulation Analyses and Results

## Purpose
Defines which analyses Hefesto runs through the embedded ngspice engine (capability `simulation-engine-embedding`), and the job lifecycle around them: states, progress reporting, cancellation, and how vectors are retrieved. It also defines how results are stored in a project, the export formats (ngspice raw binary and ASCII, CSV), how external raw files are imported, the memory budget, and the built-in waveform measurements. Deck composition is in capability `simulation-netlist-preparation`.

ngspice reference: release ngspice-47, SourceForge `ngspice` tag commit `a80f6e3e` (Q-SIM-7; re-checked 2026-11-22, the specs were first written from master `7aa47164`).

## Requirements

### Requirement: Supported analyses
A testbench SHALL support the analyses below. Each SHALL be emitted as exactly the card shown, with numbers in C `%.12g` format and optional fields omitted from the end when not given:

| Analysis | Parameters | Card |
|---|---|---|
| op | — | `.op` |
| dc | source, start, stop, step; optional second source, start2, stop2, step2 | `.dc <src> <start> <stop> <step> [<src2> <start2> <stop2> <step2>]` |
| ac | sweep `dec`\|`oct`\|`lin`, points, fstart, fstop | `.ac <sweep> <n> <fstart> <fstop>` |
| tran | tstep, tstop, optional tstart, tmax, uic | `.tran <tstep> <tstop> [<tstart> [<tmax>]] [uic]` |
| noise | output `v(<n>[,<ref>])`, input source, sweep, points, fstart, fstop | `.noise v(<n>[,<ref>]) <src> <sweep> <n> <fstart> <fstop>` |
| tf | output, input source | `.tf <out> <src>` |

The following analyses SHALL be accepted only inside raw decks or as testbench extra lines, and passed through unchanged: `.pz`, `.sp`, `.pss`, `.disto`, `.sens`.

A testbench MAY hold several analyses. They SHALL run in insertion order within one job, and each SHALL produce its own plot.

Validation SHALL reject:
- `tstep <= 0`, `tstop <= tstart` or `tmax <= 0`
- `n < 1`
- `fstart <= 0` for `dec`/`oct`, or `fstop < fstart`
- `step = 0` in `dc`
- a `dc`, `noise` or `tf` source name that does not exist in the testbench or DUT

Each error SHALL name the analysis and the parameter.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (ngspice ref: src/frontend/commands.c:407-459)

#### Scenario: Transient card
- **GIVEN** a tran analysis with tstep 10 ps, tstop 20 ns and nothing else
- **WHEN** the deck is composed
- **THEN** the card SHALL be `.tran 1e-11 2e-08`

#### Scenario: Invalid AC sweep
- **GIVEN** an ac analysis `dec 10 0 1e9`
- **WHEN** the testbench is validated
- **THEN** the error `ac: fstart must be > 0 for dec sweep` SHALL be reported

### Requirement: Job lifecycle
Every simulation run SHALL be a job with a unique id `<YYYYMMDD>-<HHMMSS>-<testbench>-<corner>`, using local time. If two jobs would get the same id, the second SHALL get the suffix `-2`, the third `-3`, and so on. A job that is a point of a run set SHALL instead take the id `<run set id>-p<index>` defined in capability `simulation-sweeps`, Requirement "Run sets". Because a job id names the job's folder in the result store, it SHALL be one path component of at most 255 bytes, not `.` or `..`, without `/`, `\`, `:` or control characters; a job whose id would not be SHALL be refused with `job id '<id>' is not a single safe path component`.

A job SHALL pass through these states in this order: `queued` → `preparing` (netlisting, resolution, validation) → `loading` (deck sent to ngspice) → `running` → one final state. The final state SHALL be one of:
- `completed`
- `failed` (with a diagnostic)
- `cancelled` (with a partial result)

A job in `running` MAY move to `paused` and back. A job that fails in `preparing` SHALL never reach the engine. A job SHALL be `completed` only if every analysis in it produced a plot and ngspice reported no failure line on its error stream. A failure line is a line that starts with `Error`, a line that contains `Timestep too small`, or the line `run simulation(s) aborted` (ngspice stops a transient on a too-small step with `doAnalyses: TRAN:  Timestep too small; ...` and `run simulation(s) aborted`, and prints no `Error` line; row R11-SIM-9). The two answers of an engine without a built-in OSDI module to its preload, `Error: OSDI model '<m>' is not built into this app` and `Error: Library <m>.osdi couldn't be loaded!`, SHALL NOT be failure lines: they are kept in the job log, and a deck that uses that model still fails on its unknown model type (row R11-SIM-8; capability `simulation-engine-embedding`, Requirement "OSDI compact models"). An error-stream line starting with `Warning` SHALL be kept in the job log and SHALL NOT fail the job. A line starting with `Error: measure ` SHALL NOT be a failure line either: ngspice prints it (for example `Error: measure  e1 failed:`) when a `.meas` statement of a run that succeeded cannot be evaluated; the line is kept in the job log and that measurement has no value (row R13-SIM-1, M9 R13; SIMADV-MEAS-04). Both `magic-compat` modes.

**Job log limit.** A job SHALL keep at most 64 MiB of log text in memory. The limit SHALL be a setting that can be lowered and never raised above twice the default. A line that would pass the limit SHALL NOT be kept; the job SHALL count such lines and report the count with the job. A dropped line SHALL still count for the job's outcome: a failure line fails the job and appears in its diagnostic even when it is not kept in the log (Q-SIM-25, amendment of 2026-11-27; failure lines as amended by row R11-SIM-9).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Error line followed by many warnings
- **GIVEN** a run whose error stream has one line starting with `Error` followed by 60 lines starting with `Warning`
- **WHEN** the run ends
- **THEN** the job SHALL be `failed`, and its diagnostic SHALL include the `Error` line

#### Scenario: Failed measure statement
- **GIVEN** a run that produced its plot and whose error stream holds `Error: measure  e1 failed:`, `function 'err' currently not supported` and `.meas tran e1 err v(in) v(out) failed!`
- **WHEN** the run ends
- **THEN** the job SHALL be `completed` and the three lines SHALL be kept in its log (row R13-SIM-1)

#### Scenario: Run without a plot
- **GIVEN** a deck that loads and runs but produces no result vectors
- **WHEN** the run ends without an `Error` line
- **THEN** the job SHALL be `failed` with a diagnostic saying that the run produced no plot

#### Scenario: Convergence failure
- **GIVEN** a deck whose transient analysis stops with the error-stream lines `doAnalyses: TRAN:  Timestep too small; time = 1.2e-09: trouble with node out` and `run simulation(s) aborted`, and no line that starts with `Error`
- **WHEN** the job ends
- **THEN** its state SHALL be `failed`, its diagnostic SHALL include both lines, and any data computed before the error SHALL be kept as a partial result (row R11-SIM-9)

#### Scenario: Missing built-in OSDI module
- **GIVEN** an sg13g2 resistor deck run by an engine built without the module `psp103`, whose preload answers `Error: OSDI model 'psp103' is not built into this app` and `Error: Library psp103.osdi couldn't be loaded!`
- **WHEN** the job ends
- **THEN** both lines SHALL be in the job log and the job SHALL be `completed` (row R11-SIM-8)

#### Scenario: Job log capped in memory
- **GIVEN** a run whose output stream produces more than 64 MiB of text, followed by one error-stream line starting with `Error`
- **WHEN** the run ends
- **THEN** the job log SHALL hold at most 64 MiB of text, the job SHALL report the number of lines that were not kept, and the job SHALL be `failed` with the `Error` line in its diagnostic

### Requirement: Progress reporting
Hefesto SHALL derive the progress of a job from the status strings delivered by ngspice:

| Status string | Progress |
|---|---|
| `<analysis>: <p>%` with `<p>` a decimal number | `p / 100` for that analysis |
| `<analysis>` alone | 0 for that analysis |
| `shooting: <n>` | indeterminate; show iteration `n` |
| `--ready--` | 1.0 for the current analysis |
| anything else | unchanged |

For `tran`, when a streamed data point carries scale value `t`, progress SHALL also be `max(current, (t − tstart) / (tstop − tstart))`. Shown progress SHALL never go down within one analysis. Overall job progress SHALL be `(completed analyses + current analysis progress) / total analyses`. The UI SHALL update progress at most 10 times per second.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (ngspice ref: src/sharedspice.c:1953-2108)

#### Scenario: Parse transient status
- **GIVEN** a job with one tran analysis
- **WHEN** the status string `tran: 34.5%` arrives
- **THEN** the job progress SHALL be 0.345

#### Scenario: Two analyses
- **GIVEN** a job with `.op` and then `.tran`
- **WHEN** op has completed and the status string `tran: 50.0%` arrives
- **THEN** the job progress SHALL be 0.75

#### Scenario: Progress shown at most 10 times per second
- **GIVEN** a running job whose engine reports a status string every millisecond
- **WHEN** its progress is shown for one second and then the job ends
- **THEN** at most 11 updates SHALL be shown in that second (the first, then one per 100 ms), and the update for the job's end SHALL be shown at once

### Requirement: Pause, resume and cancel
A `running` job SHALL be pausable and resumable, and any non-final job SHALL be cancellable:
- **Pause.** A running job SHALL pause through `bg_halt`, with state `paused`.
- **Resume.** A paused job SHALL continue through `bg_resume`, and the analysis SHALL continue from where it stopped.
- **Cancel while queued or preparing.** The job SHALL become `cancelled` with no result.
- **Cancel while loading, running or paused.** Cancellation SHALL follow capability `simulation-engine-embedding`, Requirement "Cancellation and fault states". The vectors computed so far SHALL be kept as a partial result, marked `partial`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (ngspice ref: src/sharedspice.c:640-730)

#### Scenario: Pause and resume
- **GIVEN** a tran analysis from 0 to 100 ns that is paused at 40 ns
- **WHEN** it is resumed and completes
- **THEN** the final `time` vector SHALL start at 0, end at 100 ns and be strictly increasing

### Requirement: Final vector retrieval
When an analysis completes, or a job ends with a partial result, the engine adapter SHALL copy out of ngspice:
- every plot that the job created, found by comparing `ngSpice_AllPlots` before and after the job
- every vector of each such plot (`ngSpice_AllVecs(plot)` and then `ngGet_Vec_Info`)
- for each vector: its name, type (time, frequency, voltage, current, or other), real or complex flag, and data as IEEE-754 float64

The plot's scale vector SHALL be identified and stored first, followed by the other vectors in the order the analysis created them (the order of ngspice's own raw files; `ngSpice_AllVecs` lists them newest first). A transient's points MAY be copied while it runs, up to the points the engine has stored completely (capability `simulation-engine-embedding`, Q-SIM-33); the copied vectors SHALL equal the final ones. Stored results SHALL come only from these final vectors. Points streamed through `SendData` are for live display only. Vector names SHALL be stored as ngspice reports them. The display names `v(<node>)` for node voltages and `i(<src>)` for `<src>#branch` currents SHALL be derived as ngspice derives them when writing raw files.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (ngspice ref: src/include/ngspice/sharedspice.h:150-160, src/sharedspice.c:1338-1353, src/frontend/rawfile.c:160-200)

As implemented in M9 R13 (row R13-SIM-6): the engine is cleared before each job, and the adapter records `ngSpice_AllPlots` when the job's deck is loaded and sends every other plot but `const` after the run, oldest first, each vector with its plot's engine name (engine ABI 4, worker protocol 3). A job keeps every plot. The plots are named as a fresh ngspice session names them: the plot's type (its engine name without the trailing number) numbered per type from 1 in the job (`op1`, `tran1`; a `.noise` analysis gives `noise1` and `noise2`), whatever numbers the reused engine gave them. `sim plots` lists them in order; `sim vector`, `sim vectors` and `sim measure` name one; `sim export` without `-plot` writes every plot to a raw file (one after the other, as ngspice's `write` with `appendwrite`) and the last plot (the one the run leaves current) to a CSV file; `result.raw` and `job.json` hold every plot. Measurements, probes, annotation and the waveform viewer read the last plot.

#### Scenario: Every plot of an op and tran run
- **GIVEN** a deck whose `.control` section runs `op` and then `tran 10n 100n`, in an engine that ran other jobs before
- **WHEN** the job completes
- **THEN** `sim plots <job>` SHALL return `op1 tran1`, and `sim export <job> out.raw` SHALL write the `Operating Point` plot and then the `Transient Analysis` plot (row R13-SIM-6)

#### Scenario: Scale first in a transient
- **GIVEN** a transient deck whose source `vin` makes ngspice create `vin#branch` after the node voltages
- **WHEN** the job's results are stored
- **THEN** the plot SHALL be `tran1`, its first vector `time`, `vin#branch` its last, and `result.raw` and `job.json` SHALL name `time` as the scale, with `magic-compat` on or off

#### Scenario: Branch current naming
- **GIVEN** a tran plot that contains ngspice vector `vdd#branch` of type current
- **WHEN** results are stored
- **THEN** the stored vector SHALL have raw name `vdd#branch` and display name `i(vdd)`

### Requirement: Saved vectors and memory budget
A testbench SHALL select saved vectors with one of these modes:

| Mode | Deck effect | Vectors |
|---|---|---|
| `default` | `.save` listing every testbench-level node voltage, every DUT internal node that has a probe (capability `simulation-ui-and-crossprobe`), and `i(<src>)` for every testbench voltage source | as listed |
| `all` | no `.save` line | all node voltages, including subcircuit-internal ones, and all source branch currents |
| `all+currents` | no `.save` line, plus `.options savecurrents` | as `all`, plus device terminal currents |
| `list` | `.save` with the user's list | as listed |

The default mode SHALL be `default`. Each job SHALL have a result memory budget `B`: by default 512 MiB on iPadOS and 4 GiB on Linux and macOS, configurable. The desktop default stays 4 GiB until Q-SIM-25 decides it (decision of 2026-11-27). The size estimate is `points × Σ(8 × (2 if complex else 1))` over all saved vectors. When the estimate passes `B` while data streams in, the run SHALL be stopped and the job SHALL end `failed` (every resource cap ends a simulation as `failed`, design D18) with the diagnostic `result memory budget exceeded (<estimate> > <B>)`; its partial result SHALL be kept and marked `partial`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-16.)

#### Scenario: Budget exceeded on iPad
- **GIVEN** an iPad job saving 1000 real vectors, with the default budget of 512 MiB
- **WHEN** the streamed point count passes 67 109 (1000 × 8 B × 67 109 > 536 870 912 B)
- **THEN** the run SHALL be stopped, and the job SHALL end `failed` with `result memory budget exceeded` and keep its partial result marked `partial`

#### Scenario: Default result budget
- **GIVEN** a new job on Linux or macOS with no budget setting
- **WHEN** its result budget is read
- **THEN** it SHALL be 4 GiB (4 294 967 296 bytes), and on iPadOS 512 MiB

### Requirement: Result storage
Each job that reaches a final state SHALL be stored in the project, in folder `sim/<job-id>/` (the job id already names the testbench and corner; decision R7-SIMCORE-6, approved 2026-12-02, design D12), with these files. A run-set point job is stored instead in `simulations/<testbench>/<run set id>/p<index>/`, and its `result.raw` is kept only as the retention setting of capability `simulation-sweeps`, Requirement "Run set storage", allows:

| File | Content |
|---|---|
| `deck.spice` | the exact deck text sent to ngspice, followed by a newline |
| `result.raw` | all plots of the job, in order, in ngspice binary raw format (Requirement "Raw file format") |
| `log.txt` | every output-stream and error-stream line, in arrival order; error lines prefixed `E ` and others `O ` |
| `job.json` | metadata, see below |

`job.json` SHALL be a UTF-8 JSON object with these keys:
- `id`, `testbench`, `corner`, `state`, `partial` (bool)
- `deckSha256`
- `pdk` (name and descriptor version)
- `engineVersion`, `hefestoVersion`
- `platform` (`linux-x86_64`, `linux-aarch64`, `macos-arm64` or `ipados-arm64`; there is no `macos-x86_64`, decision D-12)
- `started` and `finished` (ISO 8601 with UTC offset)
- `plots`: an array of `{name, type, title, scale, vectors: [{name, displayName, type, complex}]}`
- `netMap`: the net-name map of capability `simulation-netlist-preparation`, or `null`

If the project folder is not writable (for example, a read-only iPad location), results SHALL be stored in the app's own storage, and the user SHALL be told where.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Stored job files
- **GIVEN** job `20261105-143000-inv_tran-tt_27_1v8` completed
- **WHEN** the project folder is listed
- **THEN** `sim/20261105-143000-inv_tran-tt_27_1v8/` SHALL contain `deck.spice`, `result.raw`, `log.txt` and `job.json`

#### Scenario: job.json of a failed job
- **GIVEN** a sky130A job that ends `failed` with `Error: Timestep too small` after computing some points
- **WHEN** it is stored
- **THEN** its `job.json` SHALL hold `state` `failed`, `partial` true, `pdk` with name `sky130A` and the descriptor version, `deckSha256` equal to the SHA-256 of its `deck.spice`, and `started` and `finished` in ISO 8601 with a UTC offset (for example `2026-11-05T14:30:00+01:00`)

#### Scenario: Job run without waiting is stored
- **GIVEN** a job started with `sim run` without `-wait`
- **WHEN** it completes and the next `sim` command runs (or the headless script ends and its jobs are waited for)
- **THEN** its folder `sim/<job-id>/` SHALL hold `deck.spice`, `result.raw`, `log.txt` and `job.json`

#### Scenario: Names that are not UTF-8
- **GIVEN** a job whose deck title and net names hold Latin-1 bytes
- **WHEN** it is stored
- **THEN** `job.json` SHALL be valid UTF-8, each invalid byte sequence replaced by U+FFFD, and the job SHALL be stored like any other

### Requirement: Raw file format
Hefesto SHALL write and read raw files in the ngspice raw format, so that ngspice's `load` command and tools such as xschem and gaw can read them. Each plot is written as:

```
rawfile   = plot { plot } ;
plot      = "Title: " text NL
            "Date: " text NL
            [ "Command: " text NL ]
            "Plotname: " text NL
            "Flags: " ( "real" | "complex" ) [ " unpadded" ] NL
            "No. Variables: " int NL
            "No. Points: " int NL
            [ "Dimensions: " dims NL ]
            { ( "Command: " | "Option: " ) text NL }
            "Variables:" NL
            var_line { var_line }
            ( "Binary:" NL binary_data | "Values:" NL ascii_data ) ;
var_line  = TAB int TAB name TAB type { " " attr } NL ;   (* index from 0; scale first *)
type      = "time" | "frequency" | "voltage" | "current" | other_type_name ;
binary_data = { point } ;   (* per point: for each variable in order, one float64 (real plot)
                               or two float64 re, im (complex plot); little-endian *)
ascii_data  = { " " int { TAB number [ "," number ] NL } NL } ;
```

Rules for writing:
- Hefesto SHALL write `Title:` with the testbench title line text without its leading `* `, and `Date:` in the C `asctime` layout without the trailing newline (for example `Thu Nov  5 14:30:00 2026`).
- It SHALL write one `Command: hefesto-<hefestoVersion> ngspice-<engineVersion>` line.
- Flags SHALL be `real` if every vector of the plot is real, otherwise `complex`. In a complex plot, real vectors SHALL be written with imaginary part 0.0.
- Variable names SHALL be the display names: `v(<node>)`, `i(<src>)`, others as reported.
- ASCII values SHALL use C `%.15e`.
- A file written by `sim export` (rows R11-SIM-1 and R11-SIM-2, M9 R11) SHALL hold each plot as ngspice's `write` gives it: `Title:` from the first line of the job's stored deck, with `magic-compat` ON as ngspice writes it (the leading `*` kept, ASCII letters in lower case, a double quote written as a space with the text between quotes kept, any other byte that is not printable written as `_`), with `magic-compat` OFF without its leading `*` and blanks as above (the job id for an imported job, which has no stored deck); `Plotname:` the name of ngspice's analysis for a plot named by its type (`op` `Operating Point`, `tran` `Transient Analysis`, `ac` `AC Analysis`, `dc` `DC transfer characteristic`, `tf` `Transfer Function`, `noise1` `Noise Spectral Density Curves`, `noise2` `Integrated Noise`, `pz` `Pole-Zero Analysis`, `disto` `Distortion Analysis`, `sp` `SP Analysis`, `pss` `Periodic Steady State Analysis`); the vectors after the scale sorted by name with runs of digits compared as numbers; and ` grid=3` after the type of a `frequency` scale of at least three points in geometric progression (ngspice's logarithmic scale of an `ac` or `noise` sweep by `dec` or `oct`). The stored `result.raw` keeps the job id as its title and the plot's type name. Since M9 R13 such a file also writes the variable names as ngspice's `write` does: ASCII letters in lower case, `i(<src>)` for `<src>#branch`, and `v(<name>)` for any other voltage vector whose name does not start with `v(` (a `tf` plot's `output_impedance_at_V(out)` is written `v(output_impedance_at_v(out))`; row R13-SIM-3), and since M9 R15 `i(<name>)` for any other current vector whose name does not start with `i(` (a device current that `savecurrents` saves, `@m.xdut.m1000[ib]`, is written `i(@m.xdut.m1000[ib])`; row R15-SIM-4, transcribed from the decision row for the spec team's review); `sim vectors` keeps the display names. `sim export -unpadded` writes ` unpadded` after the type on the `Flags:` line, as ngspice does with `set nopadding`; the data is the same, since every vector of a plot Hefesto writes has the scale's length (row R13-SIM-2).
- Since M9 R15, `No. Points:` SHALL be the length of the plot's longest vector, and a shorter vector SHALL be written padded with 0.0 and with ` dims=<its own length>` after its type, as ngspice's `write` does (`raw_padding`, `writedims`). A `savecurrents` device current that the device model cannot report (BSIM4 has no `is`, `ig` or `ib` parameter) keeps no points in ngspice's plot, and ngspice's raw file still lists it, all zeros; such a plot is written, not refused with `SIM-RESULT-004`, in both compatibility modes (SIM-UI-04). The stored vector keeps its own length (`sim vector` returns no values for it).

Rules for reading:
- Hefesto SHALL accept the header lines in any order up to `Variables:`, and ignore header lines it does not know.
- It SHALL accept both `Binary:` and `Values:`, padded and `unpadded` files, and files holding several plots.
- The fields of a variable line and of an ASCII value line SHALL be separated by any run of spaces, tabs and carriage returns; a carriage return is never part of a name or type, so every variable it reads writes back as a line of index, name and type that reads again as the same variable.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (ngspice ref: src/frontend/rawfile.c:31, src/frontend/rawfile.c:60-300, src/frontend/typesdef.c:40-43) (See Q-SIM-17.)

#### Scenario: ASCII raw of a two-point op-like plot
- **GIVEN** a real plot `dc1` with scale `v(in)` = [0, 1] and `v(out)` = [0, 0.5]
- **WHEN** it is exported as ASCII raw
- **THEN** the data section SHALL be `Values:`, then ` 0\t0.000000000000000e+00`, `\t0.000000000000000e+00`, an empty line, ` 1\t1.000000000000000e+00`, `\t5.000000000000000e-01`, and an empty line

#### Scenario: Exported raw file as ngspice writes it
- **GIVEN** a completed transient job of the raw deck whose first line is `* My "Q" Deck`, with vectors `time`, `out` and `in`
- **WHEN** `sim export <job> out.raw -format rawascii` runs with `magic-compat` ON
- **THEN** the file SHALL start with `Title: * my  Q  deck`, hold `Plotname: Transient Analysis`, and list `time`, `v(in)`, `v(out)` in that order
- **AND** with `magic-compat` OFF its first line SHALL be `Title: My "Q" Deck`

#### Scenario: A device current without points is written padded
- **GIVEN** a `tran` plot of 3 points whose `savecurrents` vector `@m.x1.m1[is]` holds no points (a BSIM4 device)
- **WHEN** the plot is written as a raw file
- **THEN** `No. Points:` SHALL be 3, the vector's variable line SHALL end with ` dims=0`, and its 3 values SHALL be 0.0

#### Scenario: Round trip through ngspice
- **GIVEN** a `result.raw` written by Hefesto
- **WHEN** a reference ngspice executable runs `load result.raw` followed by `print v(out)`
- **THEN** the printed values SHALL equal Hefesto's stored values (verify against ngspice)

### Requirement: CSV export
Hefesto SHALL export a chosen plot, or a subset of its vectors, as CSV in this format:
- separator `,` and line ending LF
- first row: the header, which is the scale display name followed by each exported vector's display name, quoted per RFC 4180 only when the name contains `,` or `"`
- then one row per point
- numbers in C `%.17g` format

A complex vector SHALL become two columns:
- in mode `reim` (the default): `re(<name>)` and `im(<name>)`
- in mode `dbphase`: `db(<name>)` = 20·log10|x| and `ph(<name>)` = atan2(im, re) in degrees, in the range (−180, 180]

A complex scale (frequency) SHALL be written as its real part. Vectors shorter than the scale SHALL leave empty cells.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Transient CSV
- **GIVEN** a tran plot with `time` = [0, 1e-9] and `v(out)` = [0, 0.632120558828558]
- **WHEN** it is exported to CSV
- **THEN** the file SHALL be `time,v(out)`, `0,0`, `1.0000000000000001e-09,0.632120558828558` (one line each)

#### Scenario: AC dB/phase
- **GIVEN** an ac value `v(out)` = −1 + 0j at 1 kHz
- **WHEN** it is exported in mode `dbphase`
- **THEN** that row SHALL hold `db(v(out))` = 0 and `ph(v(out))` = 180

### Requirement: Raw file import
Hefesto SHALL import raw files produced by any ngspice version since 30, including files from Magic/xschem flows, as an "imported" job. The job has state `completed`, no deck, and `netMap` null. Imported plots SHALL be viewable and exportable exactly as simulated ones. If the import is linked to a layout cell, probing SHALL fall back to matching vector names case-insensitively (capability `simulation-ui-and-crossprobe`). A malformed file SHALL be rejected with the line number and expected token, for example `result.raw:7: expected "No. Points:"`. A file whose plots would take more than the result budget once loaded SHALL be rejected before they are allocated; the budget counts each variable's vector, name and type as well as its values, so a header with many variables and no points is rejected too.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Many variables and no points
- **GIVEN** a raw file declaring 100 000 000 variables and 0 points
- **WHEN** it is imported with the default 4 GiB budget
- **THEN** the import SHALL fail with `<file>: 100000000 variables of 0 points exceed the result budget of 4294967296 bytes`

#### Scenario: Truncated binary
- **GIVEN** a binary raw file declaring 100 points but holding data for 60
- **WHEN** it is imported
- **THEN** the import SHALL fail with `result.raw: binary data ends after point 60 of 100`

### Requirement: Waveform measurements
Hefesto SHALL compute these measurements on stored real vectors `y(x)`, where `x` is the plot scale. Between samples, `y` is taken as piecewise linear:

| Measurement | Definition |
|---|---|
| `value_at x0` | linear interpolation of `y` at `x0`; an error if `x0` is not between `x_first` and `x_last` (the scale may ascend or descend) |
| `min`, `max` | extreme sample value and the first `x` where it occurs |
| `avg from a to b` | `(1/(b−a)) ∫ y dx` by the trapezoidal rule, interpolating at `a` and `b`; default `a`, `b` = the scale range (its smaller and larger end) |
| `rms from a to b` | `sqrt((1/(b−a)) ∫ y² dx)`, with `y²` integrated exactly over each linear segment |
| `cross level k dir` | `x` of the k-th crossing (k ≥ 1) of `level` in direction `rise`, `fall` or `either`, by linear interpolation. A sample exactly equal to `level` counts once, in the direction of the next differing sample. |
| `delay trig targ` | `cross(targ) − cross(trig)`, each given as `(vector, level, k, dir)` |
| `risetime lo hi` | `cross(lo + 0.1(hi−lo), 1, rise)` to `cross(lo + 0.9(hi−lo), 1, rise)` measured as the difference; the 10 % and 90 % fractions are configurable |

A measurement with no result (no crossing) SHALL return the error `no crossing of <level> (<dir>, k=<k>)`. On complex vectors, measurements SHALL apply to the magnitude unless `re`, `im`, `db` or `ph` is given.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Triangle wave
- **GIVEN** `x` = [0, 1, 2] and `y` = [0, 2, 0]
- **WHEN** `cross 1 1 rise`, `cross 1 1 fall`, `avg` and `max` are measured
- **THEN** the results SHALL be 0.5, 1.5, 1.0 and 2 (at x = 1)

#### Scenario: Descending sweep
- **GIVEN** `x` = [2, 1, 0] (a `.dc` sweep from 2 down to 0) and `y` = [0, 2, 0]
- **WHEN** `value_at 1.75`, `avg`, `max` and `cross 1 1 rise` are measured
- **THEN** the results SHALL be 0.5, 1.0, 2 (at x = 1) and 1.5, `cross` counting crossings in sweep order

#### Scenario: RC rise time
- **GIVEN** `y(t) = 1 − e^(−t/τ)` with τ = 1 ns, sampled every 1 ps from 0 to 10 ns
- **WHEN** `risetime 0 1` is measured
- **THEN** the result SHALL be τ·ln 9 ≈ 2.1972 ns within 1 ps

### Requirement: Chunked result transfer
On platforms where the engine runs in a worker process, result vectors SHALL arrive in chunks. The core SHALL assemble each vector into Hefesto-owned storage in point order. The final vectors SHALL be bit-identical to the vectors the same engine build returns in process for the same deck. A job whose transfer is interrupted by a fault SHALL keep the points that arrived completely, and SHALL be `failed`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-21.)

#### Scenario: Large transient result
- **GIVEN** a transient run that saves 200 vectors of 1 000 000 points each
- **WHEN** it completes on Linux
- **THEN** every stored vector SHALL equal, bit for bit, the vector from the developer-build in-process engine for the same deck

### Requirement: Raw files in golden comparisons
Golden comparisons of raw files SHALL ignore the `Date:` and `Command:` header lines. They SHALL compare the other header lines exactly, and the data values within the tolerances of capability `simulation-engine-embedding`, Requirement "Cross-platform result consistency". Hefesto SHALL write raw binary data little-endian on every platform.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-17, Q-SIM-10.)

#### Scenario: Same run on another day
- **GIVEN** a raw file captured as a golden reference
- **WHEN** Hefesto writes the raw file of the same deck a day later on macOS arm64
- **THEN** the comparison SHALL pass even though the `Date:` lines differ
