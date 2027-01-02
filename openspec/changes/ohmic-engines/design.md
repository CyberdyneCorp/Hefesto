# Design

## Context

See proposal.md for the motivation and the measurements. What shapes the approach:

- The simulator is already a plugin. `src/simd/abi/hefesto_engine_v1.h` (ABI 4) is a C table: create, command, load, run, pause, resume, cancel, clear, vectors, stored_vectors. `hefesto-simd` loads the plugin; the core sees only `sim::Engine`. Workers, sandbox, job manager and result files do not know ngspice.
- Decks reach the engine without their `.control` sections (`sim/deck/deck_text.cpp` removes them unless the user keeps them). Hefesto sends analyses, saves and measurements itself. ohmic's C interface documents no control scripts, so the normal path fits.
- ohmic 0.4.0 has a C interface: load a text, run with progress and stop, read tables, versioned. It has no released binaries; it is built from source with Rust 1.88 or later.
- Hefesto's LVS follows netgen exactly, including setup files and report texts. ohmic's LVS has its own rules and report.

Gaps of ohmic that matter here:

| Gap | Issue | Effect on this change |
|---|---|---|
| Rows while a run is computed | #113 | No live waveforms in ohmic until it is closed; the viewer says so |
| `pre_osdi` and `.osdi` | #115 | sg13g2 decks need `.hdl` lines with the Verilog-A source |
| Black-box pins that can be exchanged | #118 | These LVS cases are "not comparable" |
| LVS in the C library | #112 | The cross-check starts the program, which is enough for CI |
| Hierarchical LVS | #116 | Only for a later product engine |
| Static library for Apple silicon | #114 | M14, not this change |

## Goals / Non-Goals

**Goals:**
- A second engine without a change to the core's engine interface or to stored results.
- Evidence, kept up to date by CI, for the two later decisions: the default simulation engine and the LVS engine.
- Hefesto's part of the work does not wait for any ohmic issue.

**Non-Goals:**
- Equal text output. Logs and messages of the two engines differ.
- Speeding up Hefesto's own LVS on flat designs. It is a separate task with its own benchmark.
- Use of ohmic's layout extraction.

## Decisions

### E1. A second adapter plugin in the same worker
`hefesto-ohmic-adapter` implements `hefesto_engine_v1` over `ohmic.h`. The worker gets the engine's name at its start and loads that plugin only. A change of engine starts a new worker; a pool may hold workers of both.

*Alternatives.* A worker executable for each engine copies the sandbox and the channel code. Starting the `ohmic` program for each job loses progress, cancellation and the vector channel.

### E2. Mapping of the interface

| Table entry | ohmic |
|---|---|
| `load` | `ohmic_circuit_from_text`, dialect from the PDK descriptor |
| `command` | The adapter knows `setseed` and `set ngbehavior=`. It refuses any other command by name, so that nothing is ignored without notice |
| `run` | `ohmic_circuit_run` on the adapter's thread |
| progress | The progress function, scaled to percent |
| `cancel` | `ohmic_stop_request`; rows up to the stop remain |
| `pause`, `resume` | The progress function waits while paused. ohmic calls it about 20 times a second, in the thread of the run |
| `vectors` | Tables of the results; names are changed to ngspice's form in the adapter |
| `stored_vectors` | NULL until #113 is closed; the worker already accepts NULL |

`setseed` has no counterpart in the C interface of 0.4.0. Until there is one, a deck that draws random numbers in the engine fails with a clear message, as its samples could not be repeated. Task 3.5 checks this first and files the request with ohmic.

### E3. Engine in the testbench, default in the settings
The engine is an optional field of `testbench.json`; an absent field means the default. Old files stay valid, and old Hefesto releases must not lose the field silently, so task 4.1 checks how they treat unknown fields.

*Alternative.* Only a global setting. A project could not then pin the engine of its sign-off runs.

### E4. Cross-check by the program, not by the library
A Python script runs `ohmic lvs --json` and `hefesto-cli --netgen` on the same inputs, compares verdicts and applies the reviewed list (a TOML file, like `tests/golden/deviations.toml`). This works with 0.4.0. `scripts/build_ohmic.py` builds ohmic from the pin, and CI caches the program by it. The job takes `hefesto-cli` and the extracted cells from the Desktop Beta job, so Hefesto is not built twice.

The LVS golden cases alone are weak evidence, as they test netgen's special cases. Cells with planted faults matter more: here both programs have one right answer.

### E5. Parity record as a list of exceptions
Cases that agree need no entry, and stale entries fail. So the list shows at any time what stands between ohmic and the default. References are captured with the pinned ngspice 47, not with the 45.2 of the first measurement.

### E6. Build
`HEFESTO_BUILD_OHMIC` is off by default. `tests/lvs_cross_check/ohmic-pin.json` holds the commit, the hash of the lock file and the toolchain version. The source is fetched by commit, whose hash covers every file; GitHub does not promise stable bytes for its archives. The pin moves to `third_party/` with the adapter plugin (task 3.1), where the check of the third-party notices covers it. Cargo runs with `--locked --offline` after a fetch step. The release packages contain the plugin only after decision D4.

### Decisions

The user approved D1 to D4 and D6 as recommended on 2027-01-01. D5 is open.

| | Question | Recommendation |
|---|---|---|
| D1 | Amend P-7 to "Hefesto embeds a simulation engine; ngspice now, ohmic as the intended successor", and P-5 with ohmic as the intended LVS engine? | Yes. It records the direction of 2027-01-01 |
| D2 | May an optional part of the build need Rust? | Yes, off by default |
| D3 | If ohmic fails on a deck, may Hefesto use ngspice by itself? | No. Two engines in one result set hide differences |
| D4 | When do release packages contain ohmic? | After the Desktop Beta, marked as experimental until the default changes |
| D5 (open) | Was ohmic's LVS written from netgen's source (GPL)? | To be answered by ohmic's authors. It blocks only a later product use, not the cross-check |
| D6 | Does a cross-check failure block a merge? | Report only for the first two weeks, then required |

## Path after this change

1. **Default simulation engine:** the conditions in "Change of the default engine" hold; the user decides; ngspice stays selectable for at least one release. Removing it ends the LGPL question of D-28 for the desktop.
2. **iPadOS (M14):** decided with #114 closed and a test on a device. ohmic reads Verilog-A source, so no compiled models have to be linked into the app.
3. **LVS engine:** a change of its own, after #112 and #116. Its main question is netgen compatibility: translate PDK setup files into ohmic's rules, and keep Hefesto's LVS for `netgen-compat` and the `--netgen` console. The cross-check gives the evidence.

## Risks / Trade-offs

- [Two engines double the test work] → The same golden cases and worker tests serve both; only the reviewed list is new.
- [ohmic is young, and its first release is of December 2026] → Pinned commit, no default, and the parity record at every update.
- [Both programs share an error, as they have the same owner] → netgen's captured references stay the measure for Hefesto's LVS. The cross-check adds to them and replaces nothing.
- [The reviewed list becomes a place to hide errors] → Each entry needs a reason and expected answers, and planted faults cannot be excused.
- [Waiting in the progress function to pause is not a documented use] → Task 3.4 tests it with a long run, and asks ohmic for a statement.
- [Longer CI] → ohmic is cached by commit. The cross-check job has a limit of 30 minutes, nearly all of it for a first build of ohmic; the comparison itself takes seconds.

## Migration Plan

Each task group is its own PR and leaves `main` releasable. Group 2 (cross-check) does not need groups 3 to 5. Rollback: turn `HEFESTO_BUILD_OHMIC` off; testbenches that name ohmic then open and report that the engine is missing.

## Open Questions

- Which ohmic version is pinned first? 0.4.0 works for all groups but live waveforms. A later one is a change of `pin.json`.
