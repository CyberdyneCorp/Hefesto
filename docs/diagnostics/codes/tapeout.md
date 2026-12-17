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
- `TAPEOUT-FILLGEN-011`: `fillgen nofill add|remove` names a use that is not
  in the root cell, or names none and no use is current (Q-TAPEOUT-49).

### DENSITY

- `TAPEOUT-DENSITY-001`: the layout is smaller than the stepped check's
  window; the text is the reference's `Layout is < 700um x 700um;  cannot
  run density checks.` With magic-compat ON it follows the log's per-tile
  lines, as the reference prints them first (Q-TAPEOUT-247).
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
- `TAPEOUT-DENSITY-010`: a density report file (`<top>.json`, `<top>.txt`,
  `<top>.check_density.log`) or a `density rules -json` file could not be
  written; files already written stay (each is written atomically).
- `TAPEOUT-DENSITY-011`: no density rule set for the session's PDK, an
  unknown `-rules` id, no layout to check, or no report yet for `density
  report`.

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
  disagrees (Q-TAPEOUT-12); without `-exact` the text starts `size <w> x <h>
  µm:` (an on-grid size such as 1000.005 µm, Q-TAPEOUT-71). Generation
  continues.
- `TAPEOUT-SEALRING-010`: `seal ring template missing: <path>`, or
  `seal ring templates not found: the technology <tech> was not loaded
  from a PDK's libs.tech/magic folder` (Q-TAPEOUT-35).
- `TAPEOUT-SEALRING-011`: `the IHP seal ring scripts in <dir> are missing
  or differ from the checked digests, and they may not be run here`
  (Q-TAPEOUT-36; round 2 runs no Tcl fallback, so a desktop session with
  another IHP version reports it too).
- `TAPEOUT-SEALRING-020`: `<path> already exists; use -force to replace
  it` (Q-TAPEOUT-39).
- `TAPEOUT-SEALRING-021`: `cell <top>_sealed already exists; use -force
  to replace it` (`sealring wrap`, Q-TAPEOUT-39).
- `TAPEOUT-SEALRING-030`: `the <program> program supplies its own seal
  ring; none is generated`.
- `TAPEOUT-SEALRING-040`: `die side <s> µm exceeds the 50 000 µm limit`,
  `separation <e> µm is outside 0..1000 µm`, `<path> is larger than the 4
  MiB limit` and `the files read for one ring exceed the 64 MiB limit`
  (Q-TAPEOUT-41). A size with more than 9 integer digits is over the
  limits as typed: `die side <text> µm exceeds the 50 000 µm limit` for a
  width or height, `separation <text> µm is outside 0..1000 µm` for
  `-separation`.
- `TAPEOUT-SEALRING-050`: `cannot write <path>: <reason>`, `seal ring
  GDS generation failed: <code>: <text>` when the sky130 private generation
  session fails (its `sky130seal_ring.tech` load or a `generate_gds.tcl`
  step; the inner code and text are kept), `IHP seal ring generation
  failed: <code>: <text>` for the IHP session (its technology load or a
  `generate_seal.tcl` step), and `seal ring wrap: <command>: <code>:
  <text>` when a placement step of `sealring wrap` fails.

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
| `TAPEOUT-SIGNOFF-200` | An XML file read by sign-off (.lyp or .lyrdb) is not well-formed: an unterminated construct, a mismatched end tag, text or a second element outside the root, or a bad attribute. |
| `TAPEOUT-SIGNOFF-201` | An XML file read by sign-off declares a DTD (<!DOCTYPE); it is refused without expanding any entity (Q-TAPEOUT-63). |
| `TAPEOUT-SIGNOFF-202` | An XML file read by sign-off nests elements deeper than 64 levels (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-203` | An XML file read by sign-off is not valid UTF-8; it is refused. |
| `TAPEOUT-SIGNOFF-204` | An XML file read by sign-off uses an entity other than the five predefined ones, or an invalid character reference; it is refused. |
| `TAPEOUT-SIGNOFF-210` | The PDK's layer properties file (.lyp) was not found or cannot be read, so the layer item is not-run; the message names the path looked for. |
| `TAPEOUT-SIGNOFF-211` | A .lyp file is larger than 16 MiB (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-212` | A .lyp file has more than 10 000 layer entries (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-220` | A layer/datatype or layer/texttype pair used in the input is not in the PDK's valid-layer list. |
| `TAPEOUT-SIGNOFF-221` | A layer/datatype or layer/texttype pair used in the input is on the profile's forbidden list. |
| `TAPEOUT-SIGNOFF-222` | A Magic layout type had no GDS mapping in the active output style and was dropped on export. |
| `TAPEOUT-SIGNOFF-223` | A cell was renamed by the gds write export that produced the input. |
| `TAPEOUT-SIGNOFF-224` | A GDS layer of the input was not read by the active input style during the sign-off read-back. |
| `TAPEOUT-SIGNOFF-225` | An export-dependent finding is not-applicable because its source is not available (file not exported in this session, no layout loaded, or the input was not read back). |

### ENGINE

The sign-off session, the Magic DRC item and the antenna item (`session/`, `drc/`, `antenna/`).

| Code | When |
|---|---|
| `TAPEOUT-SIGNOFF-250` | The pinned PDK's Magic technology file (<pdk_root>/<variant>/libs.tech/magic/<variant>.tech) is missing or does not load, so the sign-off session cannot open. |
| `TAPEOUT-SIGNOFF-251` | The input cannot be read back into the sign-off session (gds read or oasis read failed), or its top cell is not in the read-back. |
| `TAPEOUT-SIGNOFF-252` | An item that reads the input back is not-run: no sign-off session is available (no session services in this host, no single top cell, or the session failed to open). |
| `TAPEOUT-SIGNOFF-253` | [INFO]: COUNT: <n>, the Magic DRC error count of the tt magic_drc.tcl report. |
| `TAPEOUT-SIGNOFF-254` | The Magic DRC text report (magic_drc.txt) cannot be written. |
| `TAPEOUT-SIGNOFF-255` | The Magic DRC or antenna check was stopped because the run was cancelled; the item is not-run. |
| `TAPEOUT-SIGNOFF-256` | The technology has no DRC style drc(full); the Magic DRC item used its current style (Q-TAPEOUT-192). |
| `TAPEOUT-SIGNOFF-257` | The antenna item's summary (violation areas found), or the failure of extract all or antennacheck. |

### KLAYOUT

KLayout deck invocation, `.lyrdb` import, sidecars and attached reports (`klayout/`).

| Code | When |
|---|---|
| `TAPEOUT-SIGNOFF-301` | A KLayout deck item is not-run: this platform runs no external tools, or no klayout executable was found; the check runs on desktop with KLayout or in the program's CI (P-18). |
| `TAPEOUT-SIGNOFF-302` | The klayout -v output recorded for the run (shown with deck failures). |
| `TAPEOUT-SIGNOFF-303` | A KLayout deck path is absolute or leaves the PDK variant directory, or the run has no usable top cell for the deck. |
| `TAPEOUT-SIGNOFF-304` | A KLayout deck ran past signoff.klayout_timeout_s and was stopped; the item is not-run. |
| `TAPEOUT-SIGNOFF-305` | A KLayout deck was stopped because the run was cancelled; the item is not-run. |
| `TAPEOUT-SIGNOFF-306` | A KLayout deck exited with a non-zero status; the item fails with the tail of its log. |
| `TAPEOUT-SIGNOFF-307` | A KLayout deck wrote no report database; the item fails with the tail of its log. |
| `TAPEOUT-SIGNOFF-308` | Summary of an imported KLayout report: violations, informational markers and categories. |
| `TAPEOUT-SIGNOFF-309` | A report sidecar (<report>.meta.json) cannot be written, or is not JSON with schema 1, input_sha256 and input_size, or is larger than 1 MiB. |
| `TAPEOUT-SIGNOFF-310` | A .lyrdb item value has a malformed point list or coordinate, or a coordinate outside the 64-bit database range; the report is refused. |
| `TAPEOUT-SIGNOFF-311` | A .lyrdb file is larger than 512 MiB (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-312` | A .lyrdb file has more than 2 000 000 items (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-313` | A .lyrdb file has more than 100 000 categories (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-314` | A KLayout deck could not be started; the item fails. |
| `TAPEOUT-SIGNOFF-315` | An attached KLayout report was accepted (matched by input hash, or matched by top cell and size). |
| `TAPEOUT-SIGNOFF-316` | An attached KLayout report was refused: its sidecar names another input and its top cell or file size differ from the input's; the reason is given. |

### PROVIDERS

Provider fallbacks and the LVS adapter (`providers/`).

| Code | When |
|---|---|
| `TAPEOUT-SIGNOFF-401` | No provider is registered for this item (density, EM/IR, or LVS without a session); the item is not-run, not available in this build. |
| `TAPEOUT-SIGNOFF-402` | No LVS reference netlist is set: the LVS item is not-applicable when the profile does not require LVS, and not-run naming the setting when it does (Q-TAPEOUT-92). |
| `TAPEOUT-SIGNOFF-403` | An LVS JSON result file is larger than 256 MiB (Q-TAPEOUT-63); the LVS item is not-run. |
| `TAPEOUT-SIGNOFF-404` | An LVS JSON result file is not a JSON array of compared pairs in the lvs-reports format, or nests deeper than 64 levels; the LVS item is not-run. |
| `TAPEOUT-SIGNOFF-405` | One compared pair of the LVS result: unique match, or what differs (devices, nets, bad nets, bad elements, properties, pins). |
| `TAPEOUT-SIGNOFF-406` | The lvs command wrote no JSON result file in the item's evidence folder; the LVS item is not-run. |
| `TAPEOUT-SIGNOFF-407` | The seal ring query (tapeout-seal-ring `find_seal_ring`) found the ring on the sign-off read-back: its recipe and instance; markers give the outer and inner rectangles (Q-TAPEOUT-322). |
| `TAPEOUT-SIGNOFF-408` | A density rule that fails on the sign-off read-back: its id, layer and global value or number of failing windows; markers give the failing windows (Q-TAPEOUT-323). |
| `TAPEOUT-SIGNOFF-409` | (warning) The density check could not run on the sign-off read-back (no rule set for the PDK, a layout under the window size, a cancel); the density item is not-run with the reason (Q-TAPEOUT-323). |

### PINS

Pin and power-pin items (`pins/`).

| Code | When |
|---|---|
| `TAPEOUT-SIGNOFF-450` | The pin item is not-applicable because the profile has no pin template, or the power-pin item because the profile names no power pins. |
| `TAPEOUT-SIGNOFF-451` | required file not provided: the profile needs a LEF or Verilog file that the run request does not give. |
| `TAPEOUT-SIGNOFF-452` | A pin template DEF, LEF or Verilog file cannot be read or parsed. |
| `TAPEOUT-SIGNOFF-453` | Pin <name> not found in the LEF: a pin of the template is missing. |
| `TAPEOUT-SIGNOFF-454` | Port <name> has different dimensions in the LEF and the template: another layer or rectangle. |
| `TAPEOUT-SIGNOFF-455` | The LEF has a signal pin the template does not have. |
| `TAPEOUT-SIGNOFF-456` | A pin shape of the LEF is not on an allowed pin layer of the profile. |
| `TAPEOUT-SIGNOFF-457` | A required power or ground pin is not a port of the Verilog top module. |
| `TAPEOUT-SIGNOFF-458` | A required power or ground pin is not a pin of the LEF. |
| `TAPEOUT-SIGNOFF-459` | <pin> does not have a corresponding 'USE GROUND ;' (or 'USE POWER ;') in the LEF. |
| `TAPEOUT-SIGNOFF-460` | A LEF or DEF pin input is over a limit: larger than 256 MiB, or more than 1 048 576 pins and pin shapes (Q-TAPEOUT-249). |

### WAIVE

The waiver store (`waivers/`).

| Code | When |
|---|---|
| `TAPEOUT-SIGNOFF-501` | signoff/waivers.json is larger than 16 MiB (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-502` | signoff/waivers.json has more than 100 000 entries, or a new waiver would pass that limit (Q-TAPEOUT-63). |
| `TAPEOUT-SIGNOFF-503` | A waiver has an empty reason or one longer than 4 096 bytes; it is refused. |
| `TAPEOUT-SIGNOFF-504` | signoff/waivers.json is not JSON with schema 1 and a waivers array, an entry is malformed, or the file cannot be written. |
| `TAPEOUT-SIGNOFF-505` | A waiver is refused: the profile marks the item not waivable because the program's precheck enforces it, or the item is not in the run. |
| `TAPEOUT-SIGNOFF-506` | No waiver has this id (unwaive), or a waiver with the same id already exists. |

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
| `TAPEOUT-SIGNOFF-601` | A signoff subcommand got an unknown option, an option without its value, the wrong number of arguments, a -marker that is not a marker of the item, or waive without -reason. |
| `TAPEOUT-SIGNOFF-602` | The signoff command got more than 64 words, or a word longer than 4 096 bytes or holding a NUL byte (Q-TAPEOUT-63). |
| `TAPEOUT-SIGNOFF-603` | No sign-off run: latest.json names none, the run id has no results.json, or the run folder has no profile.json. |
| `TAPEOUT-SIGNOFF-604` | A sign-off run folder cannot be deleted. |
| `TAPEOUT-SIGNOFF-605` | (warning) A sign-off run's profile.json, or its reports rewritten after a waiver change, could not be written; the results files may be stale. |
| `TAPEOUT-SIGNOFF-606` | `signoff panel`: the host has no Sign-off panel (hefesto-cli, scripts run headless); the desktop opens the panel (Q-TAPEOUT-324). |

### VIEW

The Sign-off panel view model (`view/`).

| Code | When |
|---|---|

## SHUTTLE

Codes of shuttle export packages (`tapeout/shuttle/`; capability
tapeout-shuttle-packages; change `m13-tapeout-shuttle`). The fragment
`tapeout/shuttle/codes.inc` (owner SCAFFOLD) holds the scaffold rows and
pulls in one fragment per workstream, each in its own number range:

| Range | Workstream | Fragment |
|---|---|---|
| 001-099 | SCAFFOLD (ports and stubs) | `tapeout/shuttle/codes.inc` |
| 100-199 | PROFILE | `tapeout/shuttle/profile/codes.inc` |
| 200-299 | META | `tapeout/shuttle/meta/codes.inc` |
| 300-399 | PACKAGE | `tapeout/shuttle/package/codes.inc` |
| 400-499 | CMD | `tapeout/shuttle/cmd/codes.inc` |

### Scaffold and ports

Codes of the ports to the parallel changes (`tapeout/shuttle/ports/`;
"Final layout assembly", "Submission readiness summary"; Q-TAPEOUT-25,
Q-TAPEOUT-26). The stub ports stand in until the seal-ring, fill and
sign-off adapters land; none of them can make a package `ready`.

- `TAPEOUT-SHUTTLE-001`: `seal ring required by <profile>: the seal ring
  generator is not available in this build and no cell matches <patterns>`.
  Returned by the stub seal-ring port's `place`; export stops unless
  `-draft` is given, and a draft package is never ready (Q-TAPEOUT-26).
- `TAPEOUT-SHUTTLE-002`: `fill required by <profile>: the fill generator is
  not available in this build and no cell matches <patterns>`. Returned by
  the stub fill port's `ensure`; same rule as 001.
- `TAPEOUT-SHUTTLE-003`: `sign-off checklist not available in this build`.
  The stub sign-off port reports every profile check `not-run` with
  `ready = false` and this reason (Q-TAPEOUT-25).

### Profiles

Codes of the profile reader, validator, sources and registry
(`tapeout/shuttle/profile/`; owner PROFILE; "Program profile format",
"Built-in program profiles", "Tiny Tapeout pin template selection",
"Program sources and verification", "Package input limits"; Q-TAPEOUT-22,
Q-TAPEOUT-24). Every limit applies with magic-compat on and off; a refused
profile is never listed by `shuttle profiles`. A project profile's
diagnostic carries the file as its location.

- `TAPEOUT-SHUTTLE-101`: `profile size limit exceeded: <n> bytes, at most
  1048576`. Checked before parsing; a project file larger than the limit is
  not read in full.
- `TAPEOUT-SHUTTLE-102`: `profile depth limit exceeded: nesting deeper than
  32`. Checked by the SAX handler while parsing, so the document is never
  built.
- `TAPEOUT-SHUTTLE-103`: `profile array limit exceeded: an array has more
  than 4096 items`. Checked while parsing.
- `TAPEOUT-SHUTTLE-104`: `profile string limit exceeded: a string or key is
  longer than 4096 bytes`. Checked while parsing, for values and member
  names.
- `TAPEOUT-SHUTTLE-105`: `profile is not valid JSON: syntax error at byte
  <n> near '<token>'` (the token cut at 32 bytes).
- `TAPEOUT-SHUTTLE-106`: `profile member <pointer>: <what>`, e.g. `profile
  member /version: expected a positive integer`, `profile member
  /package/0/generator: unknown generator "zip"`. Also an empty `id` or a
  zero `version` found by validation.
- `TAPEOUT-SHUTTLE-107`: `PDK family "<f>" is not in the PDK catalog`,
  `PDK family "<f>" is not manufacturable`, `PDK variant "<v>" is not a
  variant of "<f>"`, or no variant named (capability hefesto-pdk-manager).
- `TAPEOUT-SHUTTLE-108`: `package path "<path>" refused: <rule>`, the rule
  being `absolute path`, `'..' segment`, `'.' segment`, `empty segment`,
  `NUL character`, `backslash`, `colon`, `a segment is longer than 255
  bytes` or `longer than 1024 bytes` (scenario "Path traversal in a
  profile"). Copy sources follow the same rules.
- `TAPEOUT-SHUTTLE-109`: `package entry limit exceeded: <n> entries, at
  most 256`.
- `TAPEOUT-SHUTTLE-110`: `<what> "<name>" appears more than once` for a
  profile id or alias, slot name, check id or package path; or, while
  parsing, `profile key "<key>" appears more than once in one object`
  (Q-TAPEOUT-108: a repeated JSON key is refused, as the `info.yaml` reader
  refuses one, instead of keeping the last value).
- `TAPEOUT-SHUTTLE-111`: `profile member /top: exactly one of literal,
  pattern and from_field is required`, or `top rule: <what>` for an empty
  name or a `default` that is not one of the literal names.
- `TAPEOUT-SHUTTLE-112` (warning): `project profile limit exceeded: <n>
  files in <dir>, only the first 64 are read` (file-name order), reported
  once. The folder listing itself stops after 4096 `*.json` entries; the
  message then says `more than 4096 files` and the 64 read are the first
  in file-name order among the 4096 listed.
- `TAPEOUT-SHUTTLE-113`: `no program profile "<name>"` (neither an id nor an
  alias of an available profile).
- `TAPEOUT-SHUTTLE-114`: `cannot read project profile <file>`; the file is
  skipped.
- `TAPEOUT-SHUTTLE-115`: the Tiny Tapeout pin template the selection rule
  names is not in the profile's `tinytapeout.templates` list (unknown tiles,
  a PDK the profile does not cover, or ihp-sg13g2 analog with VAPWR, which
  has no template at tt-support-tools `9d13ff3e`), or the profile has no
  Tiny Tapeout data.
- `TAPEOUT-SHUTTLE-116` (warning): `alias "<a>" of profile <id> is ignored:
  the name is already taken` (another profile's id, or an alias claimed by
  a profile earlier in id order).
- `TAPEOUT-SHUTTLE-117` (warning): `profile <id> version <a> in <file> is
  ignored: version <b> in <file> is used`. Two profiles of one source (for
  example two files of `<project>/shuttle/profiles/`) have the same id: the
  higher version wins, as between sources (Q-TAPEOUT-22, -106); on equal
  versions the file first in file-name order is kept.

### Metadata

Codes of the `info.yaml` and `doc/info.json` readers and validators
(`tapeout/shuttle/meta/`; owner META; "Tiny Tapeout metadata", "Package
input limits"; Q-TAPEOUT-23, Q-TAPEOUT-24). The `doc/info.json` codes
(Q-TAPEOUT-31) come with round 2. Every limit and refusal applies in both
magic-compat modes; the reader takes no compat setting. Each text names
the 1-based line of `info.yaml` (`info.yaml line <n>: …`).

YAML subset reader (`yaml::parse`), the first problem found ends the read:

- `TAPEOUT-SHUTTLE-201`: `the file is <n> bytes, over the size limit of
  262144 bytes` (256 KiB).
- `TAPEOUT-SHUTTLE-202`: `more than the line limit of 4096 lines`, at line 4097.
- `TAPEOUT-SHUTTLE-203`: `the line is <n> bytes, over the line-length limit
  of 4096 bytes` (line end excluded).
- `TAPEOUT-SHUTTLE-204`: `nesting depth <n> is over the depth limit of 16`
  (the root collection is depth 1).
- `TAPEOUT-SHUTTLE-205`, `-206`, `-207`: an anchor (`&`), alias (`*`) or tag
  (`!`), as a key or a value.
- `TAPEOUT-SHUTTLE-208`: a second document: `---` after content, after `...`
  or twice.
- `TAPEOUT-SHUTTLE-209`: a flow collection other than the empty `[]` and
  `{}`, as a key or a value.
- `TAPEOUT-SHUTTLE-210`: not valid YAML: a tab in the indentation, a control
  character, unexpected indentation, a sequence item where a key is expected,
  a line without `key: value`, `a: b: c`, an invalid double-quoted escape,
  text after a value, content after `...`, or a value starting with a
  reserved indicator.
- `TAPEOUT-SHUTTLE-211`: valid YAML outside the subset: block scalars (`|`,
  `>`), multi-line plain or quoted scalars, complex keys (`?`), directives
  (`%`), a mapping or sequence on a sequence item's line (`- a: 1`, `- - a`),
  content on a `---`/`...` line.
- `TAPEOUT-SHUTTLE-212`: `duplicate key `<key>``: a key repeated in one
  mapping (PyYAML keeps the last; the round-trip writer cannot).

Edits (`yaml::Document::set`):

- `TAPEOUT-SHUTTLE-220`: `info.yaml: cannot set `<a.b>`: <reason>`: the path
  is empty, a parent key is absent, the parent is not a block mapping, or the
  value is a collection.

Tiny Tapeout `info.yaml` (`tt::validate`), with tt-support-tools' texts at
`9d13ff3e` (`project_info.py`, `precheck/precheck.py`), every error reported
in their order:

- `TAPEOUT-SHUTTLE-230`: a `project` key missing, empty or invalid:
  `Missing 'project' section`, `Missing key '<key>' in 'project' section`,
  `Project title cannot be empty` (author, description, language),
  `Invalid value for 'analog_pins' in 'project' section, must be an integer`
  or `… must be between 0 and 6`, `No source files specified`,
  `Invalid value for 'clock_hz' in 'project' section, must be an integer`,
  `Please provide a valid Wokwi project ID`.
- `TAPEOUT-SHUTTLE-231`: `Missing key 'top_module' in 'project' section` or
  `Top module must start with 'tt_um_' (e.g. tt_um_my_project)`.
- `TAPEOUT-SHUTTLE-232`: `Projects with VAPWR power need at least one analog
  pin` (`uses_vapwr`, or its legacy name `uses_3v3`, with no valid analog
  pins).
- `TAPEOUT-SHUTTLE-233`: `Missing 'pinout' section`, `Missing '<pin>' in
  'pinout' section`, `Invalid keys ['<key>', …] in 'pinout' section. Please
  remove them.` The six `ua[N]` keys are required when `analog_pins > 0`
  (Hefesto's rule from the spec); otherwise they are optional as in
  tt-support-tools.
- `TAPEOUT-SHUTTLE-234`: `Missing 'yaml_version'` or `Unsupported YAML
  version: <v>, expected 6`.
- `TAPEOUT-SHUTTLE-235`: `The GDS file stem '<stem>' must equal top_module
  '<top>'` (precheck.py asserts this without a message; the text is
  Hefesto's).
- `TAPEOUT-SHUTTLE-236`: `Missing key 'tiles' in 'project' section` or
  `Invalid value for 'tiles' in 'project' section: <tiles>` (checked against
  the profile's slot names when the profile has slots).

### IHP metadata

Codes of the IHP Open-Silicon-MPW `doc/info.json` reader and validation
(`tapeout/shuttle/meta/ihp/`; "IHP Open-Silicon-MPW metadata", "Package input
limits"; Q-TAPEOUT-24, Q-TAPEOUT-31). The same in both `magic-compat` modes.

- `TAPEOUT-SHUTTLE-240`: `doc/info.json is larger than 262144 bytes` or `is
  nested deeper than 32`.
- `TAPEOUT-SHUTTLE-241`: `doc/info.json is not a JSON object`.
- `TAPEOUT-SHUTTLE-242`: `repository name "<name>" is not IHP__<abbrev><NNNN>
  with an abbreviation of the category table`.
- `TAPEOUT-SHUTTLE-243`: `doc/info.json top_cell_name "<a>" differs from the
  layout's top cell "<b>"` (scenario "Top cell mismatch").
- `TAPEOUT-SHUTTLE-244`: `release.<gds|netlist|doc> "<path>" does not name
  the folder the export writes (release/<version>/<folder>)`.
- `TAPEOUT-SHUTTLE-245`: `design_type "<t>" has no TRL template in profile
  <id>` (design type `P` at the pinned commit).
- `TAPEOUT-SHUTTLE-246`: `doc/info.json lacks the key "<key>"`.

### Package

Codes of package writing, assembly, companion views and validation
(`tapeout/shuttle/package/`; "Package layout templates", "Final layout
assembly", "Generated companion views", "Reproduced program prechecks",
"Package input limits"; Q-TAPEOUT-24, -26, -28..30, -156..-164). Every limit
applies in both `magic-compat` modes. Codes 300-329 that stop an export are
reported before the first file is written (exit status 2), except 304 and
327, which leave written files but no `MANIFEST.sha256` and no temporary
file.

- `TAPEOUT-SHUTTLE-300`: an expanded package path breaks a path rule; the
  text names the path and the rule (also a placeholder value holding `/`,
  Q-TAPEOUT-159).
- `TAPEOUT-SHUTTLE-301`: `package path "<p>": placeholder {<name>} is not
  defined for this profile`, `has no value for this export` or `is not
  closed`.
- `TAPEOUT-SHUTTLE-302`: `target folder <f> refused: <reason>`
  (Q-TAPEOUT-30).
- `TAPEOUT-SHUTTLE-303`: `<path> is a symbolic link; export does not write
  through one` (the target folder and every component below it,
  Q-TAPEOUT-161).
- `TAPEOUT-SHUTTLE-304`: `cannot write <path>: <reason>`.
- `TAPEOUT-SHUTTLE-305` (warning): `file <path> of the earlier export is not
  part of this export; it is kept`.
- `TAPEOUT-SHUTTLE-306`: `MANIFEST.sha256 is larger than 1048576 bytes`, `has
  more than 16384 lines` or `line <n>: <reason>`.
- `TAPEOUT-SHUTTLE-307`, `-308`: the `.zip` would hold more than 65 535
  entries, or reach 4 GiB (Q-TAPEOUT-28).
- `TAPEOUT-SHUTTLE-309`: the `.zip` could not be written.
- `TAPEOUT-SHUTTLE-310`: `cell <name> is not in the layout`.
- `TAPEOUT-SHUTTLE-311`: `top cell "<top>" breaks the <profile> top rule:
  expected <rule>`.
- `TAPEOUT-SHUTTLE-312`: `slot "<s>" is not one of the slots of <profile>`.
- `TAPEOUT-SHUTTLE-313`: `identification cell <cell> is missing in <top>` or
  `is used <n> times`; exactly one instance is required (scenario "Missing
  CoB marker").
- `TAPEOUT-SHUTTLE-314` (warning): `draft export: <step> ...; the package is
  never ready` (Q-TAPEOUT-26).
- `TAPEOUT-SHUTTLE-315`: `cannot write the <GDS|OASIS|LEF|DEF> of <cell>:
  <writer code> <text>`.
- `TAPEOUT-SHUTTLE-316` (warning): `port <p> of <module> has no class;
  written inout` (Q-TAPEOUT-29).
- `TAPEOUT-SHUTTLE-317`: `bus <b> of <module> has missing bits: <bits>`
  (bits count from 0, Q-TAPEOUT-158).
- `TAPEOUT-SHUTTLE-318`: `module <top> of the gate-level netlist lacks power
  pins: <pins>` (the required pins of the profile, Q-TAPEOUT-160).
- `TAPEOUT-SHUTTLE-319`: the gate-level netlist cannot be read, or has no
  module named after the top.
- `TAPEOUT-SHUTTLE-320`: `required package file <path> is missing`.
- `TAPEOUT-SHUTTLE-321`: the layout file's stem or top structure is not the
  package top.
- `TAPEOUT-SHUTTLE-322`: `layout file <path> uses the forbidden layer <name>
  (<layer>/<datatype>)`.
- `TAPEOUT-SHUTTLE-323`: `layout file <path> has a database unit of <u> um,
  not 0.001 um`.
- `TAPEOUT-SHUTTLE-324`: the package GDS is malformed or cannot be inflated.
- `TAPEOUT-SHUTTLE-325`: `the source <s> of package file <p> is not in the
  project or the target folder` (Q-TAPEOUT-163).
- `TAPEOUT-SHUTTLE-326` (info): the same for an optional file, which is
  skipped.
- `TAPEOUT-SHUTTLE-327`: `export cancelled <where>; no MANIFEST.sha256 and no
  temporary file are left`.
- `TAPEOUT-SHUTTLE-328`: `the assembled top <top> needs its own name`
  (Q-TAPEOUT-157).
- `TAPEOUT-SHUTTLE-329`: `layout format "<f>" is not gds, gds.gz or oas`, or
  the profile has no layout entry for it (Q-TAPEOUT-107).
- `TAPEOUT-SHUTTLE-330` (warning): `forbidden layer <name> of <profile> has no
  GDS layer number; <path> is not checked for it` (Q-TAPEOUT-245).
- `TAPEOUT-SHUTTLE-331`: `the package GDS <file> is larger than <n> MiB` or
  `the package GDS structure table needs more than 256 MiB at byte <offset>`
  (Q-TAPEOUT-246).

### Command

Codes of the `shuttle` command and `hefesto-cli --shuttle`
(`tapeout/shuttle/cmd/`; "Shuttle export command").

- `TAPEOUT-SHUTTLE-400`: `usage: <synopsis of the subcommand>`.
- `TAPEOUT-SHUTTLE-401`: `unknown shuttle subcommand "<s>": profiles, export,
  validate or metadata`.
- `TAPEOUT-SHUTTLE-402`: `shuttle metadata`: the profile has no metadata
  file, the folder's file cannot be read, or the key is not there.
- `TAPEOUT-SHUTTLE-403` (info): one line of the readiness summary printed by
  `shuttle export` and `hefesto-cli --shuttle`.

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
| `TAPEOUT-DENSITY-010` | error | A density report file could not be written; the reports already written stay. |
| `TAPEOUT-DENSITY-011` | error | No density rule set for the project's PDK, the rule-set id is unknown, or no layout is open. |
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
| `TAPEOUT-FILLGEN-011` | error | fillgen nofill names a use that is not in the cell, or no use is named or current. |
| `TAPEOUT-SEALRING-001` | error | `sealring` usage error: an unknown subcommand or option, an option that does not apply to the recipe, or a missing or extra argument; nothing is written. |
| `TAPEOUT-SEALRING-002` | error | Unknown seal ring recipe for the loaded technology, or the technology has no seal ring recipe; nothing is written. |
| `TAPEOUT-SEALRING-003` | error | A seal ring size is not a positive finite decimal with at most 6 fractional digits and 32 characters, or is below the recipe's minimum (stated); nothing is written. |
| `TAPEOUT-SEALRING-004` | warning | The sky130 half and full sizes disagree (dwidth != 2*swidth or dheight != 2*sheight), with or without `-exact`: the mirrored quadrants are misaligned by 5 nm, as the reference generator's (Q-TAPEOUT-12, -71). |
| `TAPEOUT-SEALRING-010` | error | A seal ring template or technology file of the pinned PDK is missing (named); nothing is written (Q-TAPEOUT-35). |
| `TAPEOUT-SEALRING-011` | error | The IHP seal ring scripts are missing or differ from the checked digests and PDK scripts may not run here; nothing is written (Q-TAPEOUT-36). |
| `TAPEOUT-SEALRING-020` | error | A seal ring output file exists and `-force` was not given (named); nothing is written (Q-TAPEOUT-39). |
| `TAPEOUT-SEALRING-021` | error | Cell `<top>_sealed` exists and `-force` was not given; the chip is not wrapped (Q-TAPEOUT-39). |
| `TAPEOUT-SEALRING-030` | error | The current program profile supplies its own seal ring (named); no ring is generated or wrapped. |
| `TAPEOUT-SEALRING-040` | error | A seal ring input limit is exceeded (named: die side 50 000 um, separation 0..1000 um, 4 MiB per file, 64 MiB per ring); nothing is written (Q-TAPEOUT-41). |
| `TAPEOUT-SEALRING-050` | error | A seal ring output file cannot be written (named), or the private generation session failed (its code and text kept); the files not yet written are left unchanged. |
| `TAPEOUT-SHUTTLE-001` | error | The profile requires a seal ring, the seal-ring generator is not available in this build and no cell matches the profile's seal-ring pattern; export stops unless `-draft` is given. |
| `TAPEOUT-SHUTTLE-002` | error | The profile requires fill, the fill generator is not available in this build and no cell matches the profile's fill pattern; export stops unless `-draft` is given. |
| `TAPEOUT-SHUTTLE-003` | warning | The sign-off checklist is not available in this build; every profile check is `not-run` and the package is not ready. |
| `TAPEOUT-SHUTTLE-101` | error | A program profile is larger than the profile size limit (1 MiB); it is refused before it is parsed. |
| `TAPEOUT-SHUTTLE-102` | error | A program profile nests deeper than the profile depth limit (32); it is refused while it is parsed. |
| `TAPEOUT-SHUTTLE-103` | error | An array of a program profile has more than the profile array limit (4096 items); the profile is refused while it is parsed. |
| `TAPEOUT-SHUTTLE-104` | error | A string or key of a program profile is longer than the profile string limit (4096 bytes); the profile is refused while it is parsed. |
| `TAPEOUT-SHUTTLE-105` | error | A program profile is not valid JSON. |
| `TAPEOUT-SHUTTLE-106` | error | A program profile does not follow the profile schema: a member is missing, has the wrong type or an unknown value. |
| `TAPEOUT-SHUTTLE-107` | error | A program profile names a PDK family or variant that the PDK catalog does not list as manufacturable. |
| `TAPEOUT-SHUTTLE-108` | error | A package path of a program profile breaks the package path rules (relative, no '..', '.' or empty segment, no NUL, backslash or colon, 255 bytes per segment, 1024 in all). |
| `TAPEOUT-SHUTTLE-109` | error | A program profile lists more than the package entry limit (256 entries). |
| `TAPEOUT-SHUTTLE-110` | error | A program profile repeats a key in one JSON object, an id, alias, slot name, check id or package path. |
| `TAPEOUT-SHUTTLE-111` | error | The top rule of a program profile has none or more than one of the forms literal, pattern and from_field, or an empty name. |
| `TAPEOUT-SHUTTLE-112` | warning | The project profile folder holds more than the project profile limit (64 files); the files after the first 64 are ignored. |
| `TAPEOUT-SHUTTLE-113` | error | No available program profile has this id or alias. |
| `TAPEOUT-SHUTTLE-114` | error | A project profile file cannot be read; it is skipped. |
| `TAPEOUT-SHUTTLE-115` | error | The profile has no Tiny Tapeout pin template for the project's PDK and tiles. |
| `TAPEOUT-SHUTTLE-116` | warning | An alias of a program profile names another profile's id or an alias already taken; the alias is ignored. |
| `TAPEOUT-SHUTTLE-117` | warning | Two profiles of one source have the same id; the higher version is used (on equal versions the file read first) and the other is ignored. |
| `TAPEOUT-SHUTTLE-201` | error | info.yaml is larger than the size limit (256 KiB, Q-TAPEOUT-24); the read is refused. |
| `TAPEOUT-SHUTTLE-202` | error | info.yaml has more lines than the line limit (4 096, Q-TAPEOUT-24); the read is refused. |
| `TAPEOUT-SHUTTLE-203` | error | An info.yaml line is longer than the line-length limit (4 096 bytes, Q-TAPEOUT-24); the read is refused. |
| `TAPEOUT-SHUTTLE-204` | error | info.yaml collections are nested deeper than the depth limit (16, Q-TAPEOUT-24); the read is refused. |
| `TAPEOUT-SHUTTLE-205` | error | info.yaml uses an anchor (`&`), which the YAML subset refuses (Q-TAPEOUT-23). |
| `TAPEOUT-SHUTTLE-206` | error | info.yaml uses an alias (`*`), which the YAML subset refuses (Q-TAPEOUT-23). |
| `TAPEOUT-SHUTTLE-207` | error | info.yaml uses a tag (`!`), which the YAML subset refuses (Q-TAPEOUT-23). |
| `TAPEOUT-SHUTTLE-208` | error | info.yaml holds a second document (`---`), which the YAML subset refuses (Q-TAPEOUT-23). |
| `TAPEOUT-SHUTTLE-209` | error | info.yaml uses a flow collection other than `[]` or `{}`, which the YAML subset refuses (Q-TAPEOUT-23). |
| `TAPEOUT-SHUTTLE-210` | error | info.yaml is not valid YAML at the named line (indentation, tab, control character, stray indicator, bad escape or trailing text). |
| `TAPEOUT-SHUTTLE-211` | error | info.yaml uses valid YAML outside the subset (block or multi-line scalar, complex key, directive, nested collection on an item's line, content on a marker line). |
| `TAPEOUT-SHUTTLE-212` | error | info.yaml repeats a key in one mapping. |
| `TAPEOUT-SHUTTLE-220` | error | An info.yaml edit names a path whose parent is not a block mapping, or replaces a collection. |
| `TAPEOUT-SHUTTLE-230` | error | A Tiny Tapeout `project` key is missing, empty or invalid (tt-support-tools' message). |
| `TAPEOUT-SHUTTLE-231` | error | The Tiny Tapeout `top_module` is missing or does not start with `tt_um_`. |
| `TAPEOUT-SHUTTLE-232` | error | Projects with VAPWR power need at least one analog pin. |
| `TAPEOUT-SHUTTLE-233` | error | The Tiny Tapeout `pinout` section is missing, lacks a pin key or has keys that are not pins. |
| `TAPEOUT-SHUTTLE-234` | error | The Tiny Tapeout `yaml_version` is missing or is not 6. |
| `TAPEOUT-SHUTTLE-235` | error | The GDS file stem does not equal the Tiny Tapeout `top_module`. |
| `TAPEOUT-SHUTTLE-236` | error | The Tiny Tapeout `tiles` value is missing or not one of the profile's tile names. |
| `TAPEOUT-SHUTTLE-240` | error | doc/info.json is larger than 256 KiB or nested deeper than 32 levels (Q-TAPEOUT-24); the read is refused. |
| `TAPEOUT-SHUTTLE-241` | error | doc/info.json is not a JSON object. |
| `TAPEOUT-SHUTTLE-242` | error | The IHP repository name is not IHP__<abbrev><NNNN> with an abbreviation of the profile's category table. |
| `TAPEOUT-SHUTTLE-243` | error | doc/info.json `top_cell_name` differs from the layout's top cell; the text names both. |
| `TAPEOUT-SHUTTLE-244` | error | A doc/info.json `release` path does not name the folder the export writes. |
| `TAPEOUT-SHUTTLE-245` | error | doc/info.json `design_type` has no TRL template in the profile. |
| `TAPEOUT-SHUTTLE-246` | error | doc/info.json lacks a key the requirement names. |
| `TAPEOUT-SHUTTLE-300` | error | An expanded package path breaks a path rule of Q-TAPEOUT-24 (absolute, `..`, `.`, empty segment, NUL, backslash, colon or length); nothing is written. |
| `TAPEOUT-SHUTTLE-301` | error | A package path names a placeholder that is unknown or has no value for this export; nothing is written. |
| `TAPEOUT-SHUTTLE-302` | error | The target folder is refused: it is not empty, not a clone of the program template and not an earlier Hefesto export (Q-TAPEOUT-30); nothing is written. |
| `TAPEOUT-SHUTTLE-303` | error | The target folder, or a folder on the path to a package file, is a symbolic link; export does not write through one and nothing is written. |
| `TAPEOUT-SHUTTLE-304` | error | A package file could not be written (the operating system's reason is named); no manifest is written. |
| `TAPEOUT-SHUTTLE-305` | warning | A file listed by the earlier MANIFEST.sha256 is not part of this export; it is kept and reported (Q-TAPEOUT-30). |
| `TAPEOUT-SHUTTLE-306` | error | MANIFEST.sha256 is larger than 1 MiB, has more than 16 384 lines or a malformed line; the folder is not an earlier Hefesto export. |
| `TAPEOUT-SHUTTLE-307` | error | The `.zip` would hold more than 65 535 entries (Q-TAPEOUT-28); no archive is written. |
| `TAPEOUT-SHUTTLE-308` | error | The `.zip` would reach 4 GiB (Q-TAPEOUT-28); no archive is written. |
| `TAPEOUT-SHUTTLE-309` | error | The `.zip` could not be written (compression or file error); no archive is left. |
| `TAPEOUT-SHUTTLE-310` | error | The top cell of the export is not in the layout. |
| `TAPEOUT-SHUTTLE-311` | error | The top cell name breaks the profile's top rule (`literal`, `pattern` or `from_field`). |
| `TAPEOUT-SHUTTLE-312` | error | The slot or tiles name is not one of the profile's slots, or the profile needs one and none was given. |
| `TAPEOUT-SHUTTLE-313` | error | A program identification cell the profile requires (wafer.space Chip-on-Board) is missing or used more than once. |
| `TAPEOUT-SHUTTLE-314` | warning | Draft export: a required seal-ring or fill step could not run; the package is written and is never ready. |
| `TAPEOUT-SHUTTLE-315` | error | A layout view of the package (GDS, OASIS, LEF, DEF or .mag) could not be produced; the writer's own diagnostic follows. |
| `TAPEOUT-SHUTTLE-316` | warning | A port has no `class`; it is written `inout` in the black-box Verilog (Q-TAPEOUT-29). |
| `TAPEOUT-SHUTTLE-317` | error | A bus of the black-box Verilog has missing bits (Q-TAPEOUT-29); the text names them. |
| `TAPEOUT-SHUTTLE-318` | error | The gate-level netlist's top module lacks power pins the profile requires; the text names them. |
| `TAPEOUT-SHUTTLE-319` | error | The gate-level netlist cannot be read, or has no module named after the top. |
| `TAPEOUT-SHUTTLE-320` | error | A required package file is missing from the package folder. |
| `TAPEOUT-SHUTTLE-321` | error | The layout file's top structure or file stem does not equal the package top name. |
| `TAPEOUT-SHUTTLE-322` | error | The written GDS holds a layer/datatype the profile forbids. |
| `TAPEOUT-SHUTTLE-323` | error | The written GDS database unit is not 0.001 um, which the profile requires. |
| `TAPEOUT-SHUTTLE-324` | error | The package layout file cannot be read back (malformed GDS, bad gzip or over the size limit). |
| `TAPEOUT-SHUTTLE-325` | error | The source of a required copied package file was not found in the project or the target folder; nothing is written. |
| `TAPEOUT-SHUTTLE-326` | info | An optional package file was skipped because its source was not found. |
| `TAPEOUT-SHUTTLE-327` | error | The export was cancelled; no MANIFEST.sha256 and no temporary file are left. |
| `TAPEOUT-SHUTTLE-328` | error | A port must add geometry but the user's top cell already has the package top name (Q-TAPEOUT-157); rename the design cell or name another top. |
| `TAPEOUT-SHUTTLE-329` | error | The layout format option names a format other than gds, gds.gz or oas, or the profile has no layout entry it can apply to. |
| `TAPEOUT-SHUTTLE-330` | warning | A forbidden layer of the profile has no GDS layer number, so the written GDS cannot be checked for it (Q-TAPEOUT-245). |
| `TAPEOUT-SHUTTLE-331` | error | The package GDS is over a scan limit: a plain file over 4 GiB, a gzip file over 1 GiB, or a structure table over 256 MiB (Q-TAPEOUT-246). |
| `TAPEOUT-SHUTTLE-400` | error | Wrong arguments to `shuttle`; the text gives the usage of the subcommand. |
| `TAPEOUT-SHUTTLE-401` | error | Unknown `shuttle` subcommand; the subcommands are profiles, export, validate and metadata. |
| `TAPEOUT-SHUTTLE-402` | error | `shuttle metadata`: the profile has no metadata file, the package folder has none, or the key is not there. |
| `TAPEOUT-SHUTTLE-403` | info | One line of the shuttle readiness summary or of a validation report. |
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
| `TAPEOUT-SIGNOFF-200` | error | An XML file read by sign-off (.lyp or .lyrdb) is not well-formed: an unterminated construct, a mismatched end tag, text or a second element outside the root, or a bad attribute. |
| `TAPEOUT-SIGNOFF-201` | error | An XML file read by sign-off declares a DTD (<!DOCTYPE); it is refused without expanding any entity (Q-TAPEOUT-63). |
| `TAPEOUT-SIGNOFF-202` | error | An XML file read by sign-off nests elements deeper than 64 levels (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-203` | error | An XML file read by sign-off is not valid UTF-8; it is refused. |
| `TAPEOUT-SIGNOFF-204` | error | An XML file read by sign-off uses an entity other than the five predefined ones, or an invalid character reference; it is refused. |
| `TAPEOUT-SIGNOFF-210` | warning | The PDK's layer properties file (.lyp) was not found or cannot be read, so the layer item is not-run; the message names the path looked for. |
| `TAPEOUT-SIGNOFF-211` | error | A .lyp file is larger than 16 MiB (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-212` | error | A .lyp file has more than 10 000 layer entries (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-220` | error | A layer/datatype or layer/texttype pair used in the input is not in the PDK's valid-layer list. |
| `TAPEOUT-SIGNOFF-221` | error | A layer/datatype or layer/texttype pair used in the input is on the profile's forbidden list. |
| `TAPEOUT-SIGNOFF-222` | warning | A Magic layout type had no GDS mapping in the active output style and was dropped on export. |
| `TAPEOUT-SIGNOFF-223` | warning | A cell was renamed by the gds write export that produced the input. |
| `TAPEOUT-SIGNOFF-224` | warning | A GDS layer of the input was not read by the active input style during the sign-off read-back. |
| `TAPEOUT-SIGNOFF-225` | info | An export-dependent finding is not-applicable because its source is not available (file not exported in this session, no layout loaded, or the input was not read back). |
| `TAPEOUT-SIGNOFF-250` | error | The pinned PDK's Magic technology file (<pdk_root>/<variant>/libs.tech/magic/<variant>.tech) is missing or does not load, so the sign-off session cannot open. |
| `TAPEOUT-SIGNOFF-251` | error | The input cannot be read back into the sign-off session (gds read or oasis read failed), or its top cell is not in the read-back. |
| `TAPEOUT-SIGNOFF-252` | warning | An item that reads the input back is not-run: no sign-off session is available (no session services in this host, no single top cell, or the session failed to open). |
| `TAPEOUT-SIGNOFF-253` | info | [INFO]: COUNT: <n>, the Magic DRC error count of the tt magic_drc.tcl report. |
| `TAPEOUT-SIGNOFF-254` | error | The Magic DRC text report (magic_drc.txt) cannot be written. |
| `TAPEOUT-SIGNOFF-255` | warning | The Magic DRC or antenna check was stopped because the run was cancelled; the item is not-run. |
| `TAPEOUT-SIGNOFF-256` | info | The technology has no DRC style drc(full); the Magic DRC item used its current style (Q-TAPEOUT-192). |
| `TAPEOUT-SIGNOFF-257` | info | The antenna item's summary (violation areas found), or the failure of extract all or antennacheck. |
| `TAPEOUT-SIGNOFF-301` | warning | A KLayout deck item is not-run: this platform runs no external tools, or no klayout executable was found; the check runs on desktop with KLayout or in the program's CI (P-18). |
| `TAPEOUT-SIGNOFF-302` | info | The klayout -v output recorded for the run (shown with deck failures). |
| `TAPEOUT-SIGNOFF-303` | error | A KLayout deck path is absolute or leaves the PDK variant directory, or the run has no usable top cell for the deck. |
| `TAPEOUT-SIGNOFF-304` | warning | A KLayout deck ran past signoff.klayout_timeout_s and was stopped; the item is not-run. |
| `TAPEOUT-SIGNOFF-305` | warning | A KLayout deck was stopped because the run was cancelled; the item is not-run. |
| `TAPEOUT-SIGNOFF-306` | error | A KLayout deck exited with a non-zero status; the item fails with the tail of its log. |
| `TAPEOUT-SIGNOFF-307` | error | A KLayout deck wrote no report database; the item fails with the tail of its log. |
| `TAPEOUT-SIGNOFF-308` | info | Summary of an imported KLayout report: violations, informational markers and categories. |
| `TAPEOUT-SIGNOFF-309` | error | A report sidecar (<report>.meta.json) cannot be written, or is not JSON with schema 1, input_sha256 and input_size, or is larger than 1 MiB. |
| `TAPEOUT-SIGNOFF-310` | error | A .lyrdb item value has a malformed point list or coordinate, or a coordinate outside the 64-bit database range; the report is refused. |
| `TAPEOUT-SIGNOFF-311` | error | A .lyrdb file is larger than 512 MiB (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-312` | error | A .lyrdb file has more than 2 000 000 items (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-313` | error | A .lyrdb file has more than 100 000 categories (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-314` | error | A KLayout deck could not be started; the item fails. |
| `TAPEOUT-SIGNOFF-315` | info | An attached KLayout report was accepted (matched by input hash, or matched by top cell and size). |
| `TAPEOUT-SIGNOFF-316` | error | An attached KLayout report was refused: its sidecar names another input and its top cell or file size differ from the input's; the reason is given. |
| `TAPEOUT-SIGNOFF-401` | info | No provider is registered for this item (density, EM/IR, or LVS without a session); the item is not-run, not available in this build. |
| `TAPEOUT-SIGNOFF-402` | info | No LVS reference netlist is set: the LVS item is not-applicable when the profile does not require LVS, and not-run naming the setting when it does (Q-TAPEOUT-92). |
| `TAPEOUT-SIGNOFF-403` | error | An LVS JSON result file is larger than 256 MiB (Q-TAPEOUT-63); the LVS item is not-run. |
| `TAPEOUT-SIGNOFF-404` | error | An LVS JSON result file is not a JSON array of compared pairs in the lvs-reports format, or nests deeper than 64 levels; the LVS item is not-run. |
| `TAPEOUT-SIGNOFF-405` | info | One compared pair of the LVS result: unique match, or what differs (devices, nets, bad nets, bad elements, properties, pins). |
| `TAPEOUT-SIGNOFF-406` | warning | The lvs command wrote no JSON result file in the item's evidence folder; the LVS item is not-run. |
| `TAPEOUT-SIGNOFF-407` | info | The seal ring query (tapeout-seal-ring find_seal_ring) found the ring on the sign-off read-back: its recipe and instance; markers give the outer and inner rectangles (Q-TAPEOUT-322). |
| `TAPEOUT-SIGNOFF-408` | info | A density rule that fails on the sign-off read-back: its id, layer and global value or number of failing windows; markers give the failing windows (Q-TAPEOUT-323). |
| `TAPEOUT-SIGNOFF-409` | warning | The density check could not run on the sign-off read-back (no rule set for the PDK, a layout under the window size, a cancel); the density item is not-run with the reason (Q-TAPEOUT-323). |
| `TAPEOUT-SIGNOFF-450` | info | The pin item is not-applicable because the profile has no pin template, or the power-pin item because the profile names no power pins. |
| `TAPEOUT-SIGNOFF-451` | error | required file not provided: the profile needs a LEF or Verilog file that the run request does not give. |
| `TAPEOUT-SIGNOFF-452` | error | A pin template DEF, LEF or Verilog file cannot be read or parsed. |
| `TAPEOUT-SIGNOFF-453` | error | Pin <name> not found in the LEF: a pin of the template is missing. |
| `TAPEOUT-SIGNOFF-454` | error | Port <name> has different dimensions in the LEF and the template: another layer or rectangle. |
| `TAPEOUT-SIGNOFF-455` | error | The LEF has a signal pin the template does not have. |
| `TAPEOUT-SIGNOFF-456` | error | A pin shape of the LEF is not on an allowed pin layer of the profile. |
| `TAPEOUT-SIGNOFF-457` | error | A required power or ground pin is not a port of the Verilog top module. |
| `TAPEOUT-SIGNOFF-458` | error | A required power or ground pin is not a pin of the LEF. |
| `TAPEOUT-SIGNOFF-459` | error | <pin> does not have a corresponding 'USE GROUND ;' (or 'USE POWER ;') in the LEF. |
| `TAPEOUT-SIGNOFF-460` | error | A LEF or DEF pin input is over a limit: larger than 256 MiB, or more than 1 048 576 pins and pin shapes (Q-TAPEOUT-249). |
| `TAPEOUT-SIGNOFF-501` | error | signoff/waivers.json is larger than 16 MiB (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-502` | error | signoff/waivers.json has more than 100 000 entries, or a new waiver would pass that limit (Q-TAPEOUT-63). |
| `TAPEOUT-SIGNOFF-503` | error | A waiver has an empty reason or one longer than 4 096 bytes; it is refused. |
| `TAPEOUT-SIGNOFF-504` | error | signoff/waivers.json is not JSON with schema 1 and a waivers array, an entry is malformed, or the file cannot be written. |
| `TAPEOUT-SIGNOFF-505` | error | A waiver is refused: the profile marks the item not waivable because the program's precheck enforces it, or the item is not in the run. |
| `TAPEOUT-SIGNOFF-506` | error | No waiver has this id (unwaive), or a waiver with the same id already exists. |
| `TAPEOUT-SIGNOFF-550` | error | A sign-off run folder or report file cannot be written: creating the folder, writing the temporary file or renaming it failed; no partial report file is left. |
| `TAPEOUT-SIGNOFF-551` | error | A run id is empty, longer than 64 characters or has a character outside [0-9A-Za-z-] (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-552` | error | A results.json or latest.json file read back is larger than 256 MiB (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-553` | error | A results.json file read back is not valid JSON, has a schema other than 1, or has a field of the wrong type or out of its range; it is refused. |
| `TAPEOUT-SIGNOFF-554` | error | signoff/latest.json is not valid JSON, has a schema other than 1, or names an invalid run id; it is refused. |
| `TAPEOUT-SIGNOFF-555` | error | No free run id: the run folder name and its clash suffixes -2 to -999 are all taken. |
| `TAPEOUT-SIGNOFF-601` | error | A signoff subcommand got an unknown option, an option without its value, the wrong number of arguments, a -marker that is not a marker of the item, or waive without -reason. |
| `TAPEOUT-SIGNOFF-602` | error | The signoff command got more than 64 words, or a word longer than 4 096 bytes or holding a NUL byte (Q-TAPEOUT-63). |
| `TAPEOUT-SIGNOFF-603` | error | No sign-off run: latest.json names none, the run id has no results.json, or the run folder has no profile.json. |
| `TAPEOUT-SIGNOFF-604` | error | A sign-off run folder cannot be deleted. |
| `TAPEOUT-SIGNOFF-605` | warning | A sign-off run's profile.json, or its reports rewritten after a waiver change, could not be written; the results files may be stale. |
| `TAPEOUT-SIGNOFF-606` | error | signoff panel: the host has no Sign-off panel (hefesto-cli, scripts run headless); the desktop opens the panel (Q-TAPEOUT-324). |
<!-- END DIAGNOSTIC CODES -->
