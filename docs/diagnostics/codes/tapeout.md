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

Codes of seal-ring generation (`tapeout/sealring/`; change
`m13-tapeout-sealring`). None yet.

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
  profile id or alias, slot name, check id or package path; or, from a
  source, `profile id "<id>" is already defined by <location>` (the later
  file is skipped).
- `TAPEOUT-SHUTTLE-111`: `profile member /top: exactly one of literal,
  pattern and from_field is required`, or `top rule: <what>` for an empty
  name.
- `TAPEOUT-SHUTTLE-112` (warning): `project profile limit exceeded: <n>
  files in <dir>, only the first 64 are read` (file-name order), reported
  once.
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

### Metadata

Codes of the `info.yaml` and `doc/info.json` readers and validators
(`tapeout/shuttle/meta/`; owner META). Documented here by META when it
lands.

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
| `TAPEOUT-SHUTTLE-110` | error | A program profile repeats an id, alias, slot name, check id or package path. |
| `TAPEOUT-SHUTTLE-111` | error | The top rule of a program profile has none or more than one of the forms literal, pattern and from_field, or an empty name. |
| `TAPEOUT-SHUTTLE-112` | warning | The project profile folder holds more than the project profile limit (64 files); the files after the first 64 are ignored. |
| `TAPEOUT-SHUTTLE-113` | error | No available program profile has this id or alias. |
| `TAPEOUT-SHUTTLE-114` | error | A project profile file cannot be read; it is skipped. |
| `TAPEOUT-SHUTTLE-115` | error | The profile has no Tiny Tapeout pin template for the project's PDK and tiles. |
| `TAPEOUT-SHUTTLE-116` | warning | An alias of a program profile names another profile's id or an alias already taken; the alias is ignored. |
<!-- END DIAGNOSTIC CODES -->
