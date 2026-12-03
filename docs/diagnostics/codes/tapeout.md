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
| `src/core/src/tapeout/fill/codes.inc` | `TAPEOUT-FILL-*` | `m13-tapeout-fill` |
| `src/core/src/tapeout/sealring/codes.inc` | `TAPEOUT-SEALRING-*` | `m13-tapeout-sealring` |
| `src/core/src/tapeout/signoff/codes.inc` | `TAPEOUT-SIGNOFF-*` | `m13-tapeout-signoff` |
| `src/core/src/tapeout/shuttle/codes.inc` | `TAPEOUT-SHUTTLE-*` | `m13-tapeout-shuttle` |

Each change edits only its own section below. Until a workstream lands its
part, a command or function the four changes declared reports the shared
core code `CORE-NOTIMPL-011` ([../codes.md](../codes.md)), retired at the M13
exit.

## FILL

Codes of fill generation and density checks (`tapeout/fill/`; change
`m13-tapeout-fill`). None yet.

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

Codes of the sign-off checklist (`tapeout/signoff/`; change
`m13-tapeout-signoff`). None yet.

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
<!-- END DIAGNOSTIC CODES -->
