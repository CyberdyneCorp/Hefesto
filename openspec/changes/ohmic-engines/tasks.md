# Tasks

No task starts before 1.1. Group 2 can run beside groups 3 to 5.

## 1. Decisions and pin

- [x] 1.1 Get the user's approval of D1 to D6 (design.md) and record it: P-5 and P-7 in `docs/decisions/product.md`, new entries in `docs/decisions/open-questions/SIM.md` and `LVS.md`. Verify that each new entry has a `Resolution:` line and that `check_milestone_readiness.py --summary` counts them as resolved.
- [x] 1.2 Name this change in `docs/roadmap.md` (after the Desktop Beta; group 2 may come before it). The two new capabilities join a milestone's list when the deltas are synced to `openspec/specs/`. Verify with `check_roadmap_coverage.py`.
- [x] 1.3 Add `tests/lvs_cross_check/ohmic-pin.json` and `scripts/build_ohmic.py`, which checks the commit, the hash of the lock file and the toolchain version. Verify with a test that a changed file fails, and a second build with `--offline`.

## 2. LVS cross-check in CI

- [x] 2.1 Write `scripts/lvs_cross_check.py`: run both programs on one pair, reduce both answers to `match`, `mismatch` or `no verdict`, with a time limit. Verify with unit tests on stored outputs of each kind, including a refused device, an error and a timeout.
- [x] 2.2 Adapt inputs on copies (title line) and mark cases with setup statements that have no counterpart as not comparable, with the reason. Verify with a test that an unknown setup statement is never skipped silently.
- [x] 2.3 Add the Beta cells of sky130, gf180mcu and sg13g2 and a generator for the planted faults (open, short, exchanged pins, wrong size, missing device). Verify that Hefesto answers `mismatch` for each planted fault.
- [x] 2.4 Add the reviewed list with the checks for missing, changed and stale entries and for the recorded number of comparisons. Review each of today's differences and give it a reason. Verify with a test for each failure, and that a planted fault with an entry still fails.
- [ ] 2.5 Add the CI job with ohmic built from the pin and cached by commit, and describe in `docs/contributing/` how to read a failure. Verify on a branch that a planted wrong verdict turns the job red and a second run uses the cache.
- [ ] 2.6 Apply D6 (required after the report-only time). Verify with the job's settings and a line in the roadmap.

## 3. ohmic adapter plugin

- [ ] 3.1 Move the pin to `third_party/ohmic/`, list ohmic and its packages in the notices, and build `hefesto-ohmic-adapter` behind `HEFESTO_BUILD_OHMIC`, with load, run, vectors and errors. Verify with the adapter tests that exist for ngspice, run on both plugins: divider, RC transient, AC, and a deck with an error that names its line.
- [ ] 3.2 Let the worker load the plugin of the job's engine, and only that one. Verify on Linux and macOS with a test that lists the worker's loaded libraries.
- [ ] 3.3 Progress and cancellation. Verify that a cancelled long transient ends within the time limit of ngspice and keeps its rows.
- [ ] 3.4 Pause and resume by waiting in the progress function. Verify that the result equals, bit for bit, that of a run without a pause, and that a cancel during a pause works.
- [ ] 3.5 Commands: `setseed`, `set ngbehavior=` and refusal of others. Check whether ohmic can take a seed; if not, file the request and refuse decks with random draws. Verify that a seeded run repeats exactly, or that the refusal names the reason.
- [ ] 3.6 Vector names in ngspice's form, for device quantities and subcircuit nodes too. Verify with the SIM naming cases (SIM-NET-03, SIM-UI-04) and a layout probe.
- [ ] 3.7 Crash containment, memory limit and sandbox with ohmic. Verify with the worker tests on both engines, including a killed worker and a deck that tries to read outside the allowed folders.
- [ ] 3.8 Extend `check_engine_boundary.py` and `check_third_party_notices.py` to ohmic and its packages. Verify with tests that a use of `ohmic_` in the core and a missing notice both fail.

## 4. Choosing the engine

- [ ] 4.1 Engine field in the testbench file and the default setting. Check what earlier releases do with the field. Verify with round trips of old and new files, and a testbench that names a missing engine.
- [ ] 4.2 `sim engine` keys `engine` and `engines`, and `sim engine use`. Verify with the scenarios of the delta and both `magic-compat` modes.
- [ ] 4.3 Engine and version in stored results and exports. Verify that an old result opens and shows ngspice, and that a comparison across engines says so.
- [ ] 4.4 Testbench panel: choice of engine, unavailable engine with the reason, and the note on live data. Verify with shell tests and captures on Linux and macOS.
- [ ] 4.5 User documentation: choosing an engine, what differs, and how to give Verilog-A sources for sg13g2. Verify that the documented sg13g2 example runs in CI.

## 5. Parity record

- [ ] 5.1 Replay SIM and SIMADV with ohmic in the golden runner, with the references of ngspice 47. Verify that the runner gives each case one of the four classes and that no reference file changes.
- [ ] 5.2 Add the reviewed list with its checks, and a reason or an ohmic issue for each entry. Verify with tests for a new, a changed and a stale difference.
- [ ] 5.3 Add ohmic to `sim-bench` beside ngspice. Verify that both are measured one after the other on the same runner and that the report gives medians.
- [ ] 5.4 Add a CI leg on Linux and one on macOS. Verify that values agree between the two platforms within the tolerance of "Cross-platform result consistency".
- [ ] 5.5 Write the first parity report: counts for each class, job times and open ohmic issues, with a recommendation on the default engine. Verify that each condition of "Change of the default engine" has a line with its evidence.

## Workflow follow-up

- After the last group: sync the deltas and archive the change.
- Propose the later changes (default engine, LVS engine, iPadOS) when their conditions hold.
