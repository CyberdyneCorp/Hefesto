# Contributing to Hefesto

This page covers the day-to-day workflow: building, running each kind of test, and the rules every pull request follows. The build itself (presets, options, offline rebuilds, source layout) is described in [docs/building.md](../building.md).

## Before you start

- Behavior is defined by the specs in `openspec/specs/`. Medium or large changes, and any change to a requirement, go through an OpenSpec change (`openspec/changes/<id>/`) with a proposal, design and tasks. Run `openspec validate --all --strict` before pushing.
- Changes to scripting, the sandbox, consent or any command a script can reach follow [the scripting security model](security.md) (sandbox, trust, review findings, "Adding a command safely").
- Hefesto is licensed under Apache-2.0 (decision P-9). Read the [clean-room rule](#clean-room-rule) before touching LVS, schematic or OASIS code, and the [schematic clean-room process](cleanroom.md) before taking any M8 task.
- Plotting, view export and maze routing (M10): the areas, owners and test directories, the `magic-cairo` capture variant, the five fuzz targets and the Lanczos table generator are described in [plot-route.md](plot-route.md).
- Digital flow (M10): the areas, owners and hooks H1–H6, the fake `librelane`, the LibreLane fixture job and capture flow, how a LibreLane version joins the tested set, golden replay, fuzz targets and `digital-bench` are described in [digital-flow.md](digital-flow.md).
- Supported compilers: GCC 11+, Clang 14+, Apple Clang 15+ (Xcode 15). CMake 3.25+ and Ninja.

## Build

```sh
cmake --list-presets                # presets available on this host
cmake --preset macos-debug          # or linux-debug
cmake --build --preset macos-debug
```

| Preset | Use it for |
|---|---|
| `linux-debug`, `macos-debug` | everyday development |
| `linux-release`, `macos-release` | release builds, profiling |
| `linux-asan`, `macos-asan` | AddressSanitizer + UndefinedBehaviorSanitizer runs |
| `linux-tsan` | ThreadSanitizer runs (the background DRC worker; desktop off) |
| `linux-fuzz` | libFuzzer targets (Clang on Linux only) |
| `macos-xcode` | working in Xcode |
| `ipados` | checking that the core configures and builds for iPadOS (configure only) |
| `ci-linux`, `ci-linux-desktop`, `ci-macos` | reproducing a CI leg locally (warnings are errors) |

The desktop app (`hefesto`) is built only when a Vulkan SDK is found. Core and CLI never need it.

## Run the tests

```sh
ctest --preset macos-debug                 # everything registered with CTest
ctest --preset macos-debug -L unit         # Catch2 unit tests only
ctest --preset macos-debug -L golden       # golden replay of captured cases
ctest --preset macos-debug -L golden-tools # unit tests of the golden comparators
ctest --preset macos-debug -LE network     # everything except the PDK download test
ctest --preset macos-debug -L golden-slow  # the standard-cell DRC corpus (slow; run apart, as CI does)
ctest --preset macos-debug -R 'Magic string hash'   # by test name
```

### Unit tests and traceability

Unit tests use Catch2 v3 and live in `tests/unit/<area>/`. Every test names the capability and the requirement it covers in its tags, using the exact `### Requirement:` heading from the spec:

```cpp
TEST_CASE("bucket of short key",
          "[cap:hefesto-output-determinism][req:Magic string hash table]") { ... }
```

Every `exact` and `behavioral` requirement needs at least one such test (capability `hefesto-testing-strategy`, requirement "Requirement-traceable tests"). CI publishes the uncovered requirements in the job summary of the `lint` job. Run the report locally:

```sh
python3 scripts/check_requirement_coverage.py --milestone M0        # markdown to stdout
python3 scripts/check_requirement_coverage.py --format json --output coverage.json
python3 scripts/check_requirement_coverage.py --milestone M0 --classes exact,behavioral,native
```

The report also lists tags that name no existing requirement, which usually means a typo in the requirement name.

Each area (M1: `tech`, `db`, `cell`, `display`, `view`, `pdk`, `app`; M2: `undo`, `select`, `connect`, `ui`, `wiring`; M3: `drc`, `hints`; M4: `script`, `pcell`, `tools`, `gui`) builds one executable `hefesto_<area>_tests` from every `*_test.cpp` in `tests/unit/<area>/`, so a new test file needs no CMake edit (reconfigure picks it up). The `drc` area is split into subdirectories, each with its own sources list and executable: `src/core/src/drc/{rules,check,engine,commands}/` (each with a `sources.cmake` assembled by `drc/sources.cmake`) and `tests/unit/drc/{rules,check,engine,commands}/` (`hefesto_drc_rules_tests`, `hefesto_drc_check_tests`, `hefesto_drc_engine_tests`, `hefesto_drc_commands_tests`), plus `tests/unit/drc/*_test.cpp` (`hefesto_drc_tests`: the shared types and the end-to-end tests). The M4 areas `script` (`tcl`: the embedded Tcl and its sandbox; `binding`: the `magic::` commands, tags and variables; `pdk`: PDK startup, consent, menu interception) and `pcell` (`framework`: `gencell`, dialogs, naming; `native`: the C++ generators per PDK) are split the same way (`src/core/src/{script,pcell}/<sub>/sources.cmake`, `tests/unit/{script,pcell}/<sub>/`); `tools` (readspice and the auxiliary tools) and `gui` (the GUI manager view models) are single areas. The M5 areas `mask`, `gds` and `cif` and the M6 areas `lef` (`lex`, `tech`, `via`, `read`, `write`, `command`), `def` (`read`, `write`), `oasis` (`codec`, `read`, `write`, `command`) and `extract` (`tech`) are split the same way (`tests/unit/<area>/<sub>/` builds `hefesto_<area>_<sub>_tests` once it has a test); `extflat` (the `.ext` read subset pulled forward from M7) is a single area. M10 adds `view3d` (`stack`, `mesh`, `camera`, `client`, `pick`, `section`, `export`, `overlay`), split the same way, plus `tests/unit/view3d/*_test.cpp` (`hefesto_view3d_tests`: the shared and cross-workstream tests). M8 adds `schem` (the xschem-compatible schematic editor, `openspec/changes/archive/2026-12-05-m8-schematic` design D3), split the same way, each subdirectory owned by one workstream: `file` (FORMAT: `.sch`/`.sym` reader and writer), `sym`, `lib` and `tcl` (SYMLIB: symbols, libraries and search paths, `xschemrc`, the `tcleval` bridge), `net` (NETLIST: connectivity, bus notation, `expr`, SPICE netlisting), `edit` (EDIT), `cmd` (CMD: the `schematic` and `xschem` commands) and `sim` (SIMINT); `tests/unit/schem/{file,sym,lib,tcl,net,edit,cmd,sim,devlib,security}/` build `hefesto_schem_<sub>_tests` (`devlib` tests the clean-room system library `assets/schematic/xschem_library/devices/`, `security` the script sandbox of task 12.1), plus `tests/unit/schem/*_test.cpp` (`hefesto_schem_tests`: the shared scaffold tests). M7 extends `extract` with `node`, `file`, `cap`, `device`, `hier`, `command` and `length` (`tests/unit/extract/<sub>/` builds `hefesto_extract_<sub>_tests`), and adds `netlist` (`spice`, `sim`, `extcheck`) and `extresist` (`network`, `command`, `output`), split the same way, and `antenna`, a single area (`openspec/changes/archive/2026-11-30-m7-extraction` design D2, D3). Schematic work follows the [schematic clean-room process](cleanroom.md). Tests that run PDK scripts need the pinned data sets and skip without them. Threaded code (the background DRC worker, `drc::BackgroundHost` and the desktop host) is tested under ThreadSanitizer (`linux-tsan`, or `macos-debug` with `-DHEFESTO_SANITIZERS=thread`). Header-only helpers shared by several areas live in `tests/unit/common/` (for example `reference_data.hpp`, which locates the pinned PDK and Magic data of `scripts/fetch_pdk.py`). Tests that need that data skip when it is absent. The PDK install test over the network is a separate executable, `hefesto_pdk_network_tests`, with the label `network` instead of `unit`; `HEFESTO_SKIP_NETWORK_TESTS=1` makes it skip, and CI runs it on one leg only.

### Diagnostic codes

Each area owns its codes (`AREA-TOPIC-NNN`) in `src/core/src/<area>/codes.cpp` and documents them in `docs/diagnostics/codes/<area>.md`; the M0 codes are the `core` area in `src/core/src/diag/codes.cpp` and `docs/diagnostics/codes.md`. The M2 areas use the prefixes `UNDO`, `SELECT`, `CONNECT`, `UI` and `WIRE` (the `wiring` area's document is `codes/wire.md`); M3 adds `DRC` and `HINTS`; M4 adds `SCRIPT` (topics `SCRIPT-TCL`, `SCRIPT-SANDBOX`, `SCRIPT-BIND`, `SCRIPT-PDK`, `SCRIPT-TRUST`, one fragment per `script/<sub>/codes.inc`, assembled like `drc`), `PCELL`, `TOOLS` and `GUI` (`codes/{script,pcell,tools,gui}.md`); M5 adds `MASK`, `GDS` and `CIF` (`codes/{mask,gds,cif}.md`), each assembled from one fragment per subdirectory (`mask/{style,ops,plane,gen,input}/codes.inc`, `gds/{stream,read,write,command}/codes.inc`, `cif/{read,write,command}/codes.inc`) like `drc`. The M5 scaffold's stub code `CORE-NOTIMPL-005` is retired. M6 adds `LEF`, `DEF` and `OASIS` (`codes/{lef,def,oasis}.md`, one fragment per subdirectory: `lef/{lex,tech,via,read,write,command}/codes.inc`, `def/{read,write}/codes.inc`, `oasis/{codec,read,write,command}/codes.inc`), `EXTRACT` (`extract/tech/codes.inc`) and `EXTFLAT` (`extflat/codes.inc`), assembled the same way. The M6 scaffold's stub code `CORE-NOTIMPL-006` is retired (never reused). M10 adds `VIEW3D` (`codes/view3d.md`, one fragment per `view3d/<sub>/codes.inc`, topics `VIEW3D-<TOPIC>`). M8 adds `SCHEM` (`codes/schem.md`, one fragment per `schem/<sub>/codes.inc`, topics `SCHEM-FILE`, `SCHEM-SYM`, `SCHEM-LIB`, `SCHEM-TCL`, `SCHEM-NET`, `SCHEM-EDIT`, `SCHEM-CMD`, `SCHEM-SIM`), assembled by `src/core/src/schem/codes.cpp` the same way. The `drc` table is assembled by `src/core/src/drc/codes.cpp` from one fragment per subdirectory (`drc/<sub>/codes.inc`, topics `DRC-LINT`/`DRC-TECH`, `DRC-CHECK`, `DRC-ENG`, `DRC-CMD`); add a code to its fragment, sorted by code. After adding a code, regenerate the table between the document's `BEGIN`/`END DIAGNOSTIC CODES` markers with `hefesto-cli --diagnostic-codes=<area>` (replace only that block; the prose around it is hand-written). A released code is never renumbered or reused; a retired code keeps its row, marked "Retired". The unit test "each area's code table matches its document and prefix" fails when a table and its document disagree.

### Golden suite

Golden cases compare `hefesto-cli` output with output captured from the pinned reference tools (Magic, netgen, ngspice). The inventory of planned cases is `tests/golden/<AREA>/CASES.md`; a captured case lives in `tests/golden/<AREA>/cases/<case-id>/` with its manifest, `input/` and `expected/` (with `provenance.json`). See `tools/golden/` for the capture runner, the comparators and the reference container.

- Replaying never needs the reference tools: `ctest -L golden` runs `hefesto-cli` on each captured case and compares with the canonical comparators.
- Capturing (regenerating `expected/`) runs the reference tools in the pinned container, built only in CI by the capture workflow (`.github/workflows/golden-capture.yml`). On a pull request that adds or edits a `case.toml` or its `input/`, the workflow verifies the captured cases and captures every case without `expected/`; the new `expected/` directories come back as the `golden-expected` artifact, to review and commit. A manual run (`workflow_dispatch`) takes `mode` (`both`, `verify`, `capture`) and an optional list of cases. Do not edit files in `expected/` by hand.
- Cases compared with Magic's console (`tool = "magic"`) run `hefesto-cli --diagnostics=magic`, and each command line of `commands.hef` matches one `puts` line of `commands.tcl`; the `magic-console` comparator drops Magic's startup preamble (`tools/golden/compare/magic_console.py`).
- Masks (`tools/golden/compare/masks.py`) remove fields that never match by design: time stamps, and Magic output of features outside the milestone (`magic-tech-sections`: Magic's extract-section messages at `tech load` (extraction is M7); `mag-checkpaint`: the DRC check areas Magic writes into `.mag` files). The authoring generator adds both to every M1 case.
- A case whose Magic output shows behavior Hefesto deliberately does not reproduce (a Magic bug fixed under decision X-2, or another resolved open question) is listed in `tests/golden/deviations.toml` with its decisions and the outputs allowed to differ. Replay reports it as a skipped DEVIATION; it fails if any other output differs, or if it starts to pass (then remove the entry). Never list a case there for a Hefesto bug.
- A case whose Magic output needs a feature of a later milestone (a command or engine not built yet) is listed with `deferred = "<milestone>"` and a reason naming the missing feature (for example CMDEDIT-LBL-07 waits for M3's DRC check plane). The milestone that brings the feature removes the entry; see `tools/golden/README.md`.
- Case inputs are generated by the authoring modules in `tools/golden/authoring/`: the M1 generators, plus `cmdedit_cases.py` (CMDEDIT editing commands), `ui_dispatch_cases.py` (UI command dispatch, macros, tools) and `m2_cases.py` (the other M2 MODEL/TECH/UI cases; `--not-authored` lists the cases left for later milestones). M3: `drc_cases.py` holds the DRC case specs (on the synthetic `drctest.tech`, plus the standard-cell corpus cases), written by `m3_cases.py` together with the `m3_specs()` of `misc_cases.py`, `model_cases.py`, `tech_cases.py` and `cell_cases.py`. M4: `m4_cases.py` writes the 90 SCRIPT cases of `script_cases.py` (every case is a `tclcase.TclCase`: Magic and `hefesto-cli` run the same `commands.tcl`; PDK cases start from the PDK's rc file with `--trust-pdk` on the Hefesto side), the `m4_specs()` of `cell_cases.py` and `model_cases.py`, and the Desktop Alpha cases of `desktop_cases.py` (scripts in `tests/e2e/desktop_alpha_*.tcl`). M5: `m5_cases.py` writes the MASK cases of `mask_cases.py` (output styles, operators, hierarchical generation) and `mask_io_cases.py` (input styles, CIF, GDS read and write; hand-built GDS inputs come from `gdsgen.py`), the PDK probes of `mask_pdk_cases.py`, the `MASK-RT-<lib>` library round trips (harness `tools/golden/harness/gds_rt/gds_rt.tcl`, shards in `scripts/gds_rt_shards.py`) and the `m5_specs()` of `misc_cases.py` and `cell_cases.py`; `--deviations` regenerates its block of `deviations.toml`, `--dispatch-uncaptured` prints the capture dispatch of the cases without `expected/`. M6: `m6_cases.py` writes the LEFDEF cases (`lefdef_lef_cases.py`, `lefdef_def_cases.py`, `lefdef_pdk_cases.py` on the framework of `lefdef_cases.py`; `LEFDEF-RT-<lib>` library round trips compared through the `derived:digest` and `derived:lef-summary` reducers) and the OASIS cases of `oasis_cases.py` (families `oasis_{format,read,write,captured}_cases.py`). OASIS read cases compare Hefesto's `oasis read` with Magic's `gds read` of the GDS equivalent (`oasequiv.py`); write cases compare with Magic's `gds write` through the `stream-geometry`, `stream-hierarchy` and `stream-elements` comparators; the self-golden cases use the `oasis-spec` reference tool; `[[external]] source = "golden"` copies a committed file under `tests/golden/` that several cases share. The DEF-write net cases take Magic's `.ext` files (`golden-capture.yml` mode `ext-inputs`, then `lefdef_cases.py --sync-ext`), and the KLayout/gdstk-written OASIS inputs come from mode `oasis-validate` and `oasis_cases.py --sync-captured`. The `MASK-RT-*` cases other than the three standard-cell ones carry `gds_rt = true` (CTest label `golden-gds-rt`, left out of the per-leg runs) and are captured by the sharded `capture-gds-rt` job of `golden-capture.yml`. Edit the generator, not the generated `case.toml`/`input/`, and let the capture workflow produce `expected/`.
- M7: `m7_cases.py` writes the EXTRACT, NETLIST and MISC-ANT cases (`openspec/changes/archive/2026-11-30-m7-extraction` design D21) from its family modules: `extract_cases.py` (the flat and hierarchical EX rows on `authoring/exttest.tech`), `netlist_cases.py` (the NL-FLAT, NL-SPICE, NL-HIER, NL-SIM rows and NL-CHK-01, on hand-written `.ext` inputs and `authoring/nltest.tech`), `resnet_cases.py` and `rescmd_cases.py` (NL-RESNET, NL-RES), `antenna_cases.py` (MISC-ANT), `m7_smoke_cases.py` (NETLIST-SMOKE-01, the capture smoke cases) and `ext_pdk_cases.py` (the six `EXTRACT-PDK-<lib>` and `NETLIST-PDK-<lib>` standard-cell cases for sky130, gf180mcu and IHP, run with `--trust-pdk` and the PDK's default extract style); `m7_capture.py` holds the shared `[[collect]]` entries and the external-command case writer, `m7_audit.py` the requirement audit of task 17.2 (`--audit`) and `m7_pdk_report.py` the PDK cases' failing cells by record kind (`--pdk-report replay.json`). `m7_cases.py --deviations` regenerates the M7 block of `deviations.toml`, `--dispatch` and `--dispatch-uncaptured` print the `golden-capture.yml` dispatch, and `--exit-check` fails while an M7 row or deferral is left (design D25).
- M8: `schem_cases.py` writes the SCHEM cases of `tests/golden/SCHEM/CASES.md` (tool `xschem`, captured from xschem 3.4.8RC with GNU Awk as `awk` in the pinned image; inputs are Hefesto-authored or files of the Apache-2.0 PDK xschem sets, each `case.toml` naming its `provenance`, never a file of xschem's distribution: see [cleanroom.md](cleanroom.md)). A case lists `xschem_sets` in `[reference]`: the capture mounts those sets read-only at `/pdk/<variant>`, and replay copies them to `<work>/pdk/<variant>` and the system library to its own `CAD_ROOT`. Netlist cases run the capture's `input/run.sh` on the xschem side and `input/replay.hef` on the Hefesto side (`input/hefesto.hef` is the plain `schematic` scenario other tests read); Tcl cases run `input/case.tcl` in xschem and `input/hefesto.tcl` in Hefesto, the same steps with the capture's `/work/` and `/pdk/` paths made relative to the replay's work folder, wrapped so `hefesto-cli` prints only what the case writes. The capture drops xschem's driver text (start-up and `sourcing` lines, the `== <cell>` banners of `run.sh`) from `stdout.txt` and `stderr.txt` (Q-SCHEM-46, `tools/golden/goldenlib/schem_driver.py`), and mask `schem-hefesto-driver` drops `hefesto-cli`'s own start-up and `xschemrc` notes, so the streams are compared like any other output. The deviations block is generated by `schem_cases.py --deviations` from `REPLAYED` (cases whose file outputs and exit status match; a replayed case has no entry unless `REPLAYED_OPEN` lists outputs), `REPLAYED_OPEN` (outputs of a replayed case that still differ, with the reason), `DECIDED` (approved decisions such as Q-SCHEM-30), `LATER` and `LATER_OUTPUTS` (cases or outputs that a later milestone brings, such as the M9 simulation and LVS results) and `PENDING` (why a case is not replayed yet). `schem_cases.py --dispatch` prints the `golden-capture.yml` dispatch command; capture the affected cases only, and never edit `expected/` by hand. `replay.py --milestone M8` checks the state at the M8 exit (every output deferred to M8 must match).
- A manifest with `slow = true` (the sky130 and gf180mcu standard-cell corpus cases `DRC-STD-*`, design D14 of `openspec/changes/m3-drc`) gets the CTest label `golden-slow` instead of `golden`. The per-leg CTest runs leave it out (`-LE golden-slow`); it replays through `replay.py` on every leg and runs, timed on a Release build, in the `golden-slow` job of `.github/workflows/perf.yml`. It needs the `sky130` and `gf180mcu` data sets (`scripts/fetch_pdk.py`).
- CI runs the golden suite on every leg and fails if any platform's output differs from Linux x86_64, except for documented time-dependent fields (requirement "Cross-platform determinism checks").

### Fuzzing

Every reader of external input has a libFuzzer target in `tests/fuzz/` (requirement "Parser fuzzing"): scripts in the Tcl sandbox (`fuzz_tcl_sandbox`), SPICE netlists (`fuzz_readspice`), toolbar presets, technology files, `.mag` cells, `.dstyle`, `.cmap`, glyph files, outline fonts, `hefesto.project`, the PDK catalog and manifests, tar unpacking, offline pack manifests and install progress text, crash backup and archive files, the recent-projects list, key-binding (macro) files, the technology `wiring` section, `wire segment` coordinate files, the technology `drc` section (`fuzz_drc_section`: every style compiled, rescaled and printed, over the test, scmos and PDK decks), GDS streams plain and gzip (`fuzz_gds_reader`) and CIF files (`fuzz_cif_reader`), each read then written into memory, and the technology `cifoutput` and `cifinput` sections (`fuzz_cifoutput_section`, `fuzz_cifinput_section`); the M5 targets' seeds are regenerated by `tests/fuzz/gen_mask_seeds.py` and their caps are described in `docs/contributing/security.md` "Layout input"; and the M6 readers: LEF files (`fuzz_lef_reader`), DEF files after a fixed LEF library (`fuzz_def_reader`), the technology `lef` section (`fuzz_lef_section`), OASIS files plain and gzip, read then written as OASIS and GDS (`fuzz_oasis_reader`) and `.ext` netlists (`fuzz_ext_reader`), whose seeds are regenerated by `tests/fuzz/gen_m6_seeds.py` and whose caps are described in `docs/contributing/security.md` "LEF, DEF, OASIS and `.ext` input"; and the M8 schematic readers (design D19 of `openspec/changes/archive/2026-12-05-m8-schematic`): whole `.sch`/`.sym` files (`fuzz_sch_reader`, FORMAT), property and brace strings (`fuzz_schem_props`, FORMAT), bus notation and its expansion budget (`fuzz_schem_bus`, NETLIST) and the `expr` evaluator in both modes of `xschem-compat` (`fuzz_schem_expr`, NETLIST), seeded from the Hefesto-authored SCHEM golden inputs only (no PDK files), with their caps in `docs/contributing/security.md` "Schematic input"; and the M7 targets (design D22 of `openspec/changes/archive/2026-11-30-m7-extraction`): the technology `extract` section under six bases (`fuzz_extract_section`), `.ext` sets flattened and written as SPICE and `.sim` and netlisted hierarchically (`fuzz_ext_netlist`), extresist's `.ext` input model and the `.res.ext` overlay read (`fuzz_res_ext_reader`) and decoded two-cell layouts run through `extract all`, `ext2spice` and `extresist all` (`fuzz_extract_layout`), whose seeds are regenerated by `tests/fuzz/gen_m7_seeds.py` and whose harness caps are described in `docs/contributing/security.md` "Extraction, netlisting, extresist and antenna input". `.github/workflows/fuzz-nightly.yml` runs every target for 10 minutes each night (Q-SCHEM-33). libFuzzer needs LLVM Clang on Linux; Apple Clang does not ship it, so on macOS use the `macos-asan` preset for sanitizer coverage instead. Without `HEFESTO_BUILD_FUZZ`, every target is still built with a replay driver (`tests/fuzz/standalone_main.cpp`) and its seed corpus runs once as the CTest `fuzz-seeds.<target>` (label `fuzz-seeds`), on every platform.

```sh
cmake --preset linux-fuzz
cmake --build --preset linux-fuzz
mkdir -p /tmp/corpus
build/linux-fuzz/tests/fuzz/fuzz_tcl_sandbox /tmp/corpus -max_total_time=60
```

CI runs each target for 60 seconds on every pull request, and fails if any target with a seed corpus was not built. Seed corpora go in `tests/fuzz/corpus/<target>/`; a new target is added to `HEFESTO_FUZZ_TARGETS` in `tests/fuzz/CMakeLists.txt`, which refuses a target without a corpus. A crash found by fuzzing is fixed together with a regression test that replays the crashing input. The M10 plot and route targets (`fuzz_plot_section`, `fuzz_pnm_cmap_dstyle`, `fuzz_mzrouter_section`, `fuzz_iroute_commands`, `fuzz_maze_route`) are described in [plot-route.md](plot-route.md#fuzz-targets).

## Checks that run in CI

| Check | Command |
|---|---|
| SPDX header on first-party files | `python3 scripts/check_license_headers.py` |
| Pinned dependencies listed in `THIRD_PARTY_NOTICES.md` | `python3 scripts/check_third_party_notices.py` |
| No UI, GPU, Raven or process headers in the core | `python3 scripts/check_core_includes.py` |
| Requirement coverage report (report-only) | `python3 scripts/check_requirement_coverage.py` |
| Unit tests of the scripts above | `python3 -m unittest discover -s scripts/tests` |
| Specs, roadmap and specs index | `.github/workflows/openspec-validate.yml` |
| Schematic clean room: no xschem GPL header committed, SCHEM golden cases declare a Hefesto or PDK `provenance`, no `xschem ref:` trace under `src/` | `python3 scripts/check_cleanroom.py` (in `openspec-validate.yml`) |
| Build and test matrix, ASan, TSan, fuzz, golden determinism | `.github/workflows/ci.yml` |
| PDK xschem inventory (`tests/data/schem/inventory.json`) matches the cached xschem data sets (m8-schematic design D18) | `ci.yml` job `schem-inventory` (`python3 scripts/schem_inventory.py --check`) |
| Native PCell generators against the PDKs' Tcl generators (names and `.mag` files, D-29) | `ci.yml` job `pcell-equivalence` (`scripts/pcell_equivalence.py`, see `docs/building.md`) |
| Golden captures from Magic: verify the captured cases, capture the new ones | `.github/workflows/golden-capture.yml` |
| Workflow `run` steps keep their status through `\| tee` (`shell: bash` or `PIPESTATUS`) | `python3 -m unittest scripts/tests/test_workflows.py` |
| DRC throughput against Magic, background start latency, `golden-slow` corpus | `.github/workflows/perf.yml` (`bench/drc/drc_bench.py`) |
| GDS read/write instructions against Magic (`gds-bench`, gated by `bench/gds/gds_gate.py` and `bench/gds/baseline.json`), every library GDS round trip with its equivalence report (`gds-roundtrip`) | `.github/workflows/perf.yml` (`bench/gds/`; unit tests `python3 -m unittest discover -s bench/gds/tests`) |
| LEF/DEF read and write instructions against Magic (`lefdef-bench`) and OASIS read and write against Hefesto's GDS path (`oasis-bench`), each workload gated at its own baseline + 2 % by `bench/lefdef/baseline_gate.py` (`bench/lefdef/baseline.json`, `bench/oasis/baseline.json`; recording procedure in `docs/design/m6-ui-conformance.md` "Performance") | `.github/workflows/perf.yml` (`bench/lefdef/`, `bench/oasis/`; unit tests `python3 -m unittest discover -s bench/lefdef/tests`) |
| OASIS outputs and the 419-byte reference file checked by KLayout and gdstk (`strmxor`, strict reads, `strmcmp`; skips with reasons: OASIS-055-names XOR, OASIS-062 gdstk read, Q-OASIS-55) | `golden-capture.yml` mode `oasis-validate` (`tools/golden/oasis_validate.py`; unit tests in `tools/golden/tests/test_oasis_validate.py`) |
| MISC-PLOT PostScript and SVG files, captured and replayed, rendered by Ghostscript and resvg (CI-only tools, `tools/golden/pins.toml` `[ci_tools]`) | `golden-capture.yml` mode `plot-validate` (`tools/golden/plot_validate.py`; see [plot-assets.md](plot-assets.md#validating-plot-files-plot-validate)) |

The build matrix covers the oldest and newest supported compilers: GCC 11 and the newest GCC on Ubuntu 22.04/24.04, Clang 14 and the newest Clang, Linux aarch64, and macOS arm64 with Xcode 15 and the newest Xcode (requirement "Supported toolchains"). The newest-Clang leg also builds the desktop shell and runs its tests under X11 (Xvfb) and Wayland (headless Weston). The job `gpu-readback-lavapipe` builds only `hefesto_render_tests` and runs it on Mesa's software Vulkan driver (lavapipe, loaded alone through `VK_DRIVER_FILES`) with `HEFESTO_REQUIRE_VULKAN_DEVICE=llvmpipe`, so the GPU readback tests (`tests/unit/render/headless_gpu_test.cpp`) must run there: without that variable they skip when no Vulkan device exists; with it a missing device, or a device whose name does not contain the value, fails the test.

Every first-party source file starts with:

```cpp
// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
```

with `#` instead of `//` in CMake, Python and shell files.

## Clean-room rule

Hefesto reproduces the behavior of GPL-licensed tools but never contains their code (capability `hefesto-licensing`, requirement "Clean-room rule for GPL-sourced behavior").

- Do not copy, translate or closely paraphrase code from GPL projects, including **netgen**, **KLayout** and **xschem**.
- Implement behavior that must match those tools only from the Hefesto specifications. If a spec is not precise enough, raise it as a spec change; do not read the GPL source to fill the gap.
- This applies in particular to the netgen-compatible **LVS**, the **OASIS** features and the xschem-compatible **schematic** (`.sch`, `.sym`) editor.
- The `schematic-*` specs were written from xschem's source, so they follow a two-team process (capability `hefesto-licensing`, requirement "Two-team clean-room process for specs written from GPL source"): spec authors never implement those capabilities, implementers never follow `Evidence:` lines or `(xschem ref: ...)` traces, no xschem source tree is reachable from an implementation session, and golden inputs are Hefesto-authored or from the Apache-2.0 PDKs, never xschem's own files.
- KLayout may only be run as a separate, user-installed program on desktop (decision P-18). It is never linked or bundled.
- Magic (UC Berkeley notice) and ngspice (modified BSD, GPL parts excluded) are permissively licensed. Ported logic keeps their notices, recorded in `THIRD_PARTY_NOTICES.md`.

The [pull request template](../../.github/pull_request_template.md) asks you to confirm this for every pull request that touches these areas; for schematic code it has the clean-room checkbox for the author and the "author not on the spec team" item for the reviewer. The full process for the schematic editor (the two teams, the rules for implementation sessions, spec issues, the roster and the checks) is in [cleanroom.md](cleanroom.md).

## Pull requests

- One logical change per pull request, with a description of what changed and why.
- Every bug fix comes with a regression test.
- Update the specs (or the OpenSpec change) and the docs when behavior changes.
- Keep functions simple: the cognitive-complexity target is 15 per function for backend code; flag a function that genuinely cannot meet it instead of contorting it.
- New third-party dependencies are pinned to an exact version in `cmake/Dependencies.cmake` and added to `THIRD_PARTY_NOTICES.md` in the same pull request.
