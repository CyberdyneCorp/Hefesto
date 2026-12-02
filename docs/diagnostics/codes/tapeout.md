# Diagnostic codes: tapeout area

Codes `TAPEOUT-<TOPIC>-<NNN>` emitted by `src/core/src/tapeout/`, the M13
tapeout area shared by four changes: `m13-tapeout-fill` (fill and density),
`m13-tapeout-sealring` (seal rings), `m13-tapeout-signoff` (the sign-off
checklist) and `m13-tapeout-shuttle` (shuttle packages). Conventions and the
renderings are described in [../codes.md](../codes.md).

The area's table is assembled by `src/core/src/tapeout/codes.cpp` from one
fragment per change, each included only when it exists
(`openspec/changes/m13-tapeout-signoff/design.md` D3,
`openspec/changes/m13-tapeout-shuttle/design.md` D3). The rows are sorted
while compiling (`src/core/src/diag/sorted_codes.hpp`):

| Fragment | Topics | Owner |
|---|---|---|
| `src/core/src/tapeout/fill/codes.inc` | `TAPEOUT-FILLGEN-*`, `TAPEOUT-DENSITY-*` | `m13-tapeout-fill` |
| `src/core/src/tapeout/sealring/codes.inc` | `TAPEOUT-SEALRING-*` | `m13-tapeout-sealring` |
| `src/core/src/tapeout/signoff/codes.inc` | `TAPEOUT-SIGNOFF-*` | `m13-tapeout-signoff` |
| `src/core/src/tapeout/shuttle/codes.inc` | `TAPEOUT-SHUTTLE-*` | `m13-tapeout-shuttle` |

This document has one section per change; each change edits only its own
section (and regenerates the table at the end). Until a workstream lands its
part, the commands and area-contract functions of the four changes report
`CORE-NOTIMPL-011` ([../codes.md](../codes.md)), retired at the M13 exit.

## Sign-off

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
| `TAPEOUT-SIGNOFF-004` | Schema error: names the JSON path, e.g. `checks[2].severity: expected "blocking" or "warning"`. |
| `TAPEOUT-SIGNOFF-005` | `variables` of a deck item sets `input`, `report` or `topcell`: `check klayout:drc sets reserved -rd variable input`. |
| `TAPEOUT-SIGNOFF-006` | An `-rd` name outside `[A-Za-z_][A-Za-z0-9_]*`, or a value with NUL, CR or LF. |
| `TAPEOUT-SIGNOFF-007` | A check id appears twice, or a `klayout:` item has no `deck`. |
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
| `TAPEOUT-SIGNOFF-101` | More than 1 000 000 structures (Q-TAPEOUT-63); exactly 1 000 000 is read. |
| `TAPEOUT-SIGNOFF-102` | A structure or reference name longer than 65 535 bytes (Q-TAPEOUT-63); a GDS string record holds at most 65 531, so only OASIS reaches it. |
| `TAPEOUT-SIGNOFF-103` | Item message `<n> more offenders not listed (<k> listed)`: past 100 000 offenders per item the rest are counted (`unlisted_markers`). |
| `TAPEOUT-SIGNOFF-104` | The OASIS input cannot be decoded (either pass); the decoder's code and text follow. |
| `TAPEOUT-SIGNOFF-106` | Top-cell item note `Reference cycle <parent> -> <child>`: the closing reference is left out of the bounding boxes. |
| `TAPEOUT-SIGNOFF-107` | Top-cell item note `Structure <name> is referenced but not defined`. |
| `TAPEOUT-SIGNOFF-110` | `No top-level structure found` or `Found <n> top-level structures: <names>`. |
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
| `TAPEOUT-SIGNOFF-553` | `results.json` read back is not JSON, has `schema` other than 1, or a field of the wrong type. |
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

```sh
hefesto-cli --diagnostic-codes=tapeout
```

The unit test `each area's code table matches its document and prefix`
fails when the two disagree.

<!-- BEGIN DIAGNOSTIC CODES (generated by `hefesto-cli --diagnostic-codes=tapeout`) -->
| Code | Default severity | Meaning |
|---|---|---|
| `TAPEOUT-SIGNOFF-001` | error | Unknown checklist profile: no generic profile, program profile or profile file has this id; no run is started. |
| `TAPEOUT-SIGNOFF-002` | error | A checklist profile file is larger than 4 MiB (Q-TAPEOUT-63); the profile is refused. |
| `TAPEOUT-SIGNOFF-003` | error | A checklist profile file is not valid JSON, or nests arrays and objects deeper than 64 levels; the profile is refused. |
| `TAPEOUT-SIGNOFF-004` | error | A checklist profile does not follow the profile schema (a missing or empty required field, a field of the wrong type, or an unknown enumeration value); the profile is refused. |
| `TAPEOUT-SIGNOFF-005` | error | A deck item of a checklist profile sets a reserved -rd variable (input, report or topcell; Q-TAPEOUT-61); the profile is refused. |
| `TAPEOUT-SIGNOFF-006` | error | A deck item of a checklist profile has an -rd variable name outside [A-Za-z_][A-Za-z0-9_]* or a value with a NUL or line break; the profile is refused. |
| `TAPEOUT-SIGNOFF-007` | error | A checklist profile repeats a check id, or a KLayout deck item has no deck path; the profile is refused. |
| `TAPEOUT-SIGNOFF-010` | info | not run: <id> failed. A blocking failure of the top-cell, top-name or units-origin item stops the run, so this later item was not run. |
| `TAPEOUT-SIGNOFF-011` | warning | The sign-off run was cancelled before this item; the run is recorded as incomplete and never counts as the current run. |
| `TAPEOUT-SIGNOFF-012` | info | This check is not available in this build (no evaluator or provider is registered for it); the item is not-run. |
| `TAPEOUT-SIGNOFF-013` | error | The sign-off input file cannot be read, so its SHA-256 (the run key) cannot be computed; no run is started. |
| `TAPEOUT-SIGNOFF-014` | error | The decompressed stream of a .gds.gz sign-off input is corrupt or over the gzip limits, so its decompressed SHA-256 cannot be recorded; no run is started. |
| `TAPEOUT-SIGNOFF-100` | error | The GDS stream is malformed for the sign-off structural pass (an element outside a structure, a missing ENDEL or ENDSTR, or no ENDLIB). |
| `TAPEOUT-SIGNOFF-101` | error | The input has more than 1 000 000 structures, the limit of the sign-off structural pass. |
| `TAPEOUT-SIGNOFF-102` | error | A structure name is longer than 65 535 bytes, the limit of the sign-off structural pass. |
| `TAPEOUT-SIGNOFF-103` | warning | A sign-off item has more than 100 000 offenders; the rest are counted, not listed. |
| `TAPEOUT-SIGNOFF-104` | error | The OASIS input cannot be decoded for the sign-off structural pass. |
| `TAPEOUT-SIGNOFF-106` | warning | The structure hierarchy has a reference cycle; the closing reference is left out of the bounding boxes. |
| `TAPEOUT-SIGNOFF-107` | warning | A structure is referenced but never defined. |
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
| `TAPEOUT-SIGNOFF-140` | error | The profile requires fill and no fill cell is placed in the top cell. |
| `TAPEOUT-SIGNOFF-141` | warning | Fill freshness is unknown because no fill provider is registered. |
| `TAPEOUT-SIGNOFF-142` | error | The profile requires a seal ring and none is found on the records. |
| `TAPEOUT-SIGNOFF-143` | info | A record-based presence check found its fill or seal ring cell. |
| `TAPEOUT-SIGNOFF-550` | error | A sign-off run folder or report file cannot be written: creating the folder, writing the temporary file or renaming it failed; no partial report file is left. |
| `TAPEOUT-SIGNOFF-551` | error | A run id is empty, longer than 64 characters or has a character outside [0-9A-Za-z-] (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-552` | error | A results.json or latest.json file read back is larger than 256 MiB (Q-TAPEOUT-63); it is refused. |
| `TAPEOUT-SIGNOFF-553` | error | A results.json file read back is not valid JSON, has a schema other than 1, or has a field of the wrong type; it is refused. |
| `TAPEOUT-SIGNOFF-554` | error | signoff/latest.json is not valid JSON, has a schema other than 1, or names an invalid run id; it is refused. |
| `TAPEOUT-SIGNOFF-555` | error | No free run id: the run folder name and its clash suffixes -2 to -999 are all taken. |
<!-- END DIAGNOSTIC CODES -->
