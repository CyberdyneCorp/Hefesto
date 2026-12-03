# Plotting and maze routing (M10)

This page is for contributors to the M10 plotting and routing code: `plot`,
the view export, `iroute`, the maze engine and `mazeroute`. The plan is
`openspec/changes/m10-plot-route` (design D3 for ownership, D19 for the golden
cases, D20 for fuzzing). Behaviour is defined by the capabilities
`plot-output`, `router-maze`, `router-maze-iroute`, `hefesto-rendering`
("View export to SVG and PNG"), `hefesto-performance` ("Plot and maze-route
throughput") and `scripting-auxiliary-tools` ("Netlist maze-routing script").
Decisions are in `docs/decisions/m10-plot-route-decision-table.md`.

## Areas, owners and tests

Sources are under `src/core/src` and headers under
`src/core/include/hefesto`. The owners are the workstreams of design D3. Each
test directory builds one executable (`hefesto_<area>_<sub>_tests`, see
"Unit tests and traceability" in [README.md](README.md)), so a new
`*_test.cpp` needs no CMake edit.

| Area | Path | Owner | Tests | Diagnostic codes |
|---|---|---|---|---|
| `plot` section reader, plot styles | `plot/tech/` | PLOTTECH | `tests/unit/plot/tech/` | `PLOT-TECH-*` |
| Plot parameters | `plot/params/` | PLOTCMD | `tests/unit/plot/params/` | `PLOT-PARAM-*` |
| `plot` command, plotted region | `plot/cmd/` | PLOTCMD (the `svg` case: EXPORT) | `tests/unit/plot/cmd/` | `PLOT-CMD-*` |
| Atomic output files | `plot/io/` | PLOTCMD | `tests/unit/plot/io/` | `PLOT-IO-*` |
| PostScript writer, embedded prologue | `plot/ps/`, `assets/plot/magicps.pro` | PS | `tests/unit/plot/ps/` | `PLOT-PS-*` |
| PNM rasteriser, Lanczos table, colour files | `plot/pnm/`, `assets/plot/mos.7bit.*` | PNM | `tests/unit/plot/pnm/` | `PLOT-PNM-*` |
| View export to SVG and PNG | `display/export/` | EXPORT | `tests/unit/display/export/` (`hefesto_display_export_tests`; `check_svg.py` checks every SVG it writes) | `DISPLAY-EXPORT-*` |
| `mzrouter` section, styles, DRC derivation, derived `irouter` style | `route/tech/` | MZTECH | `tests/unit/route/tech/` | `ROUTE-TECH-*` |
| Maze engine | `route/maze/` | MZ | `tests/unit/route/maze/` | `ROUTE-MZ-*` |
| `iroute` command and parameters | `route/iroute/` | IROUTE | `tests/unit/route/iroute/` | `ROUTE-IROUTE-*` |
| `*iroute`, `*mzroute` | `route/diag/` | IROUTE | `tests/unit/route/diag/` | `ROUTE-DIAG-*` |
| `mazeroute` | `tools/mazeroute.cpp` | MAZETOOL | `tests/unit/tools/mazeroute_test.cpp` | `TOOLS-*` |
| Export dialog, maze helper panel (desktop) | `src/shell/desktop/src/{plot_export,maze_helper}_*` | SHELL | `tests/unit/shell/` (view models) | — |
| Plot and route benchmarks | `bench/plot/`, `bench/route/` | PERF | `perf.yml` jobs `plot-bench`, `route-bench` | — |

The codes are documented in [plot.md](../diagnostics/codes/plot.md),
[route.md](../diagnostics/codes/route.md),
[display.md](../diagnostics/codes/display.md) and
[tools.md](../diagnostics/codes/tools.md). Each subdirectory keeps its own
`codes.inc` and `sources.cmake`; add files there, not in the area's
`sources.cmake`.

Rules that apply to every area here:

- Tests carry `[cap:<capability>][req:<exact requirement heading>]`. Every
  compat row has one branch point (design D5) and one test per `magic-compat`
  setting, named "… with magic-compat on" and "… with magic-compat off".
- The plot, route and export sources are compiled with `-ffp-contract=off`
  (PUBLIC on `hefesto_core`, Q-MISC-54). The export rasteriser uses integer
  arithmetic only, and no `std::unordered_*` iteration may decide an output,
  because every golden case must match on Linux x86_64, Linux aarch64 and
  macOS arm64.
- Ported Magic logic is listed in `THIRD_PARTY_NOTICES.md` ("In M10" table of
  the Magic section); add a row when you port more.

## Golden cases

`tools/golden/authoring/m10_cases.py` writes MISC-PLOT-01..20
(`tests/golden/MISC/`, on `tools/golden/authoring/plottest.tech`) and
`legacy_cases.py` writes LEG-MZ-01..33 (`tests/golden/LEGACY/`). The plot
files are compared by `tools/golden/compare/{ps_text,pnm_image,svg_shape}.py`.
`m10_cases.py --plot-deviations` and `legacy_cases.py --deviations` regenerate
their blocks of `tests/golden/deviations.toml`; `m10_cases.py --plot-dispatch`
prints the capture command. Capture only in CI (`golden-capture.yml`), never
by running Magic locally, and never edit `expected/` by hand.

### The `magic-cairo` capture variant

Magic's `plot svg` exists only in a Cairo build, which the main capture image
does not have. The `magic-cairo` variant (design D19, Q-MISC-52 (a)) builds the
same Magic commit and configure line again with `--with-cairo`, and runs
Magic's Tk wrapper as `magic -d XR -noconsole` under `xvfb-run`.

- Built by `tools/golden/container/Containerfile` with
  `--build-arg WITH_CAIRO=1` (`pins.toml` `[image_variants.magic-cairo]`). The
  build fails if `-DCAIRO` or `-DHAVE_LIBCAIRO` did not reach `defs.mak` or the
  smoke run (`container/magic_cairo_smoke.tcl`) writes no SVG.
- Used by the cases whose `case.toml` sets `[reference] image = "magic-cairo"`:
  MISC-PLOT-12 (`plot svg`, compared on file name and numeric size at
  512 × 484) and MISC-PLOT-13 (`plot help`, which lists `svg` only in a Cairo
  build).
- `golden-capture.yml` builds the variant only when a selected manifest asks
  for it, and passes it to `capture.py --cairo-image`
  (`$HEFESTO_GOLDEN_CAIRO_IMAGE`). Without that image, `capture.py` skips those
  cases with a note. Replay never needs it.

To recapture the two cases:

```sh
gh workflow run golden-capture.yml --ref <branch> -f mode=both \
  -f cases="tests/golden/MISC/cases/MISC-PLOT-12 tests/golden/MISC/cases/MISC-PLOT-13"
```

To build the image by hand (CI does this for you):

```sh
docker build -f tools/golden/container/Containerfile --build-arg WITH_CAIRO=1 \
  -t hefesto-golden-cairo:local tools/golden
```

Cairo is never part of Hefesto (design D2).

### `plot-validate`

`golden-capture.yml` mode `plot-validate` renders every captured and replayed
PostScript file with Ghostscript and every SVG with resvg. These are CI-only
tools, pinned in `tools/golden/pins.toml` `[ci_tools]`. See
[plot-assets.md](plot-assets.md#validating-plot-files-plot-validate).

## Fuzz targets

Design D20 adds five libFuzzer targets in `tests/fuzz/`, each with a
hand-written seed corpus in `tests/fuzz/corpus/<target>/`:

| Target | What it reads | Seeds | Owner |
|---|---|---|---|
| `fuzz_plot_section` | the body of a technology `plot` section, read against `tests/data/wiring/wire.tech` | `postscript.txt`, `pnm.txt`, `errors.txt` | PLOTTECH |
| `fuzz_pnm_cmap_dstyle` | colour-map and display-style files of the PNM `color` and `dstyle` lines. The first byte picks the file kind and the style limit. | `cmap.txt`, `dstyle.txt`, `bad.txt` | PLOTTECH |
| `fuzz_mzrouter_section` | the body of an `mzrouter` section, read and derived in both `magic-compat` settings. Every route-type reference must stay in range (Q-LEGACY-31, -39). | `irouter.txt`, `penalty.txt`, `errors.txt` | MZTECH |
| `fuzz_iroute_commands` | `iroute`, `*iroute`, `*mzroute`, `box`, `select` and `undo` lines on a small cell. The first byte sets the mode, the selection and the box. Numbers and the bloom limit are bounded, so no search runs long. | `options.txt`, `compat_off.txt`, `diag.txt`, `leg_mz_10.txt` | IROUTE |
| `fuzz_maze_route` | an `mzrouter` section, then `%%`, then `paint`, `start`, `dest` and `param` lines, routed in both settings with a small bloom limit and search memory. The result must be consistent. | `walled.txt`, `zero_length.txt`, `fence_hint_rotate.txt`, `degenerate_params.txt`, `overflow_costs.txt`, `no_style.txt` | MZ |

Build and run one (LLVM Clang on Linux; Apple Clang has no libFuzzer):

```sh
cmake --preset linux-fuzz
cmake --build --preset linux-fuzz --target fuzz_maze_route
mkdir -p /tmp/corpus && cp tests/fuzz/corpus/fuzz_maze_route/* /tmp/corpus/
build/linux-fuzz/tests/fuzz/fuzz_maze_route /tmp/corpus -max_total_time=600 -timeout=10 -rss_limit_mb=2048
```

Every preset also builds each target with the replay driver, and
`ctest -R fuzz-seeds.fuzz_maze_route` runs its seeds once, on every platform.
`ci.yml` runs each target for 60 s on a pull request.
`.github/workflows/fuzz-nightly.yml` runs every target for 10 minutes. Dispatch
it on a branch with `gh workflow run fuzz-nightly.yml --ref <branch> -f
seconds=600`. Crashes and grown corpora are uploaded as artifacts; replay a
crash with `<target> <artifact file>`. Fix it with a regression test that
replays the input, and add a reduced seed if it reaches new code.

## The Lanczos table

The PNM antialiasing reads Magic's Lanczos kernel. Magic fills the table at
start-up from the C library's `sin` (`plot/plotPNM.c` `lanczos_kernel`).
Hefesto never calls the platform's `sin` for it, because the result would
depend on the platform. It uses a committed table of 1025 hexadecimal float
literals, `src/core/src/plot/pnm/lanczos_table.inc` (Q-MISC-54).

- Generator: `tools/golden/gen_lanczos_table.py`. It compiles Magic's formula
  in C at `-O0 -fno-builtin` and writes the values with the generator, C
  library and compiler versions in the file's header.
- It must run in the golden capture image, so the values are those of the
  glibc the Magic captures ran with. Dispatch:

  ```sh
  gh workflow run golden-capture.yml --ref <branch> -f mode=verify \
    -f cases="tests/golden/MISC/cases/MISC-PLOT-01" -f lanczos-table=true
  ```

  Download the `lanczos-table` artifact, replace `lanczos_table.inc` with it,
  and review the diff (only the header should change unless the image's glibc
  changed).
- `tests/unit/plot/pnm/pnm_test.cpp` ("the committed Lanczos table against
  this platform's sin") reports how far this platform's `sin` is from the
  table. It does not fail on a difference. The PNM golden cases are the check
  that matters.

Regenerate the table only when the capture image's C library changes.
