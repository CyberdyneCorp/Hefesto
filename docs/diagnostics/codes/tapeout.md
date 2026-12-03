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

Codes of seal ring generation (`tapeout/sealring/`; capability
tapeout-seal-ring; `openspec/changes/m13-tapeout-sealring/design.md` D9).
The `sealring` command is Hefesto-native: every error is a coded
diagnostic and a Tcl `TCL_ERROR`, the same in both `magic-compat` modes,
and nothing is written when a command fails. Sizes are printed in µm as
typed (or as snapped to the grid). The texts:

- `TAPEOUT-SEALRING-001`: `Usage: sealring recipes | generate <recipe>
  <width> [<height>] [-outer] [-separation <um>] [-dir <path>] [-force]
  [-exact] [-magic] | wrap [<recipe>] [-force] | find [<cell>]` (a missing
  or unknown subcommand, or a wrong number of arguments), `sealring
  generate: unknown option "<option>"`, `sealring generate: option
  "<option>" needs a value`, and `sealring generate: option "<option>" does
  not apply to recipe <recipe>`.
- `TAPEOUT-SEALRING-002`: `unknown seal ring recipe "<name>" for
  technology "<tech>"; recipes: <names, or (none)>`.
- `TAPEOUT-SEALRING-003`: `invalid size "<text>": not a finite decimal
  number` (also for `inf`, `nan` and exponent forms such as `1e3`),
  `invalid size "<text>": more than 6 fractional digits`, `invalid size
  "<text>": more than 32 characters`, `invalid size "<text>": must be
  positive`, and the minimum: `<recipe> seal ring: chip width <w> µm is too
  small; the minimum chip width is 38 µm` (sky130; `height` for the height;
  with `-outer`, `outer width <w> µm is too small; the minimum outer width
  is 50 µm`), `<recipe> seal ring: padframe width <w> µm is too small; the
  minimum padframe width is <m> µm` (ihp-sg13g2: `iwidth − 7000 > 0` and two
  corner spans), `<recipe> seal ring: <w> µm is too small for the ring`
  (gf180mcu, `-outer` at most twice the ring width).
- `TAPEOUT-SEALRING-004` (warning): `-exact size <w> x <h> µm: dwidth <d>
  != 2*swidth <s>: the mirrored seal ring quadrants are misaligned by 5 nm
  (as the reference generator's)`, with `dheight`/`sheight` when the height
  disagrees (Q-TAPEOUT-12). Generation continues.
- `TAPEOUT-SEALRING-010`: `seal ring template missing: <path>`, or
  `seal ring templates not found: the technology <tech> was not loaded
  from a PDK's libs.tech/magic folder` (Q-TAPEOUT-35).
- `TAPEOUT-SEALRING-011`: `the IHP seal ring scripts of this PDK version
  differ from the checked ones and PDK scripts cannot run here` (round 2,
  Q-TAPEOUT-36).
- `TAPEOUT-SEALRING-020`: `<path> already exists; use -force to replace
  it` (Q-TAPEOUT-39).
- `TAPEOUT-SEALRING-021`: `cell <top>_sealed already exists; use -force
  to replace it` (round 2).
- `TAPEOUT-SEALRING-030`: `the <program> program supplies its own seal
  ring; none is generated`.
- `TAPEOUT-SEALRING-040`: `die side <s> µm exceeds the 50 000 µm limit`,
  `separation <e> µm is outside 0..1000 µm`, `<path> is larger than the 4
  MiB limit` and `the files read for one ring exceed the 64 MiB limit`
  (Q-TAPEOUT-41). A size with more than 9 integer digits is over the
  limits as typed: `die side <text> µm exceeds the 50 000 µm limit` for a
  width or height, `separation <text> µm is outside 0..1000 µm` for
  `-separation`.
- `TAPEOUT-SEALRING-050`: `cannot write <path>: <reason>`, and `seal ring
  GDS generation failed: <code>: <text>` when the private generation
  session fails (its `sky130seal_ring.tech` load or a `generate_gds.tcl`
  step; the inner code and text are kept).

An interrupted generation (Ctrl-C, the Interrupt card or the progress
card's Cancel) writes nothing and fails with the session's
`UI-INTERRUPT-001` (`[Interrupted]`).

## SIGNOFF

Codes `TAPEOUT-SIGNOFF-NNN` of the sign-off checklist (capability
`tapeout-signoff-checklist`; `openspec/changes/m13-tapeout-signoff/design.md`
D3). `src/core/src/tapeout/signoff/codes.inc` assembles one fragment per
subdirectory, in fixed ranges so that workstreams never collide. Each
workstream adds its rows to its own subsection below.

| Range | Workstream | Fragment(s) |
|---|---|---|
| 001–099 | MODEL | `signoff/model/codes.inc` (model/, profile/, run/) |
| 100–199 | STRUCT | `signoff/structure/codes.inc` |
| 200–249 | LAYERS | `signoff/xml/codes.inc`, `signoff/layers/codes.inc` |
| 250–299 | ENGINE | `signoff/session/codes.inc`, `signoff/drc/codes.inc`, `signoff/antenna/codes.inc` |
| 300–399 | KLAYOUT | `signoff/klayout/codes.inc` |
| 400–449 | PROVIDERS | `signoff/providers/codes.inc` |
| 450–499 | PINS | `signoff/pins/codes.inc` |
| 500–549 | WAIVE | `signoff/waivers/codes.inc` |
| 550–599 | REPORT | `signoff/report/codes.inc` |
| 600–649 | CMD | `signoff/cmd/codes.inc` |
| 650–699 | VIEW | `signoff/view/codes.inc` |

Every requirement of the capability is `native`: the codes and texts are
the same in both `magic-compat` modes.

### MODEL

The run model, checklist profiles, run key, freshness and orchestration
(`model/`, `profile/`, `run/`; Q-TAPEOUT-53, -54, -57, -61, -63, -65).

| Code | When |
|---|---|
| `TAPEOUT-SIGNOFF-001` | `-profile` names no generic profile, program profile or readable profile file. |
| `TAPEOUT-SIGNOFF-002` | A profile file is over 4 MiB (checked before parsing; exactly 4 MiB is read). |
| `TAPEOUT-SIGNOFF-003` | A profile file is not JSON, or nests deeper than 64 levels (checked before parsing). |
| `TAPEOUT-SIGNOFF-004` | Schema error: names the JSON path, e.g. `checks[2].severity: expected "blocking" or "warning"`, or `slots[0]: a slot without a generator needs width_um and height_um above 0`. |
| `TAPEOUT-SIGNOFF-005` | `variables` of a deck item sets `input`, `report` or `topcell`: `check klayout:drc sets reserved -rd variable input`. |
| `TAPEOUT-SIGNOFF-006` | An `-rd` name outside `[A-Za-z_][A-Za-z0-9_]*`, or a value with NUL, CR or LF. |
| `TAPEOUT-SIGNOFF-007` | A check id appears twice, a `klayout:` item has no `deck`, or a check id is neither a default item nor `klayout:<name>` and sets no `external` or `program_name` (Q-TAPEOUT-94): `checks[0].id: unknown check id "top_cell": ...`. |
| `TAPEOUT-SIGNOFF-010` | Item message `not run: <id> failed` after a blocking failure of `top-cell`, `top-name` or `units-origin`. |
| `TAPEOUT-SIGNOFF-011` | Item message of every item left when the run was cancelled; the run is `incomplete`. |
| `TAPEOUT-SIGNOFF-012` | Item message `not available in this build` when no evaluator or provider is registered for the item. |
| `TAPEOUT-SIGNOFF-013` | The input file cannot be read to compute its SHA-256; no run folder is created. |
| `TAPEOUT-SIGNOFF-014` | A `.gds.gz` input's decompressed stream is corrupt or over the gzip limits; no run folder is created. |

### STRUCT

The structural pass over GDS records and decoded OASIS elements (`structure/`).

| Code | When |
|---|---|
| `TAPEOUT-SIGNOFF-100` | The GDS stream is malformed: an element outside a structure, a structure inside another, an element without ENDEL, an AREF without COLROW or three points, or no ENDLIB. Names the byte offset; the top-cell item fails with it. |
| `TAPEOUT-SIGNOFF-101` | More than 1 000 000 structures (Q-TAPEOUT-63); exactly 1 000 000 is read. A name only a reference introduces (an undefined structure, an unresolved OASIS reference number `#<n>`) counts too (Q-TAPEOUT-95). |
| `TAPEOUT-SIGNOFF-102` | A structure or reference name longer than 65 535 bytes (Q-TAPEOUT-63); a GDS string record holds at most 65 531, so only OASIS reaches it. |
| `TAPEOUT-SIGNOFF-103` | Item message `<n> more offenders not listed (<k> listed)`: past 100 000 offenders per item the rest are counted (`unlisted_markers`). Any other item message past 100 000 (undefined structures, cycles, cell-name errors and warnings) is counted in `<n> more messages not listed (<k> listed)` (Q-TAPEOUT-95). |
| `TAPEOUT-SIGNOFF-104` | The OASIS input cannot be decoded (either pass); the decoder's code and text follow. |
| `TAPEOUT-SIGNOFF-105` | The OASIS input repeats elements over more than 1 000 000 000 list-repetition instances in one pass, each reuse of the modal repetition counted (Q-TAPEOUT-95); the top-cell item fails with it. |
| `TAPEOUT-SIGNOFF-106` | Top-cell item note `Reference cycle <parent> -> <child>`: the closing reference is left out of the bounding boxes. |
| `TAPEOUT-SIGNOFF-107` | Top-cell item note `Structure <name> is referenced but not defined`. |
| `TAPEOUT-SIGNOFF-108` | The reason of a `not-applicable` structural item, e.g. `The profile has no top-cell rule`. |
| `TAPEOUT-SIGNOFF-109` | Top-name item `not run: top-cell failed` (the input has no single top cell). |
| `TAPEOUT-SIGNOFF-110` | `No top-level structure found` or `Found <n> top-level structures: <names>` (at most 100 000 names, then `and <m> more`). |
| `TAPEOUT-SIGNOFF-111` | `expected <name or pattern>, got <top>`. |
| `TAPEOUT-SIGNOFF-112` | `expected <file stem>, got <top>` (the profile requires the top to equal the file stem). |
| `TAPEOUT-SIGNOFF-113` | `Database unit is <u> user units (<m> m), expected 0.001 user units (1e-09 m)`, or `The input has no UNITS record`. |
| `TAPEOUT-SIGNOFF-114` | `Top cell lower-left corner is at (<x>, <y>), expected (0.000, 0.000)`, or `The top cell is empty`. |
| `TAPEOUT-SIGNOFF-115` | `Shapes outside project area` (an edge of the top box past the die area, in integer nm). |
| `TAPEOUT-SIGNOFF-116` | `Boundary layer doesn't cover project area` (the top box inside the die area but not equal). |
| `TAPEOUT-SIGNOFF-117` | `No rectangle on <boundary layer> in <top> equals the project area`. |
| `TAPEOUT-SIGNOFF-118` | The selected slot is not one the profile defines (or several slots and none selected). |
| `TAPEOUT-SIGNOFF-120` | `Cell name <name> contains invalid character '<c>'` (`#` or `/`). |
| `TAPEOUT-SIGNOFF-121` | `Cell name <name> is longer than 32 characters` (profile `cell_names.max_length`). |
| `TAPEOUT-SIGNOFF-122` | `Cell name <name> is defined <n> times`. |
| `TAPEOUT-SIGNOFF-123` | Warning `Cell names <a> and <b> differ only in case and have different content` (content hashes differ). |
| `TAPEOUT-SIGNOFF-124` | Warning `<name> does not start with <prefix>; rename it to <prefix><name>` (PDK library cells exempt). |
| `TAPEOUT-SIGNOFF-130` | `Zero-area BOUNDARY` or `Zero-area BOX in <cell> on <l>/<d> at (<x>, <y>)`. |
| `TAPEOUT-SIGNOFF-131` | `Zero-length PATH in <cell> on <l>/<d> at (<x>, <y>)`. |
| `TAPEOUT-SIGNOFF-132` | `Off-grid vertex in <cell> on <l>/<d> at (<x>, <y>) (grid <g> nm)`. |
| `TAPEOUT-SIGNOFF-133` | Off-grid item `not run: no manufacturing grid for PDK family <family>`. |
| `TAPEOUT-SIGNOFF-140` | `The program requires fill, but neither <top>_fill_pattern nor <top>_fill is placed in <top>`. |
| `TAPEOUT-SIGNOFF-141` | Warning `Fill freshness is unknown: no fill provider in this build`. |
| `TAPEOUT-SIGNOFF-142` | `The program requires a seal ring, but none was found in <top>`. |
| `TAPEOUT-SIGNOFF-143` | Note naming the fill cell or the seal ring cell or marker-layer holder that was found. |

### LAYERS

The XML reader, `.lyp`, the layer item and the export-dependent findings (`xml/`, `layers/`).

| Code | When |
|---|---|

### ENGINE

The sign-off session, the Magic DRC item and the antenna item (`session/`, `drc/`, `antenna/`).

| Code | When |
|---|---|

### KLAYOUT

KLayout deck invocation, `.lyrdb` import, sidecars and attached reports (`klayout/`).

| Code | When |
|---|---|

### PROVIDERS

Provider fallbacks and the LVS adapter (`providers/`).

| Code | When |
|---|---|

### PINS

Pin and power-pin items (`pins/`).

| Code | When |
|---|---|

### WAIVE

The waiver store (`waivers/`).

| Code | When |
|---|---|

### REPORT

Run folders, `latest.json` and the three report files (`report/`; Q-TAPEOUT-55, -63, -66).

| Code | When |
|---|---|
| `TAPEOUT-SIGNOFF-550` | Creating the run folder, writing `<name>.tmp` or renaming it onto the report name failed; the temporary file is removed. |
| `TAPEOUT-SIGNOFF-551` | A run id is empty, over 64 characters or has a character outside `[0-9A-Za-z-]`. |
| `TAPEOUT-SIGNOFF-552` | `results.json` or `latest.json` read back is over 256 MiB (exactly 256 MiB is read). |
| `TAPEOUT-SIGNOFF-553` | `results.json` read back is not JSON, has `schema` other than 1, a field of the wrong type, an integer outside its field's range (a negative size, a profile version past 2^32 - 1, a layer outside int32) or a `duration_ms` outside 0 to 9.2e12. |
| `TAPEOUT-SIGNOFF-554` | `latest.json` is not JSON, has `schema` other than 1, or names an invalid run id. |
| `TAPEOUT-SIGNOFF-555` | The run id and its clash suffixes `-2` to `-999` are all taken. |

### CMD

The `signoff` command and `hefesto-cli --signoff` (`cmd/`).

| Code | When |
|---|---|

### VIEW

The Sign-off panel view model (`view/`).

| Code | When |
|---|---|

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
| `TAPEOUT-SEALRING-001` | error | `sealring` usage error: an unknown subcommand or option, an option that does not apply to the recipe, or a missing or extra argument; nothing is written. |
| `TAPEOUT-SEALRING-002` | error | Unknown seal ring recipe for the loaded technology, or the technology has no seal ring recipe; nothing is written. |
| `TAPEOUT-SEALRING-003` | error | A seal ring size is not a positive finite decimal with at most 6 fractional digits and 32 characters, or is below the recipe's minimum (stated); nothing is written. |
| `TAPEOUT-SEALRING-004` | warning | With `-exact`, the sky130 half and full sizes disagree (dwidth != 2*swidth or dheight != 2*sheight): the mirrored quadrants are misaligned by 5 nm, as the reference generator's (Q-TAPEOUT-12). |
| `TAPEOUT-SEALRING-010` | error | A seal ring template or technology file of the pinned PDK is missing (named); nothing is written (Q-TAPEOUT-35). |
| `TAPEOUT-SEALRING-011` | error | The IHP seal ring scripts differ from the checked digests and PDK scripts may not run here (curated-pack mode); nothing is written (Q-TAPEOUT-36). |
| `TAPEOUT-SEALRING-020` | error | A seal ring output file exists and `-force` was not given (named); nothing is written (Q-TAPEOUT-39). |
| `TAPEOUT-SEALRING-021` | error | Cell `<top>_sealed` exists and `-force` was not given; the chip is not wrapped (Q-TAPEOUT-39). |
| `TAPEOUT-SEALRING-030` | error | The current program profile supplies its own seal ring (named); no ring is generated or wrapped. |
| `TAPEOUT-SEALRING-040` | error | A seal ring input limit is exceeded (named: die side 50 000 um, separation 0..1000 um, 4 MiB per file, 64 MiB per ring); nothing is written (Q-TAPEOUT-41). |
| `TAPEOUT-SEALRING-050` | error | A seal ring output file cannot be written (named), or the private generation session failed (its code and text kept); the files not yet written are left unchanged. |
| `TAPEOUT-SIGNOFF-001` | error | Unknown checklist profile: no generic profile, program profile or profile file has this id; no run is started. |
| `TAPEOUT-SIGNOFF-002` | error | A checklist profile file is larger than 4 MiB (Q-TAPEOUT-63); the profile is refused. |
| `TAPEOUT-SIGNOFF-003` | error | A checklist profile file is not valid JSON, or nests arrays and objects deeper than 64 levels; the profile is refused. |
| `TAPEOUT-SIGNOFF-004` | error | A checklist profile does not follow the profile schema (a missing or empty required field, a field of the wrong type, or an unknown enumeration value); the profile is refused. |
| `TAPEOUT-SIGNOFF-005` | error | A deck item of a checklist profile sets a reserved -rd variable (input, report or topcell; Q-TAPEOUT-61); the profile is refused. |
| `TAPEOUT-SIGNOFF-006` | error | A deck item of a checklist profile has an -rd variable name outside [A-Za-z_][A-Za-z0-9_]* or a value with a NUL or line break; the profile is refused. |
| `TAPEOUT-SIGNOFF-007` | error | A checklist profile repeats a check id, has a KLayout deck item without a deck path, or has a check id Hefesto does not know without external or program_name; the profile is refused. |
| `TAPEOUT-SIGNOFF-010` | info | not run: <id> failed. A blocking failure of the top-cell, top-name or units-origin item stops the run, so this later item was not run. |
| `TAPEOUT-SIGNOFF-011` | warning | The sign-off run was cancelled before this item; the run is recorded as incomplete and never counts as the current run. |
| `TAPEOUT-SIGNOFF-012` | info | This check is not available in this build (no evaluator or provider is registered for it); the item is not-run. |
| `TAPEOUT-SIGNOFF-013` | error | The sign-off input file cannot be read, so its SHA-256 (the run key) cannot be computed; no run is started. |
| `TAPEOUT-SIGNOFF-014` | error | The decompressed stream of a .gds.gz sign-off input is corrupt or over the gzip limits, so its decompressed SHA-256 cannot be recorded; no run is started. |
| `TAPEOUT-SIGNOFF-100` | error | The GDS stream is malformed for the sign-off structural pass (an element outside a structure, a missing ENDEL or ENDSTR, or no ENDLIB). |
| `TAPEOUT-SIGNOFF-101` | error | The input has more than 1 000 000 structures, defined or only referenced, the limit of the sign-off structural pass. |
| `TAPEOUT-SIGNOFF-102` | error | A structure name is longer than 65 535 bytes, the limit of the sign-off structural pass. |
| `TAPEOUT-SIGNOFF-103` | warning | A sign-off item has more than 100 000 offenders or messages; the rest are counted, not listed. |
| `TAPEOUT-SIGNOFF-104` | error | The OASIS input cannot be decoded for the sign-off structural pass. |
| `TAPEOUT-SIGNOFF-105` | error | The OASIS input repeats elements over more than 1 000 000 000 list-repetition instances, the limit of the sign-off structural pass. |
| `TAPEOUT-SIGNOFF-106` | warning | The structure hierarchy has a reference cycle; the closing reference is left out of the bounding boxes. |
| `TAPEOUT-SIGNOFF-107` | warning | A structure is referenced but never defined. |
| `TAPEOUT-SIGNOFF-108` | info | A structural item does not apply to the profile (not-applicable); the message gives the reason. |
| `TAPEOUT-SIGNOFF-109` | info | The top-name item is not run because the input does not have exactly one top-level structure. |
| `TAPEOUT-SIGNOFF-110` | error | The input does not have exactly one top-level structure. |
| `TAPEOUT-SIGNOFF-111` | error | The top cell name does not match the profile's top rule. |
| `TAPEOUT-SIGNOFF-112` | error | The top cell name does not equal the file stem the profile requires. |
| `TAPEOUT-SIGNOFF-113` | error | The database unit is not 0.001 user units (1e-9 m), or the input has no UNITS record. |
| `TAPEOUT-SIGNOFF-114` | error | The top cell's lower-left corner is not at (0, 0), or the top cell is empty. |
| `TAPEOUT-SIGNOFF-115` | error | Shapes outside project area: the top cell's bounding box extends past the die area. |
| `TAPEOUT-SIGNOFF-116` | error | Boundary layer doesn't cover project area: the top cell's bounding box is inside but not equal to the die area. |
| `TAPEOUT-SIGNOFF-117` | error | The top cell has no rectangle on the profile's boundary layer equal to the die area. |
| `TAPEOUT-SIGNOFF-118` | error | The profile's die area or wafer.space slot is not one the boundary item knows. |
| `TAPEOUT-SIGNOFF-120` | error | A cell name contains '#' or '/'. |
| `TAPEOUT-SIGNOFF-121` | error | A cell name is longer than the classic GDS limit of 32 characters. |
| `TAPEOUT-SIGNOFF-122` | error | A cell name appears in more than one STRNAME record. |
| `TAPEOUT-SIGNOFF-123` | warning | Two cells with different content have names that differ only in case. |
| `TAPEOUT-SIGNOFF-124` | warning | A non-PDK cell name does not carry the profile's submission prefix. |
| `TAPEOUT-SIGNOFF-130` | error | A BOUNDARY or BOX element has zero area. |
| `TAPEOUT-SIGNOFF-131` | error | A PATH element's points are all identical. |
| `TAPEOUT-SIGNOFF-132` | error | A vertex is not on the PDK manufacturing grid. |
| `TAPEOUT-SIGNOFF-133` | warning | The off-grid item is not run: the profile sets no manufacturing grid and the PDK family has no built-in one. |
| `TAPEOUT-SIGNOFF-140` | error | The profile requires fill and no fill cell is placed in the top cell. |
| `TAPEOUT-SIGNOFF-141` | warning | Fill freshness is unknown because no fill provider is registered. |
| `TAPEOUT-SIGNOFF-142` | error | The profile requires a seal ring and none is found on the records. |
| `TAPEOUT-SIGNOFF-143` | info | A record-based presence check found its fill or seal ring cell. |
| `TAPEOUT-SIGNOFF-550` | error | A sign-off run folder or report file cannot be written: creating the folder, writing the temporary file or renaming it failed; no partial report file is left. |
| `TAPEOUT-SIGNOFF-551` | error | A run id is empty, longer than 64 characters or has a character outside [0-9A-Za-z-] (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-552` | error | A results.json or latest.json file read back is larger than 256 MiB (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-553` | error | A results.json file read back is not valid JSON, has a schema other than 1, or has a field of the wrong type or out of its range; it is refused. |
| `TAPEOUT-SIGNOFF-554` | error | signoff/latest.json is not valid JSON, has a schema other than 1, or names an invalid run id; it is refused. |
| `TAPEOUT-SIGNOFF-555` | error | No free run id: the run folder name and its clash suffixes -2 to -999 are all taken. |
<!-- END DIAGNOSTIC CODES -->
