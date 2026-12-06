# Diagnostic codes: ops area

Codes `OPS-<SUB>-<NNN>` emitted by `src/core/src/ops/` (M13 operations:
consent, crash reports, telemetry, updates, system requirements, network
endpoints, new projects and templates, tutorials and command help;
`openspec/changes/m13-operations` design D3, Q-TAPEOUT-125). Conventions and
the renderings are described in [../codes.md](../codes.md).

The table is assembled by `src/core/src/ops/codes.cpp` from one fragment per
module, each compiled in only once it exists. The rows are sorted while
compiling (`src/core/src/diag/sorted_codes.hpp`):

| Fragment | Codes | Owner |
|---|---|---|
| `src/core/src/ops/codes.cpp` | `OPS-NOTIMPL-001` | SCAFFOLD |
| `src/core/src/ops/consent/codes.inc` | `OPS-CONSENT-*` | CONSENT |
| `src/core/src/ops/crash/codes.inc` | `OPS-CRASH-*` | CRASH |
| `src/core/src/ops/telemetry/codes.inc` | `OPS-TELEMETRY-*` | TELEMETRY |
| `src/core/src/ops/update/codes.inc` | `OPS-UPDATE-*` | UPDATE |
| `src/core/src/ops/sysreq/codes.inc` | `OPS-SYSREQ-*` | SYSREQ |
| `src/core/src/ops/net/codes.inc` | `OPS-NET-*` | NET |
| `src/core/src/ops/project/codes.inc` | `OPS-PROJECT-*` | PROJECT |
| `src/core/src/ops/templates/codes.inc` | `OPS-TEMPLATE-*` | PROJECT |
| `src/core/src/ops/tutorial/codes.inc` | `OPS-TUTORIAL-*` | TUTORIAL |
| `src/core/src/ops/help/codes.inc` | `OPS-HELP-*` | HELP |

Each workstream edits only its own section below. Every input limit of the
operations code (spec `hefesto-product-operations` "Operations input
limits", design D18) applies with `magic-compat` ON and OFF, and its code
names the limit.

## NOTIMPL

- `OPS-NOTIMPL-001`: a command (`project`, `telemetry`), a `hefesto-cli` flag
  (`--new-project`, `--telemetry`, `--check-system`) or a subcommand
  (`crashreport send`) declared by the scaffold before its workstream landed
  it. The CLI flags exit with status 2. Retired at the change's exit (design
  D22).

## CONSENT

Settings `privacy.crash-reports`, `privacy.telemetry`, `updates.check` and
`updates.channel` (Q-TAPEOUT-126, -127; `ops/consent/`).

- `OPS-CONSENT-001`: an operations setting set in a project file, the PDK
  startup data or on the command line (`--setting`). Only the user
  preferences set these settings; the value is ignored. Hefesto-only: the
  `magic` console format drops it.
- `OPS-CONSENT-002`: a value outside the setting's allowed set, in the user
  preferences or the site file; the default, or the site's restriction, is
  used.
- `OPS-CONSENT-003`: `<app state>/ops/first-launch.json` is unreadable or
  malformed. The Privacy and updates sheet counts as not answered, so no
  network request is made until it is answered again.
- `OPS-CONSENT-004`: the site (administrator) settings file
  (`/Library/Application Support/Hefesto/site.json` on macOS,
  `/etc/hefesto/site.json` elsewhere) is not a JSON object of strings or is
  larger than 64 KiB. Every operations setting is restricted (crash reports
  `never`, telemetry and update checks `off`, channel `stable`) until it is
  fixed.

## CRASH

Crash records and reports (Q-TAPEOUT-128..132, -153; `ops/crash/`,
`src/platform_ops/crash/`).

- `OPS-CRASH-001`: a raw record in `CrashReports/pending/` is not exactly
  16384 bytes. It is deleted at the next launch.
- `OPS-CRASH-002`: a raw record does not start with the record magic. It is
  deleted.
- `OPS-CRASH-003`: a raw record has an unsupported version, an unknown
  process kind, or a count over its table (128 frames, 64 modules, 32
  codes). It is deleted.
- `OPS-CRASH-004`: the report built from a record would be larger than
  256 KiB. No report is written; the raw record is kept for one more launch.
- `OPS-CRASH-005`: `crashreport show|send|delete` names an id that is not a
  pending report.
- `OPS-CRASH-006`: more than 20 reports are pending; the oldest are deleted.
- `OPS-CRASH-007`: `sent.log` was larger than 1 MiB after the 90-day pruning
  and was truncated to its newest lines.
- `OPS-CRASH-008`: the crash report folder cannot be read or written.
- `OPS-CRASH-009`: a `crashreport` or `--crash-reports` usage error.

## TELEMETRY

Telemetry records and the queue (Q-TAPEOUT-133, -134; `ops/telemetry/`,
round 2). No codes yet; `telemetry` and `--telemetry` answer
`OPS-NOTIMPL-001`.

## UPDATE

Update manifests, verification and policy (Q-TAPEOUT-136..139, -153;
`ops/update/`).

- `OPS-UPDATE-001`: the manifest is larger than 64 KiB. Reading stops at the
  limit; no update is offered.
- `OPS-UPDATE-002`: the signature file is larger than 512 bytes or is not one
  line `<key id> <base64 signature>` (an optional final newline is allowed;
  the signature decodes to 64 bytes).
- `OPS-UPDATE-003`: the signature's key id is not in this build's key ring
  (release keys from `assets/ops/release-keys.json`; the TEST ONLY key only
  with `HEFESTO_OPS_TEST_KEYS=ON`).
- `OPS-UPDATE-004`: the Ed25519 signature does not verify over the exact
  manifest bytes. The manifest is refused before it is parsed (scenario
  "Manifest altered after signing").
- `OPS-UPDATE-005`: the verified manifest is not valid JSON or nests deeper
  than 8 levels.
- `OPS-UPDATE-006`: the verified manifest lists more than 32 artifacts.
- `OPS-UPDATE-007`: the verified manifest breaks the `hefesto-update/1`
  schema: a missing, extra or mistyped field; a URL that is not https; a
  version that is not SemVer 2.0; a `published` time that is not
  `YYYY-MM-DDTHH:MM:SSZ`; an unknown platform or kind; a size of 0; a
  SHA-256 that is not 64 lower-case hexadecimal digits; a `key_id` that
  differs from the signature's.
- `OPS-UPDATE-008`: the manifest's version is not newer than the installed
  version (scenario "Rollback refused").
- `OPS-UPDATE-009`: the manifest was published before the last accepted
  manifest of its channel (`<app state>/ops/update-state.json`; freeze).
- `OPS-UPDATE-010`: the manifest has no artifact for this platform,
  architecture and package kind, or this OS is older than its minimum.
- `OPS-UPDATE-011`: a downloaded artifact does not have the signed size and
  SHA-256 (scenario "Tampered update"); it is discarded.
- `OPS-UPDATE-012`: this build has no Ed25519/SHA-256 service
  (`src/platform_crypto`), so no manifest can be verified.
- `OPS-UPDATE-013`: an `updates` or `--check-updates` usage error. The command is
  `updates`, not `update`: Magic's `update` abbreviates `updatedisplay`, which
  keeps that meaning.
- `OPS-UPDATE-014`: `<app state>/ops/update-state.json` is malformed; it is
  treated as empty.
- `OPS-UPDATE-015`: the manifest's `channel` is not the requested channel.

## SYSREQ

System requirements (Q-TAPEOUT-146; `ops/sysreq/`, round 2). No codes yet;
`--check-system` answers `OPS-NOTIMPL-001`.

## NET

Endpoints and transport (Q-TAPEOUT-135, -153; `ops/net/`).

- `OPS-NET-001`: an endpoint URL (`ops.crash-endpoint`,
  `ops.telemetry-endpoint`, `updates.feed-url`) is refused: not https,
  longer than 2048 bytes, with user information, with a space or control
  character, or, in a test build (`HEFESTO_OPS_TEST=ON`), a host that is not
  `127.0.0.1`, `[::1]` or `localhost` (plain http is accepted for those).
- `OPS-NET-002`: the endpoint is empty in this build and in the settings;
  nothing is sent, whatever the consent.

## PROJECT

`project new` and `--new-project` (Q-TAPEOUT-147; `ops/project/`). Owned by
the PROJECT workstream.

## TEMPLATE

Templates (Q-TAPEOUT-148, -149; `ops/templates/`). Owned by the PROJECT
workstream.

## TUTORIAL

Tutorials (Q-TAPEOUT-151; `ops/tutorial/`, round 3). No codes yet.

## HELP

Command help (Q-TAPEOUT-152; `ops/help/`, rounds 2 and 3). No codes yet.

## Table

The table below is generated; regenerate it with
`hefesto-cli --diagnostic-codes=ops` after a code changes.

<!-- BEGIN DIAGNOSTIC CODES (generated by `hefesto-cli --diagnostic-codes=ops`) -->
| Code | Default severity | Meaning |
|---|---|---|
| `OPS-CONSENT-001` | warning | An operations setting (privacy.*, updates.*, ops.*-endpoint) is set in a project file or on the command line; only the user preferences set it, so the value is ignored. |
| `OPS-CONSENT-002` | warning | An operations setting has a value outside its allowed set; the default (or the site restriction) is used. |
| `OPS-CONSENT-003` | warning | The first-launch state file is unreadable or malformed; the Privacy and updates sheet counts as not answered and no network request is made. |
| `OPS-CONSENT-004` | warning | The site (administrator) settings file is malformed or larger than 64 KiB; every operations setting is restricted to never/off until it is fixed. |
| `OPS-CRASH-001` | warning | A crash raw record is not exactly 16384 bytes (limit: the fixed record size); it is discarded. |
| `OPS-CRASH-002` | warning | A crash raw record does not start with the record magic; it is discarded. |
| `OPS-CRASH-003` | warning | A crash raw record has an unsupported version, process or count (over 128 frames, 64 modules or 32 codes); it is discarded. |
| `OPS-CRASH-004` | warning | A crash report would be larger than 256 KiB (limit: crash report JSON); it is not written and the raw record is kept for one more launch. |
| `OPS-CRASH-005` | error | No pending crash report has this id (ids are 32 lower-case hexadecimal digits). |
| `OPS-CRASH-006` | info | More than 20 crash reports are pending (limit: pending reports); the oldest are deleted. |
| `OPS-CRASH-007` | warning | The sent-report log is larger than 1 MiB (limit: sent-report log); it is pruned to 90 days and then truncated to its newest lines. |
| `OPS-CRASH-008` | error | The crash report folder cannot be read or written. |
| `OPS-CRASH-009` | error | Usage: crashreport list | show <id> | send <id> | delete <id>|all. |
| `OPS-NET-001` | error | An operations endpoint URL is refused: not https, longer than 2048 bytes (limit: endpoint URL), with user information, or, in a test build, a host that is not a loopback address. |
| `OPS-NET-002` | info | The operations endpoint is empty in this build and settings; nothing is sent. |
| `OPS-NOTIMPL-001` | error | Not implemented yet: an operations command, command-line flag or function declared by the m13-operations scaffold before its workstream landed it (retired at the change's exit). |
| `OPS-UPDATE-001` | error | The update manifest is larger than 64 KiB (limit: update manifest); it is refused and no update is offered. |
| `OPS-UPDATE-002` | error | The update signature file is larger than 512 bytes (limit: signature file) or is not one line `<key id> <base64 Ed25519 signature>`; the manifest is refused. |
| `OPS-UPDATE-003` | error | The update signature names a key id that is not in this build's key ring; the manifest is refused. |
| `OPS-UPDATE-004` | error | The update signature does not verify over the manifest bytes; the manifest is refused before it is parsed. |
| `OPS-UPDATE-005` | error | The update manifest is not valid JSON or nests deeper than 8 levels (limit: update manifest JSON depth); it is refused. |
| `OPS-UPDATE-006` | error | The update manifest lists more than 32 artifacts (limit: update manifest artifacts); it is refused. |
| `OPS-UPDATE-007` | error | The update manifest breaks the hefesto-update/1 schema (a missing or extra field, a non-https URL, a version that is not SemVer 2.0, an unknown platform or kind, a size of 0, a SHA-256 that is not 64 hexadecimal digits); it is refused. |
| `OPS-UPDATE-008` | info | No update: the manifest's version is not newer than the installed version (rollback refused). |
| `OPS-UPDATE-009` | warning | The update manifest was published before the last accepted manifest of its channel (freeze refused); no update is offered. |
| `OPS-UPDATE-010` | info | No update for this computer: the manifest has no artifact for this platform, architecture and package kind, or the OS is older than its minimum. |
| `OPS-UPDATE-011` | error | The downloaded update does not match the signed size or SHA-256 (tampered update); it is discarded. |
| `OPS-UPDATE-012` | error | This build has no signature verification service; update manifests cannot be verified and are refused. |
| `OPS-UPDATE-013` | error | Usage: updates check [<manifest file>] | status | channel [stable|beta]. |
| `OPS-UPDATE-014` | warning | The update state file is unreadable or malformed; freshness is checked against no earlier manifest. |
| `OPS-UPDATE-015` | error | The update manifest is for another channel than the one requested; it is refused. |
<!-- END DIAGNOSTIC CODES -->
