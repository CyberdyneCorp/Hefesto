# Digital flow (M10)

This page is for contributors to the M10 digital flow: hardened blocks
(`block`), LibreLane configurations, runs and results (`flow`), and the
mixed-signal checks and macro export. The plan is
`openspec/changes/m10-digital-flow` (design D1 for rounds and gates, D2 for the
licence boundary, D3 for ownership and hooks, D16 for the golden cases, D17 for
fuzzing, D18 for performance, D20 for the exit list). Behaviour is defined by
the capabilities `digital-flow-block-import`, `digital-flow-run`,
`digital-flow-results` and `digital-flow-mixed-signal`. Decisions are in
`docs/decisions/open-questions/DIGITAL.md` and summarized in
`docs/decisions/m10-digital-flow-decision-table.md`.

The reference is LibreLane 3.0.17 (`librelane/librelane` @ `8494d4fe`), not
Magic, for runs and results; block import, placement, extraction and LVS are
compared with Magic 8.3.694 and netgen reading the same GDS and LEF. Hefesto
never bundles, links or ports LibreLane (Q-DIGITAL-9, design D2): it runs the
user's installation as an external process, and in CI the pinned container
image. The digital flow is a native capability, so no code path branches on
`magic-compat` (design D5).

## Areas, owners and tests

Sources are under `src/core/src/digital/` and headers under
`src/core/include/hefesto/digital/`. The owners are the workstreams of design
D3; a workstream edits only what it owns, and a change elsewhere goes through
the owner. Tests live in `tests/unit/digital/<sub>/`, owned by the workstream
of the module tested, and carry
`[cap:<capability>][req:<exact requirement heading>]`.

| Module | Path (`digital/…`) | Owner | Diagnostic codes |
|---|---|---|---|
| Manifest types, reader, writer; block store, index, lazy loader | `block/manifest/`, `block/store/` | BLOCK | `DIGITAL-BLOCK-*` |
| Import sources, view inference, copy; consistency checks, pin mapping, representations, attachments, DEF inspection, update, subcell sharing | `block/{import,check,pins,rep,attach,update}/` | IMPORT | `DIGITAL-BLOCK-*` |
| Placement transform, grid check, instance names, halo; supply maps, supply check, `PDN_MACRO_CONNECTIONS`, straps | `place/`, `supply/` | PLACE | `DIGITAL-PLACE-*` |
| Span-keeping JSON and YAML, configuration document, catalogue, `MACROS` writer, new design | `config/`, `assets/digital/` | CONFIG | `DIGITAL-CONFIG-*` |
| Installations, version query, tested set, `pdk_hashes.yaml`, login environment; launch, process host interface, watcher, progress, status, cancellation, records, consent, run list | `install/`, `run/`, `src/platform_posix/…/flow_process_host.*` | RUN | `DIGITAL-RUN-*` |
| Summary, metrics, gates, comparison, log index; report readers and layout mapping | `results/`, `reports/` | RESULTS | `DIGITAL-RESULT-*` |
| Extraction and LVS with blocks, sign-off evidence; macro package, Verilog black box, pre-export checks, symbols | `netlist/`, `export/` | MIXED | `DIGITAL-EXPORT-*` |
| `block` and `flow` commands, CLI entry points | `cmd/` | SCAFFOLD skeleton; each workstream its subcommands | — |
| Diagnostic table | `codes.cpp`, `docs/diagnostics/codes/digital.md` | SCAFFOLD (rows added by each workstream) | — |
| Desktop view models and windows | `src/shell/desktop/src/digital_*.cpp`, `tests/unit/digital/shell/` | SHELL | — |
| Boards and UI conformance | `docs/design/mockups/Digital{Blocks,FlowRun,Results}.dc.html`, `docs/design/m10-digital-flow-ui-conformance.md` | DESIGN | — |
| Golden cases, comparator, fake `librelane`, fixture job | `tests/golden/DIGITAL/**`, `tools/golden/{authoring/digital_cases.py,compare/digital_json.py,fake_librelane/,librelane_fixtures/,digital_replay.py}` | GOLDEN | — |
| Benchmarks | `bench/digital/`, the `digital-bench` job in `perf.yml` | PERF | — |
| Roadmap, CHANGELOG, README line, notices row, specs index, this page | see design D3 | INTEGRATION | — |

Shared files (`src/core/CMakeLists.txt`, `tests/unit/CMakeLists.txt`,
`tests/fuzz/CMakeLists.txt`, `diag/codes.cpp`, `cmd/all_commands.cpp`, the CLI
options, the menu bar, `golden-capture.yml`, `pins.toml`, `perf.yml`,
`THIRD_PARTY_NOTICES.md`, `docs/roadmap.md`, `CHANGELOG.md`) get additive edits
only, each in its own commit; `docs/specs-index.md` is regenerated with
`python3 scripts/gen_specs_index.py`, never hand-merged.

## Hooks into other areas

The digital area reaches other areas only through these hooks. Each is an
additive list or callback with an empty default, owned by the area that holds
it; no existing behaviour changes when no block is present, and each landed in
its own commit with tests under `tests/unit/digital/hooks/` and
`tests/unit/digital/hooks_place/`.

| Hook | Where | What the digital area registers |
|---|---|---|
| H1 cell lookup | `cell/resolver.hpp` (`CellResolver`, consulted by `read_cell` before the cell search path; `cell/session.hpp`, `cell/mag_io.hpp`) | the block store's resolver, so a block is found before a `.mag` file of the same name (Q-DIGITAL-12) |
| H2 `.mag` save | `cell/mag_io.hpp` (`kBlockCellProperty`, `HEFESTO_BLOCK`), `cell/cell_io.cpp` | nothing to register: `save_cell` refuses and `writeall` skips a cell carrying `HEFESTO_BLOCK` ("Read-only block cells") |
| H3 edit refusal text | `db/read_only_hook.hpp` (`ReadOnlyExplainer`) | an explainer that answers an edit of a block cell with `DIGITAL-BLOCK-008` naming the block |
| H4 GDS write check | `gds/write/validators.hpp` (`register_pre_write_validator`) | a validator that refuses `gds write` while an abstract-only block is in the written hierarchy (Q-DIGITAL-5, -45) |
| H5 DRC supplementary findings | `drc/commands/reporting.hpp` | a provider whose halo intrusions are merged into DRC results as warnings |
| H6 instance rename, remove and `.mag` read | `src/core/include/hefesto/db/use_observer.hpp` (called from `db::rename_use` and `db::remove_use` in `db/hierarchy.cpp` and at the end of a `.mag` read in `cell/mag_reader.cpp`) | an observer list, empty by default; the digital supply observer renames or drops the instance's `HEFESTO_BLOCK_SUPPLY` entry in the parent's undo step and prunes stale entries at load (task 5.3, Q-DIGITAL-15, -102) |
| H7 bulk use removal | `db::remove_all_uses` in `db/hierarchy.cpp`; `CellDef::erase_indexed_use` in `db/cell.cpp` | removes every use of a cell newest first (undo record, id, index per use), filters each child's instance list once before any use is destroyed and calls H6 after every use is gone; used by `clear_cell` so clearing n uses is linear (D18). Changes existing db internals: the MODEL owner reviews it |

A new hook follows the same rules: a list with an empty default in the owning
area, a test that the area behaves as before with nothing registered, and a
row here and in design D3.

## The fake `librelane`

`tools/golden/fake_librelane/fake_librelane.py` (stdlib Python) stands in for
LibreLane in unit tests and in the DF-RUN golden cases, so runs are tested
deterministically without installing the flow. It accepts LibreLane 3.0.17's
command line, answers `--bare-version`, grows a run directory step by step with
the real step naming (the bundled Classic step list, or a replay of the
committed `spm` fixture's step directories, `resolved.json` and `final/`), and
exits with a scripted status. A scenario can fail or hang at a given step,
defer an error, and handle SIGINT and SIGTERM as scripted; the fake writes
`fake-argv.json` and a timestamped `fake-events.jsonl` that the tests check.

The scenario is a JSON document named by the environment variable
`FAKE_LIBRELANE_SCENARIO`. Register the fake as a native installation
(`flow install add`) pointing at the script, and set the scenario before
`flow run`. Its self-test is `tools/golden/tests/test_fake_librelane.py`
(part of `golden-tools.unit`).

## LibreLane fixtures and the capture flow

Real LibreLane outputs are produced only in CI, never locally (no LibreLane,
KLayout, Magic or Docker on a developer machine is assumed).

- **Gate G1-MAGIC.** The layout-side cases DF-IMP-16, -17 and DF-MS-12..14 are
  ordinary `case.toml` cases of the regular capture job in
  `golden-capture.yml`, captured from Magic 8.3.694 at `fc5daa9e` and netgen.
  Capture only the affected cases; never edit `expected/` by hand.
- **Gate G1-LL.** The `librelane-fixtures` job of `golden-capture.yml`
  (dispatch input `librelane-fixtures=true`) runs the official LibreLane 3.0.17
  container image pinned by digest in `tools/golden/pins.toml`
  `[tools.librelane]`, with sky130A from the ciel release of LibreLane's own
  `pdk_hashes.yaml` commit (Q-DIGITAL-36) and `--manual-pdk`, on the examples
  `spm` and `spm-user_project_wrapper`. `tools/golden/librelane_fixtures/job.py`
  prunes each run to the files of "Run directory layout" (at most 24 MiB, with
  `PRUNED.txt`) and normalizes timestamps and tags; `catalogue.py` writes
  `assets/digital/librelane-3.0.17-{variables,steps}.json`. With
  `librelane-fixtures-pr=true` the job pushes the outputs to
  `capture/librelane-fixtures-<run id>` and opens a capture pull request; the
  gate is met when that pull request is merged. Replays and the determinism
  check compare `final/`, metrics, reports and `state_out.json` only
  (Q-DIGITAL-37).
- `python3 -I tools/golden/authoring/digital_cases.py --dispatch` prints the
  dispatch command; `--check` verifies that the case directories match the
  generator.

## Adding a LibreLane version to the tested set

The tested set is an exact list (Q-DIGITAL-19), initially `3.0.17`. A version
outside it runs after a one-time "untested version" warning
(`DIGITAL-RUN-003`). A version joins the list only after the live CI case
DF-RUN-15 (the Classic flow on `spm` launched through
`hefesto-cli --flow-run --allow-external-flow`) passes with it. To add one:

1. Pin the new image digest, commit and tag commit in a new
   `[tools.librelane]` entry of `pins.toml` and capture its fixtures, variable
   catalogue and step list through the `librelane-fixtures` job and its
   capture pull request.
2. Dispatch the live cases (DF-RUN-15, DF-MS-09) with that version and record
   the green run id.
3. Only then append the version to `tested_versions` in `pins.toml` and to the
   tested list of `digital/install/` (`is_tested`), add its catalogue and step
   list to `assets/digital/`, add a `THIRD_PARTY_NOTICES.md` row for the new
   data, and cite the run id in the pull request.

## Golden replay

`tools/golden/digital_replay.py` replays the DIGITAL cases whose
`digital.toml` says `replay = "cli"`: each case runs in a scratch copy of its
`input/` with `TZ=UTC` and `LC_ALL=C`, each step runs
`hefesto-cli --pdk-root=<root> <args>`, and its `expect` is checked (exit
status, diagnostics, absent files, file hashes, `digital-json` and
`json_subset`). DF-RUN cases drive the fake `librelane` (`{fake}`, `{work}` and
`{repo}` are substituted in step arguments); `HOME` and `XDG_STATE_HOME` stay
inside the scratch copy. The CTest `golden-digital.replay` runs it:

```sh
cd tools/golden
python3 digital_replay.py --hefesto-cli <build>/src/cli/hefesto-cli [CASE_DIR ...]
```

Cases with `unit` steps are covered by `tests/unit/digital/`. The new
comparator `digital-json` (`tools/golden/compare/digital_json.py`) compares
canonical JSON with numbers as source text; a tolerance is allowed only for the
live cases. Its self-test is `cd tools/golden && python3 -m compare --self-test`.

## Fuzz targets (design D17)

Each target runs 10 minutes in `fuzz-nightly.yml` with no crash, leak or
timeout before the exit; the nightly job finds a target from its corpus folder,
and targets are registered append-only in `tests/fuzz/CMakeLists.txt`.

| Target | Input |
|---|---|
| `fuzz_block_manifest` | manifest text |
| `fuzz_macros_entry` | JSON and YAML `MACROS` entries with `dir::` and other prefixes |
| `fuzz_block_import` | small crafted LEF and GDS pairs through `plan_import` |
| `fuzz_flow_config` | span-keeping JSON and YAML with random edits; untouched bytes round-trip |
| `fuzz_run_dir` | `resolved.json`, `state_out.json`, `metrics.json`, `hefesto-run.json`, `digital.json`, `process.json` |
| `fuzz_magic_drc_rpt`, `fuzz_openroad_drc`, `fuzz_antenna_rpt` | the report grammars |
| `fuzz_digital_commands` | crafted `block` and `flow` command lines, process starts routed to a recording host (round 3) |

`.lyrdb` is fuzzed by the sign-off target; LEF, GDS, DEF and netgen JSON by
their existing targets. libFuzzer runs in CI; record the fuzz-nightly run id
in the task note.

## Performance (`digital-bench`, design D18)

`bench/digital/` (landing in round 3) holds the D18 workloads (block import, a synthetic large
block, representation switch, project open with 20 blocks, `gds write` with a
large block against Magic's instruction count, supply and halo check, run
watcher, report and log parsing, violation mapping, a 1,000-run list), run by
the `digital-bench` job of `perf.yml`. A gate not met blocks the exit;
recording a baseline does not waive it. The M3 Pro rows are measured by the
user; M1 Mac and iPad numbers are recorded, not gated.

## Checks before a pull request

- `openspec validate --all --strict`
- `python3 scripts/check_milestone_readiness.py --milestone M10` (no
  `digital-flow-*` entry)
- `python3 scripts/check_requirement_coverage.py --capability <capability>
  --classes exact,behavioral,native` for each of the four capabilities
- `python3 scripts/check_third_party_notices.py`
- `python3 -I tools/golden/authoring/digital_cases.py --check`
- the unit tests of the areas you touched, and the cognitive complexity of
  changed functions (15 at most in the core, 25 for a reader's field switch,
  8–12 in view models)
