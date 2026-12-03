# Diagnostic codes: plot area

Codes `PLOT-<TOPIC>-<NNN>` emitted by `src/core/src/plot/` (the `plot`
command: the technology `plot` section, the plot parameters, the plotted
region, atomic output files, the PostScript and PNM writers; capability
plot-output; `openspec/changes/m10-plot-route/design.md` D3).
Conventions and the renderings are described in [../codes.md](../codes.md).

The area's table is assembled by `src/core/src/plot/codes.cpp` (owner:
SCAFFOLD) from one fragment per workstream, each owned by that workstream.
The rows are sorted while compiling (`src/core/src/diag/sorted_codes.hpp`):

| Fragment | Topics | Owner |
|---|---|---|
| `src/core/src/plot/tech/codes.inc` | `PLOT-TECH-*` | PLOTTECH |
| `src/core/src/plot/params/codes.inc` | `PLOT-PARAM-*` | PLOTCMD |
| `src/core/src/plot/cmd/codes.inc` | `PLOT-CMD-*` | PLOTCMD |
| `src/core/src/plot/io/codes.inc` | `PLOT-IO-*` | PLOTCMD |
| `src/core/src/plot/ps/codes.inc` | `PLOT-PS-*` | PS |
| `src/core/src/plot/pnm/codes.inc` | `PLOT-PNM-*` | PNM |

The view export (`display/export/`, owner EXPORT) is part of the display
area: its codes are `DISPLAY-EXPORT-*` in [display.md](display.md).

The scaffold (tasks.md 3.1) declared no code; PLOTTECH (tasks 4.1, 4.2)
adds the TECH codes below. Until a workstream landed its
part, the `plot` command and the area-contract functions reported
`CORE-NOTIMPL-010` ([../codes.md](../codes.md)), retired at the M10 exit.

## PLOTTECH

Codes of the technology `plot` section reader (`plot/tech/`; "Technology
plot section structure", "PostScript style lines", "PNM style lines",
"Raster printer and legacy plot devices"). Every message is Magic's text
and never fails the load. Those Magic reports with `TechError` carry the
line and the section (the Magic rendering prints `<file>: line <n>: section
plot:` first); those Magic reports with `TxError` (005, 006) have no
location.

- `PLOT-TECH-001`: `"style" lines must have exactly two arguments` (the
  current style is kept), `Plot style "<name>" doesn't exist.  Ignoring.`
  and `Must declare a plot style before anything else.` (lines are skipped
  until the next `style`).
- `PLOT-TECH-002`: `"ps" lines must have either 9, 5, or 3 arguments.`
- `PLOT-TECH-003`: `2nd field must be an integer`, `3rd field must be an
  integer or "S", "X", or "B".`, and, fixed in both modes (Q-MISC-50 (2);
  Magic keeps an indeterminate value), `"ps" line field "<f>" is not an
  integer` for a pattern or colour line whose index, colour component or
  hexadecimal row does not start with a number.
- `PLOT-TECH-004`: `"map" lines need at least one type`, a bare `map`
  line, fixed in both modes (Q-MISC-50 (1); Magic dereferences a missing
  argument).
- `PLOT-TECH-005`: `Couldn't open colormap file "<file>"`, `Format error in
  colormap file`, `PNM plot: Could not open display style file` and
  `Format error in display style file`. The technology still loads; `plot
  pnm` refuses with Magic's "PNM module initialization had failed" until
  the next load (`PlotTech::init_failed`, Magic's `Init_Error`).
- `PLOT-TECH-006`: `Unknown drawing style "<s>" for PNM plot.` (only when
  no plot dstyle file is loaded, as Magic) and `Unknown magic layer "<t>"
  for PNM plot.` of a three-field `draw` line.

Unknown type names in a `postscript` layer line are reported by the
technology reader's `Unrecognized layer (type) name "<name>"`
(`TECH-LINE-002`, [tech.md](tech.md)) and the line is kept, as Magic's
`DBTechNoisyNameMask`. The `versatec`, `colorversatec`, `gremlin` and
`pixels` blocks report nothing (Q-MISC-51 (a)).

## PLOTCMD

Codes of the `plot` command, the plot parameters, the plotted region and
the atomic output files (`plot/cmd/`, `plot/params/`, `plot/io/`; "Plot
command and plotted region", "Plot parameters", "Plot output safety and
limits"). Usage errors are Magic's `TxError` texts: the command reports
them and fails without raising in a non-strict script, so the Tcl result
stays empty as Magic's.

- `PLOT-CMD-001`: `"<x>" isn't a valid plot option.` (followed by the
  option list, `PLOT-CMD-003`), `Wrong number of arguments:`, `Too many
  arguments:`, `Too few arguments:` and `Wrong arguments:` each followed by
  the option's help line, and `Width should be an integer number of
  pixels`. The option set is Q-MISC-51 (a): `plot versatec` is an unknown
  option in both modes.
- `PLOT-CMD-002`: `The cursor must be over a layout window to plot.`
- `PLOT-CMD-003` (information): the option list, the `plot parameters`
  listing and the writers' console lines, on standard output.
- `PLOT-CMD-004`: `Couldn't write PS file "<file>".` and `Could not open
  file `<file>' for writing` (Magic's texts) when the output file cannot be
  created.
- `PLOT-PARAM-001`: `"<name>" isn't a valid plot parameter.` (unknown or
  ambiguous name; the listing follows). The HP/Versatec parameters and
  `pnmplotRTL` are unknown names (Q-MISC-51 (a)).
- `PLOT-PARAM-002`: Magic's constraint messages (`PS_labelSize must be an
  integer greater than zero.` and the others of `plotMain.c:445-646`);
  `pnmmaxmem must be an integer 1-4194304.` above 4194304 (Q-MISC-49; below 1
  Magic's `pnmmaxmem must be an integer greater than zero.`).
- `PLOT-IO-001`: `cannot write "<file>"` or `cannot replace "<file>":
  <reason>`: the temporary file `.<name>.hefesto-tmp-<tag>-<n>` could not be
  created, written, synced or renamed onto the target (Q-MISC-53, both
  modes). The temporary file is removed and an existing file of the target
  name is unchanged.

## PS

Codes of the PostScript writer (`plot/ps/`; the "PostScript ..."
requirements).

- `PLOT-PS-001`: `Nothing to plot: the plotted area has zero width or
  height.` The plot is refused before the scale is computed and no file is
  created (Q-MISC-48, both modes; Magic divides by zero).
- `PLOT-PS-002` (warning): `PostScript plot style uses undefined colour
  <n>; the style is skipped.` (or `pattern <n>`), once per style and plot
  (Q-MISC-50 (3), both modes; Magic writes a reference that makes the file
  invalid PostScript).

## PNM

Codes of the PNM writer (`plot/pnm/`; "PNM rasterisation and file format",
"Platform mechanism of plot output", the PNM points of "Plot output safety
and limits"). The texts are Magic's (`plot/plotPNM.c`) except the three
limits of Q-MISC-49, which are Hefesto's. The info codes are Magic's
TxPrintf lines (standard output); the `<n>% done` progress lines go through
the writer's progress callback. With an error code nothing is written.

| Code | Messages |
|---|---|
| `PLOT-PNM-001` | `Warning:  No plot section in techfile, using defaults.` (Magic then crashes, MISC-PLOT-11; Hefesto plots with the `default` colours in both settings, Q-MISC-105) |
| `PLOT-PNM-002` | `PNM plot does not fit in pnmmaxmem (<n> KB) with at most 2^15 downsampling; nothing written.` (Hefesto, both settings; Q-MISC-49) |
| `PLOT-PNM-003` | `PNM image would be <x> x <y> pixels; at most 65535 pixels on a side can be plotted.` (Hefesto, both settings; Q-MISC-49) |
| `PLOT-PNM-004` | `PNM module given negative pixel width; cannot plot` |
| `PLOT-PNM-005` | `PNM module initialization had failed; cannot plot` |
| `PLOT-PNM-006` | `Empty region, no plot` |
| `PLOT-PNM-007` | `<k>X downsampling forced by memory size requirements.`, `Current: <n> KB; Required for non-downsampled image: <m> KB` (Magic's formula in 64-bit, Q-MISC-47), `Use "plot parameter pnmmaxmem" to increase allocation.` |
| `PLOT-PNM-008` | `PNM image dimensions: <x> x <y>` |
| `PLOT-PNM-009` | ` *** interrupted ***` (tested per strip, as Magic, and per output row, Q-MISC-107; the temporary file is removed, Q-MISC-53) |
| `PLOT-PNM-010` | `plot pnm: no technology or no cell to plot` (internal: a caller passed no technology or no root cell) |

## EXPORT

The SVG and PNG view export reports `DISPLAY-EXPORT-*` codes
([display.md](display.md)): `DISPLAY-EXPORT-001` for a pixel size that is
not positive (or a side over 16 384), `DISPLAY-EXPORT-002` for an SVG
of more than 2 000 000 elements (Q-MISC-112), `DISPLAY-EXPORT-003` when
zlib fails, `DISPLAY-EXPORT-004` when the window shows no cell or the
session has no display styles (a headless session without display style
files whose technology's style type is not `mos`: for `mos` the bundled
`mos.7bit` set is used, proposed Q-MISC-120). `plot svg` (`plot/cmd/svg_case.cpp`) reports them through `plot`
and writes no file. A file it cannot create is `PLOT-CMD-004`
(`Couldn't write SVG file "<file>".`) with `magic-compat` OFF; with it ON
nothing is reported, as Magic's Cairo surface reports nothing
(Q-MISC-113, resolution: compat). A failed write or rename is `PLOT-IO-001` from the atomic file.

## Table

The table below is generated from the fragments:

```sh
hefesto-cli --diagnostic-codes=plot
```

The unit test `each area's code table matches its document and prefix`
fails when the two disagree.

<!-- BEGIN DIAGNOSTIC CODES (generated by `hefesto-cli --diagnostic-codes=plot`) -->
| Code | Default severity | Meaning |
|---|---|---|
| `PLOT-CMD-001` | error | A `plot` option is unknown or ambiguous, has the wrong number of arguments, or `plot pnm` has a non-integer width (Magic's usage text); nothing is plotted. |
| `PLOT-CMD-002` | error | No layout window to plot: the pointer is over no layout window and there is not exactly one. |
| `PLOT-CMD-003` | info | Console output of the `plot` command: the option list, the parameter listing and the writers' progress lines. |
| `PLOT-CMD-004` | error | The plot output file cannot be created (Magic's "Couldn't write PS file" or "Could not open file" text). |
| `PLOT-IO-001` | error | A plot output file cannot be created, written or renamed onto its target name (Q-MISC-53); the temporary file is removed and an existing file of that name is unchanged. |
| `PLOT-PARAM-001` | error | `plot parameters` names no parameter, or a prefix of more than one; the parameter listing is printed. |
| `PLOT-PARAM-002` | error | A `plot parameters` value violates the parameter's constraint (Magic's message; `pnmmaxmem` 1..4194304, Q-MISC-49); the parameter is unchanged. |
| `PLOT-PNM-001` | warning | `plot pnm` with a technology that has no plot section: the PNM colours are derived from the display styles (Magic's warning). |
| `PLOT-PNM-002` | error | The PNM plot does not fit in `pnmmaxmem` even with the largest downsampling, 2^15, or `pnmdownsample` asks for more (Q-MISC-49); nothing is written. |
| `PLOT-PNM-003` | error | The PNM image would have more than 65 535 pixels on a side (Q-MISC-49); nothing is written. |
| `PLOT-PNM-004` | error | `plot pnm` was given a pixel width of zero or less; nothing is written. |
| `PLOT-PNM-005` | error | A PNM colour map or display-style file of the technology plot section failed to load; `plot pnm` refuses until the next technology load. |
| `PLOT-PNM-006` | info | The plotted area holds no plotted paint ("Empty region, no plot"); nothing is written. |
| `PLOT-PNM-007` | info | The PNM plot needs more than `pnmmaxmem`: the downsampling is increased (three explanatory lines). |
| `PLOT-PNM-008` | info | The size of the PNM image being written ("PNM image dimensions: <x> x <y>"). |
| `PLOT-PNM-009` | info | The PNM plot was interrupted (" *** interrupted ***"); the partial file is discarded. |
| `PLOT-PNM-010` | error | Internal: the PNM writer was called without the technology of the plotted layout; nothing is written. |
| `PLOT-PS-001` | error | Nothing to plot: the plotted area has zero width or height (Q-MISC-48); no PostScript file is written. |
| `PLOT-PS-002` | warning | A PostScript plot style names a colour or pattern the technology does not define (Q-MISC-50); the style is skipped for this plot. |
| `PLOT-TECH-001` | warning | A `style` line of the technology plot section has the wrong number of fields or names an unknown plot style, or a line comes before any `style`; after the last two, the lines up to the next `style` are skipped. |
| `PLOT-TECH-002` | warning | A `postscript` line of the technology plot section has neither 9, 5 nor 3 fields; the line is ignored. |
| `PLOT-TECH-003` | warning | A numeric field of a `postscript` line of the technology plot section is not a number (Q-MISC-50); the line is ignored. |
| `PLOT-TECH-004` | warning | A `map` line of the technology plot section names no type (Q-MISC-50); the line is ignored. |
| `PLOT-TECH-005` | warning | A PNM colour map or display-style file of the technology plot section cannot be opened or has a format error; `plot pnm` refuses until the next technology load. |
| `PLOT-TECH-006` | warning | A `draw` line of the technology plot section names an unknown layer or display style; the line is ignored. |
<!-- END DIAGNOSTIC CODES -->
