# Diagnostic codes: tapeout area

Codes `TAPEOUT-<SUB>-<NNN>` emitted by `src/core/src/tapeout/` (M13: fill and
density, seal ring, the sign-off checklist and shuttle export packages).
Conventions and the renderings are described in [../codes.md](../codes.md).

The area is shared by four parallel changes under the protocol of
`openspec/changes/m13-tapeout-shuttle/design.md` D3. Its table is assembled by
`src/core/src/tapeout/codes.cpp` from one fragment per change, each compiled
in only once it exists. The rows are sorted while compiling
(`src/core/src/diag/sorted_codes.hpp`):

| Fragment | Codes | Owner |
|---|---|---|
| `src/core/src/tapeout/fill/codes.inc` | `TAPEOUT-FILLGEN-*`, `TAPEOUT-DENSITY-*` | `m13-tapeout-fill` |
| `src/core/src/tapeout/sealring/codes.inc` | `TAPEOUT-SEALRING-*` | `m13-tapeout-sealring` |
| `src/core/src/tapeout/signoff/codes.inc` | `TAPEOUT-SIGNOFF-*` | `m13-tapeout-signoff` |
| `src/core/src/tapeout/shuttle/codes.inc` | `TAPEOUT-SHUTTLE-*` | `m13-tapeout-shuttle` |

Each change edits only its own section below. Until a workstream lands its
part, a command or function the four changes declared reports the shared
core code `CORE-NOTIMPL-011` ([../codes.md](../codes.md)), retired at the M13
exit.

## FILL

Codes of fill generation and density checks (`tapeout/fill/`; capability
tapeout-fill-and-density; change `m13-tapeout-fill`, design D19). Fill codes
are `TAPEOUT-FILLGEN-NNN` and density codes `TAPEOUT-DENSITY-NNN` (three
digits); they are distinct from the golden case ids `TAPEOUT-FILL-NN` and
`TAPEOUT-FILL-DEN-NN` (two digits). All rows live in
`tapeout/fill/codes.inc` (owner SCAFFOLD; each workstream adds its rows
there).

### FILLGEN

- `TAPEOUT-FILLGEN-001`: no fill recipe for the project's PDK, or `-recipe`
  names an id that no recipe file defines.
- `TAPEOUT-FILLGEN-002`: a recipe file is invalid: not JSON, a wrong
  `schema`, an unknown field, a missing required field, a value of the
  wrong type or out of range (sizes 1 µm to 100 mm, halo at most half the
  tile). The text names the file, the JSON path (`/recipes/0/tile_sise`)
  and the problem; the whole file is rejected and contributes nothing, and
  lookup continues with the next file (Requirement: Fill recipe and
  rule-set data).
- `TAPEOUT-FILLGEN-003`: a fill input limit was reached (Requirement: Fill
  and density input limits, Q-TAPEOUT-46): the data file size (1 MiB), its
  nesting depth (64), recipes per file (256), fill layers per recipe (64),
  sky130 fill tiles per run (65,536), fill shapes per run
  (`tapeout.fill.max-shapes`), `HEFESTO_NOFILL` entries (65,536) or a
  property value (1 MiB). The text names the limit and the value; nothing
  is written and the previous fill is unchanged.
- `TAPEOUT-FILLGEN-004` (warning): the layout's extent does not start at the
  origin and the sky130 recipe uses the reference clamp, which compares an
  absolute coordinate with a width (Q-TAPEOUT-4); use recipe
  `sky130-fill-extent` for the clamp to the extent.
- `TAPEOUT-FILLGEN-005` (warning): `.mag` input contains abstract views of
  vendor GDS; implant and thick-oxide layers may be missing from the fill
  obstructions.
- `TAPEOUT-FILLGEN-006`: fill generation was cancelled; the previous fill is
  unchanged.
- `TAPEOUT-FILLGEN-007` (warning): a density window stays below the rule
  minimum after fill (blockages or drawn geometry leave no legal site).
- `TAPEOUT-FILLGEN-008` (info): the fill is stale: the drawn geometry or the
  recipe changed since fill was generated (Requirement: Fill staleness).
- `TAPEOUT-FILLGEN-009`: a fill output file could not be written.
- `TAPEOUT-FILLGEN-010` (warning): gf180mcu `difffill` or `polyfill` is
  enabled; their obstructions are reproduced as the reference writes them
  and the DRC step flags the result (Q-TAPEOUT-6).

### DENSITY

- `TAPEOUT-DENSITY-001`: the layout is smaller than the stepped check's
  window; the text is the reference's `Layout is < 700um x 700um;  cannot
  run density checks.`
- `TAPEOUT-DENSITY-002`: a rule-set file is invalid (as
  `TAPEOUT-FILLGEN-002`, for a path under `/rule_sets`).
- `TAPEOUT-DENSITY-003` (info): no boundary layer was found; global density
  and the windows use the top cell's `FIXED_BBOX` or its bounding box, as
  the report states.
- `TAPEOUT-DENSITY-004` (warning): both IHP boundary layers exist and their
  areas differ; `prBoundary` is used.
- `TAPEOUT-DENSITY-005`: a density rule is violated.
- `TAPEOUT-DENSITY-006` (warning): the unmerged area changes the verdict of a
  global rule; the merged value is authoritative (Q-TAPEOUT-10).
- `TAPEOUT-DENSITY-007`: a density input limit was reached: rules per file
  (1,024) or windows per rule (4,194,304). The rule stops before any window
  is measured; the other rules still run.
- `TAPEOUT-DENSITY-008` (info): the result of a KLayout-defined rule is
  native, not sign-off (Q-TAPEOUT-51).
- `TAPEOUT-DENSITY-009`: the density check was cancelled; no result or
  report is produced.

## SEALRING

Codes of seal-ring generation (`tapeout/sealring/`; change
`m13-tapeout-sealring`). None yet.

## SIGNOFF

Codes of the sign-off checklist (`tapeout/signoff/`; change
`m13-tapeout-signoff`). None yet.

## SHUTTLE

Codes of shuttle export packages (`tapeout/shuttle/`; change
`m13-tapeout-shuttle`). None yet.

## Table

The table below is generated from the fragments:

```sh
hefesto-cli --diagnostic-codes=tapeout
```

The unit test `each area's code table matches its document and prefix`
fails when the two disagree.

<!-- BEGIN DIAGNOSTIC CODES (generated by `hefesto-cli --diagnostic-codes=tapeout`) -->
| Code | Default severity | Meaning |
|---|---|---|
| `TAPEOUT-DENSITY-001` | error | The layout is smaller than the stepped density window (the reference's too-small text). |
| `TAPEOUT-DENSITY-002` | error | Invalid density rule-set file (JSON, schema, unknown or missing field, type or range); the whole file is rejected. |
| `TAPEOUT-DENSITY-003` | info | No density boundary layer; the top cell's FIXED_BBOX or bounding box is used. |
| `TAPEOUT-DENSITY-004` | warning | The IHP prBoundary and EdgeSeal boundary areas differ; prBoundary is used. |
| `TAPEOUT-DENSITY-005` | error | A density rule is violated. |
| `TAPEOUT-DENSITY-006` | warning | The unmerged area changes the verdict of a global density rule; the merged value is authoritative. |
| `TAPEOUT-DENSITY-007` | error | A density input limit was reached; the rule stops before any window is measured. |
| `TAPEOUT-DENSITY-008` | info | The result of a KLayout-defined density rule is native, not sign-off. |
| `TAPEOUT-DENSITY-009` | error | The density check was cancelled; nothing was reported. |
| `TAPEOUT-FILLGEN-001` | error | No fill recipe for the project's PDK, or the recipe id is unknown. |
| `TAPEOUT-FILLGEN-002` | error | Invalid fill recipe file (JSON, schema, unknown or missing field, type or range); the whole file is rejected. |
| `TAPEOUT-FILLGEN-003` | error | A fill input limit was reached; nothing was written and the previous fill is unchanged. |
| `TAPEOUT-FILLGEN-004` | warning | The layout's origin is not at zero and the sky130 recipe uses the reference tile clamp. |
| `TAPEOUT-FILLGEN-005` | warning | The .mag input contains vendor abstract views; implant and thick-oxide layers may be missing. |
| `TAPEOUT-FILLGEN-006` | error | Fill generation was cancelled; the previous fill is unchanged. |
| `TAPEOUT-FILLGEN-007` | warning | A density window stays below the rule minimum after fill. |
| `TAPEOUT-FILLGEN-008` | info | The fill is stale: the drawn geometry or the recipe changed since fill was generated. |
| `TAPEOUT-FILLGEN-009` | error | A fill output file could not be written. |
| `TAPEOUT-FILLGEN-010` | warning | gf180mcu diffusion or poly fill is enabled; its obstructions follow the reference and DRC flags the result. |
<!-- END DIAGNOSTIC CODES -->
