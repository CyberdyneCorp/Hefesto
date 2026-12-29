# M13 decision table: plugins

The `m13-plugins` change (`openspec/changes/m13-plugins`, capabilities `plugin-api`, `plugin-sdk`, `plugin-packaging-and-distribution`, `plugin-security-and-platforms`) resolved the open questions the four capabilities cite and raised Q-PLUGIN-9 to Q-PLUGIN-28 in `docs/decisions/open-questions/PLUGIN.md` for the behaviours the specs left undecided. This table records what was decided, which design sections carry each decision, and which round and workstream implements it.

| Group | Count |
|---|---|
| Entries the specs cite, resolved by this plan: Q-PLUGIN-1, -2, -3, -5, -6, -7, -8 | 7 |
| Entry resolved before: Q-PLUGIN-4 (2026-11-07) | 1 |
| New entries raised by this plan: Q-PLUGIN-9 to -28 | 20 |
| Planning questions from the design's "Open Questions" | 0 |

**Status: approved 2026-12-06.** The user's standing rule of 2026-12-02 is to approve every proposed decision row with its recommended option; crafted-input limits are pre-approved with the recommended value (Q-PLUGIN-16). Each of the 27 entries carries `Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; ...)` and a `Resolution:` line in `open-questions/PLUGIN.md`. The 16 spec amendments the approved rows imply are ADDED requirements in the living specs (`skip_specs: true`). `check_milestone_readiness.py --milestone M13` reports no `plugin-*` entry.

Personal items are not decisions of this table and are not marked approved here:
- the counsel review of GPL plugins linking the Apache-2.0 SDK headers (Q-PLUGIN-5), joined to the M13 counsel review;
- the App Review inquiry (Q-PLUGIN-4, `docs/decisions/app-review-inquiry.md`), which decides only whether M14 turns on the curated switch;
- the release signing with the Developer ID certificate and the library-validation entitlement (Q-PLUGIN-3);
- generating and keeping the official catalog key (Q-PLUGIN-7); the official catalog stays disabled until it exists.

The Plugins board (task 17.1) is signed off by delegation under the user's rule of 2026-12-04 and recorded as delegated when it is drawn.

## Recommendation kinds

The **Kind** column is the entry's own `- Kind:` line. Every decision here is native behaviour: Magic has no plugin API, so the behaviour is identical with `magic-compat` ON and OFF, and no row needs a per-mode regression test pair (input-limit tests still run in both modes).
- **ambiguity**: the spec allowed more than one reading; the row picks one.
- **platform**: a Hefesto platform decision.

## Rounds and workstreams

Design D1 splits the change into rounds R1–R4; the workstreams are the sections of `tasks.md` (ownership table in design D3).
- **R1**: SCAFFOLD (2), ABI (3), SDK (4), MANIFEST (5), LOADER (6), PERM (7), CMD (8), IO (9), samples `hello-c`, `hello-cpp`, `rect-csv-io` and fixtures (10.1–10.4), GOLDEN (11.1–11.3).
- **R2**: THREAD and FAULT (12), SCRIPT (13), PANEL (14), OVERLAY (15), HARNESS (16), DESIGN (17), samples (10.5–10.7).
- **R3**: CHECK (18), PDKADAPT (19), PACKAGE (20), TOOL (21), PROJECT (22), samples (10.8–10.9).
- **R4**: CATALOG (23), SHELL (24), IPAD (25), DOCS (26), PERF (27), INTEGRATION exit (28).

## Entries the specs cite

| ID | Question | Kind | Approved option | Design sections | Implemented by | Status |
|---|---|---|---|---|---|---|
| Q-PLUGIN-1 | Stable C ABI versus a C++ API | ambiguity | (a) C ABI with `struct_size` versioning plus the header-only C++20 wrapper; wrapper-cost prototype on 10^7 tiles. | D5, D6, D16 | R1 ABI, SDK (4.5) | approved 2026-12-06: (a) |
| Q-PLUGIN-2 | Crash isolation for native plugins | platform | (a) in process with breadcrumbs and safe mode for 1.0; out-of-process host as a non-shipping spike. | D15 | R2 FAULT; R4 spike (28.4) | approved 2026-12-06: (a) |
| Q-PLUGIN-3 | macOS hardened runtime and library validation | platform | (a) disable library validation in the notarized app; plugin dylibs code-signed and checked before mapping; Ed25519 package signature as Hefesto's check. | D7, D17 | R3 PACKAGE (20.5); release signing is the user's | approved 2026-12-06: (a) |
| Q-PLUGIN-4 | User-installed script plugins on iPadOS | platform | resolved 2026-11-07: allowed by default, curated build switch as fallback. | D24 | R4 IPAD | resolved 2026-11-07 |
| Q-PLUGIN-5 | Plugin licensing and GPL plugins | ambiguity | (a) any licence; catalog shows SPDX; bundled plugins Apache-2.0-compatible, not GPL; counsel review stays a user item. | D2 | all rounds | approved 2026-12-06: (a) |
| Q-PLUGIN-6 | Expressiveness of declarative panels | ambiguity | (a) the fixed node set; `canvas` node only in API 1.1 if needed; native widgets rejected. | D20 | R2 PANEL | approved 2026-12-06: (a) |
| Q-PLUGIN-7 | Catalog governance and hosting | ambiguity | (c) official and federated catalogs; official disabled until enabled; key rotation and revocation list specified before any public catalog. | D17 | R4 CATALOG (23.2) | approved 2026-12-06: (c) |
| Q-PLUGIN-8 | `magic::` access from script plugins | ambiguity | (a) only through `hefesto::plugin::run_command`. | D19 | R2 SCRIPT | approved 2026-12-06: (a) |

## Entries raised by this plan

| ID | Question | Kind | Approved option | Spec (ADDED requirement) | Implemented by | Status |
|---|---|---|---|---|---|---|
| Q-PLUGIN-9 | API version before Desktop 1.0 | ambiguity | (a) 1.0 with `HF_API_PROVISIONAL 1` and a header build id until the M13 exit, then frozen as the ABI baseline. | plugin-api "Provisional API before Desktop 1.0" | R1 ABI (3.1); exit (28.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-10 | Loading native libraries and their dependencies | platform | (a) host `NativeLoader`; dependencies pre-resolved from ELF/Mach-O headers: plugin-local or system allow list, else `PLUGIN-LOAD-006`. | plugin-security-and-platforms "Native library dependency resolution" | R1 LOADER (6.4, 6.5) | approved 2026-12-06: (a) |
| Q-PLUGIN-11 | Which thread is the command thread | ambiguity | (a) the thread that owns the session's dispatcher. | plugin-api "Command thread identity" | R1 CMD (8.1) | approved 2026-12-06: (a) |
| Q-PLUGIN-12 | Plugin command argument syntax | ambiguity | (a) named `-name value` only, typed parsing, `PLUGIN-CMD-002` before any plugin call. | plugin-api "Plugin command arguments and results" | R1 CMD (8.2) | approved 2026-12-06: (a) |
| Q-PLUGIN-13 | Results and log lines | ambiguity | (a) Tcl-form results, shortest round-trip doubles, canonical log line with every argument in schema order. | plugin-api "Plugin command arguments and results" | R1 CMD (8.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-14 | `import` and `export` commands | ambiguity | (a) new native commands for plugin formats only, `-list`, `-cell`, atomic output via `<file>.hf-tmp`. | plugin-api "Import and export commands" | R1 IO (9.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-15 | Host byte streams | ambiguity | (a) read/seek/size and write-only streams; host caps 4 GiB import, 16 GiB export. | plugin-api "Import and export commands" | R1 IO (9.1) | approved 2026-12-06: (a) |
| Q-PLUGIN-16 | Input limits for manifests and plugin-provided values | platform | (a) the caps table (manifest, registrations, schema, strings, results, diagnostics, commands per callback). Pre-approved (input limits). | plugin-api "Plugin input limits" | R1 MANIFEST (5.3), CMD (8.4), IO (9.5) | approved 2026-12-06: (a) |
| Q-PLUGIN-17 | Diagnostic codes plugins emit | ambiguity | (a) `<PREFIX>-<WORD>-<nnn>`; others rewritten to `PLUGIN-DIAG-001`; origin recorded. | plugin-api "Diagnostics from plugins" | R1 ABI (3.4) | approved 2026-12-06: (a) |
| Q-PLUGIN-18 | Built-in commands a plugin may run | platform | (a) class table `read`/`mutate`/`file-write`/`denied`, default `mutate`, undo guard on `read`, enumeration test. | plugin-security-and-platforms "Built-in command classes for plugins" | R1 PERM (7.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-19 | Grant and state store; grants for development roots | ambiguity | (a) local unsynced `state.json`; development roots need developer mode, and in the CLI `--yes-permissions`. | plugin-security-and-platforms "Grant and state store" | R1 PERM (7.2), LOADER (6.6) | approved 2026-12-06: (a) |
| Q-PLUGIN-20 | The consecutive-error rule | ambiguity | (a) one counter per plugin, reset by any other status, re-enable allowed, not stored. | plugin-api "Fault counter and breadcrumbs" | R2 FAULT (12.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-21 | Crash breadcrumb file | platform | (a) 4 KiB mapped file written around each native callback; `plugin::last_breadcrumb()` for the operations change. | plugin-api "Fault counter and breadcrumbs" | R2 FAULT (12.4) | approved 2026-12-06: (a) |
| Q-PLUGIN-22 | Plugin management in the command language | ambiguity | (a) `plugin list/info/enable/disable/verify` command plus the argv mode; install/remove/update argv and GUI only; refused from plugins and sandboxed scripts. | plugin-packaging-and-distribution "Plugin command" | R1 LOADER (6.7); R3 PACKAGE (20.6) | approved 2026-12-06: (a) |
| Q-PLUGIN-23 | Desktop plugin manager screen | ambiguity | (a) Plugin Manager window from Options > Plugins…, consent, update-consent and crash sheets, developer-mode indicator; board in R2, signed off by delegation. | — (design-system bullet with the board) | R2 DESIGN (17.1); R4 SHELL (24.1–24.4) | approved 2026-12-06: (a) |
| Q-PLUGIN-24 | `.hfplugin` ZIP reading and writing | ambiguity | (a) strict in-core ZIP over zlib, central directory authoritative; reproducible writer. | plugin-packaging-and-distribution "Package archive rules" | R3 PACKAGE (20.1), TOOL (21.1) | approved 2026-12-06: (a) |
| Q-PLUGIN-25 | Source of SHA-256 and Ed25519 | platform | (a) the platform crypto module shared with updates (Q-TAPEOUT-154: `src/platform_crypto/`, libsodium on Linux, CryptoKit via a Swift shim on Apple) behind a `plugin::Crypto` adapter; signing in a separate header for the SDK tool; no core fallback. | plugin-packaging-and-distribution "Signature and digest providers" | R3 PACKAGE (20.2) | approved 2026-12-06: (a) |
| Q-PLUGIN-26 | Built-in plugins in Hefesto's builds | ambiguity | (a) none in Desktop 1.0; the static table tested with `hello-c` and `hello-cpp`. | plugin-security-and-platforms "Built-in plugin table" | R1 LOADER (6.8) | approved 2026-12-06: (a) |
| Q-PLUGIN-27 | Script plugin memory measurement | platform | (a) a Tcl allocation-accounting patch with per-plugin accounts; reset on excess. | plugin-security-and-platforms "Script plugin memory accounting" | R2 SCRIPT (13.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-28 | Snapshot paint query shape | ambiguity | (a) batched pull into the plugin's buffer, canonical tile order, own paint only. | plugin-api "Snapshot paint enumeration" | R1 IO (9.4) | approved 2026-12-06: (a) |

## Entries raised during round 1

| ID | Question | Kind | Approved option | Spec | Implemented by | Status |
|---|---|---|---|---|---|---|
| Q-PLUGIN-29 | Code of the wrapper's exception diagnostic | ambiguity | (a) `<PREFIX>-EXCEPTION-001`, severity error, text `what()` or `unknown exception`. | plugin-api "Stable C ABI" (ADDED scenario "Exception that is not a std::exception") | R1 SDK (4.2) | approved 2026-12-06: (a) |
| Q-PLUGIN-30 | `hf_str` layout and the struct-versioning rule | ambiguity | (a) `hf_str` is the one frozen exception: a two-field value type, never extended; rule 3 reads "except `hf_str`". | plugin-api "Stable C ABI" (rule 3; scenario "String value without struct_size") | R1 ABI (3.1) | approved 2026-12-06: (a) |
| Q-PLUGIN-31 | Units of logged `coord` arguments | ambiguity | (a) Internal units with the `i` suffix (`-x 20i`), which `cmd::parse_distance` reads back exactly whatever the session's units. | plugin-api "Plugin command arguments and results" | R1 CMD (8.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-32 | Command table of plugin commands | ambiguity | (a) The exact-name table (`cmd::kScriptClient`): never abbreviated, no registry change, Tcl errors always raise; `help` does not list them yet. | plugin-api "Plugin commands in the command API" | R1 CMD (8.1) | approved 2026-12-06: (a) |
| Q-PLUGIN-33 | Undo group for commands declared `mutates: false` | ambiguity | (a) Yes: every plugin command runs inside one undo group, rolled back on an error status, whatever it declares. | plugin-api "Plugin commands in the command API" | R1 CMD (8.4) | approved 2026-12-06: (a) |
| Q-PLUGIN-34 | Status `run_command` returns for a failed command | ambiguity | (a) A failed command `HF_E_INVALID_ARG`, an unknown command `HF_E_NOT_FOUND`, a refused class `HF_E_PERMISSION`; the diagnostics travel with the result. | plugin-api "Threading rules" | R1 CMD (8.1) | approved 2026-12-06: (a) |
| Q-PLUGIN-35 | Resolution of `layer` arguments | ambiguity | (a) Resolved like `paint` (unique prefix or alias), passed to the plugin and logged by its long name. | plugin-api "Plugin command arguments and results" | R1 CMD (8.2) | approved 2026-12-06: (a) |
| Q-PLUGIN-36 | Caps on format extensions and list nesting | platform | (a) 32 extensions per format (PLUGIN-IO-050 past it); list results nested at most 32 deep (PLUGIN-CMD-004 past it), each tested at and one past the cap in both magic-compat modes. | plugin-api "Plugin input limits" | R1 CMD (8.4), IO (9.5) | approved 2026-12-06: (a) |
| Q-PLUGIN-37 | Name rules for commands, arguments, formats and extensions | ambiguity | (a) Command and argument names `[a-z][a-z0-9_]{0,47}`; format names `[a-z][a-z0-9_-]{0,47}` after the prefix; extensions a dot plus 1-16 of `[a-z0-9_-]`. | plugin-api "Plugin commands in the command API" | R1 CMD (8.2), IO (9.2) | approved 2026-12-06: (a) |
| Q-PLUGIN-38 | What a snapshot holds | ambiguity | (a) The edit cell's hierarchy plus the selection; contacts listed from their home plane only; a split (non-Manhattan) tile reported as its bounding rectangle once per side. | plugin-api "Layout access" | R1 IO (9.4) | approved 2026-12-06: (a) |
| Q-PLUGIN-39 | Output of `import -list` and `export -list` | ambiguity | (a) One line per format, `<id>\t<name>\t<extensions>`, extensions space-separated, lines joined by newlines in the command result. | plugin-api "Import and export commands" | R1 IO (9.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-40 | How a plugin command's undo group is rolled back | platform | (a) A step mark taken before the call; success merges the steps since the mark into one labelled step (`UndoLog::merge_since`), failure merges, undoes and discards the redo entry (`discard_redo`), as the MCP undo-step tool already does. `undo/` is unchanged. | plugin-api "Plugin commands in the command API" | R1 CMD (8.4) | approved 2026-12-06: (a) |
| Q-PLUGIN-41 | Startup when the enabled set does not resolve | ambiguity | (a) The largest set that resolves, adding plugins in id order; one PLUGIN-DEP diagnostic per refused plugin. A dependent whose dependency is not active stays `verified` and gets PLUGIN-LOAD-004 naming it. | plugin-api "Plugin lifecycle" | R1 LOADER (6.2, 6.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-42 | The `plugin` command in a user's own script files | ambiguity | (a) Refused for every origin that may not reach the host (script, key, plugin, agent) with SCRIPT-SANDBOX-008; `-c` lines and typed lines may use it. | plugin-packaging-and-distribution "Plugin command" | R1 LOADER (6.7) | approved 2026-12-06: (a) |
| Q-PLUGIN-43 | Project folder of plugin file writes in hefesto-cli, and the output path of `export` | ambiguity | (a) The `--project` folder, else the working directory; the class table gains a 'last argument' target (`kTargetLastArg`) used by `export`, and `import -list` / `export -list` are `read`. | plugin-security-and-platforms "Built-in command classes for plugins" | R1 INTEGRATION (28.1) | approved 2026-12-06: (a) |
| Q-PLUGIN-44 | A struct_size that ends inside a field | ambiguity | (a) The host copies `struct_size` rounded down to a multiple of 8 (every boundary struct is 8-byte aligned); a cut field reads as its default. | plugin-api "Stable C ABI" | R1 INTEGRATION (28.1) | approved 2026-12-06: (a) |
| Q-PLUGIN-45 | `undo` and `redo` run by a plugin inside its own command | ambiguity | (a) `run_command` refuses `undo` and `redo` with `HF_E_PERMISSION` and PLUGIN-SEC-001 while a plugin callback is open or `run_command` is nested; a failure whose nested commands cleared the history (for example `load`) says that its edits could not be undone. | plugin-api "Plugin commands in the command API" | R1 CMD (8.4) | approved 2026-12-06: (a) |
| Q-PLUGIN-46 | What an exporter may run through `run_command` | ambiguity | (a) The exporter's run is a callback with its own budget of 1 000 000 commands and a read-only scope: only `read`-class commands are admitted (a misclassified read is rolled back with PLUGIN-SEC-005); every other command is refused with `HF_E_PERMISSION` and PLUGIN-SEC-001. | plugin-api "Importers and exporters", "Plugin input limits" | R1 IO (9.3) | approved 2026-12-06: (a) |
| Q-PLUGIN-47 | Thread of `snapshot_open` | platform | (a) `command-thread`: from another thread it returns `HF_E_WRONG_THREAD` with no side effect; the snapshot it returns, and every snapshot query, stays `any-thread`. | plugin-api "Threading rules", "Layout access" | R1 IO (9.4) | approved 2026-12-06: (a) |
| Q-PLUGIN-48 | Origin of plugin diagnostics before the core record has an origin field | platform | (a) The text starts with `plugin:<id>@<version>: ` wherever a record leaves the plugin area (load-time sink, command and importer/exporter results), through one function `plugin::diag::with_origin`. | plugin-api "Diagnostics from plugins" | R1 ABI (3.5) | approved 2026-12-06: (a) |
| Q-PLUGIN-49 | Row cap of the rect-csv-io sample | platform | (a) 500 000 rows on import and export (EXAMPLE-CSV-002 past it), tested at and one past the cap. | plugin-sdk "Sample plugins" | R1 SAMPLES (10.3) | approved 2026-12-06: (a) |

## Entries raised during round 2

Round 2 reserves Q-PLUGIN numbers per workstream so the parallel branches never collide: RUNTIME (THREAD and FAULT) 50–54, SCRIPT 55–59, PANEL and OVERLAY 60–64, HARNESS, DESIGN, GOLDEN and DECIDE 65–69. Each workstream records only its own rows; INTEGRATION appends the other ranges' rows here when the branches merge. The user's decision of 2026-12-15 approves every proposed row with its recommended option; no row of Q-PLUGIN-1 to -49 was still proposed. Personal items stay open (Q-PLUGIN-3, -4, -5, -7; see above).

| ID | Question | Kind | Approved option | Spec | Implemented by | Status |
|---|---|---|---|---|---|---|
| Q-PLUGIN-50 | Caps on posted commands and tasks | platform | (a) 10 000 waiting posted lines and 64 queued or running tasks per plugin; `HF_E_LIMIT` with PLUGIN-THR-002 / -003 past them; a posted line follows the `run_command` line rules. | plugin-api "Plugin input limits" | R2 RUNTIME (12.1, 12.2) | approved 2026-12-15: (a) |
| Q-PLUGIN-51 | Where an exporter runs, and what it may run | ambiguity | (a) Snapshot on the command thread, exporter on a worker, the command thread serving its `run_command` calls (read-only scope and budget kept); `snapshot_open` from the worker is `HF_E_WRONG_THREAD`. A script plugin's exporter stays on the command thread (integration). Review fix: the exporter runs on a delegate thread of its own, never a task worker. | plugin-api "Threading rules" | R2 RUNTIME (12.2), INTEGRATION (28.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-52 | When and how posted commands run | ambiguity | (a) Drained from the post-command update outside callbacks, nested `run_command` and replay; each a top-level, logged command with its own undo step; class checked when it runs; failures PLUGIN-THR-001; dropped with PLUGIN-THR-004 when the plugin stops (script plugins too, review fix). | plugin-api "Threading rules" | R2 RUNTIME (12.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-53 | Layout of the breadcrumb file | platform | (a) 256-byte header (`HFBC`, layout 1, `clean`) plus 15 slots of 256 bytes, one per open callback; the open record with the highest sequence names the crash. | plugin-api "Fault counter and breadcrumbs" | R2 RUNTIME (12.4) | approved 2026-12-15: (a) |
| Q-PLUGIN-54 | Which callbacks the fault counter counts, and how the disable happens | ambiguity | (a) Every callback (init, shutdown and tasks included); the disable happens between commands, takes dependents with it and is not stored. Script plugins too (review fix: counter reset on enable, init and shutdown counted). | plugin-api "Fault counter and breadcrumbs" | R2 RUNTIME (12.3) | approved 2026-12-15: (a) |
| Q-PLUGIN-55 | Script time-limit setting outside its range | platform | (a) 1-600 s: out of range clamped, not a whole number ignored (default 10 s), each with PLUGIN-SCR-004. | plugin-security-and-platforms "Script plugin sandbox" | R2 SCRIPT (13.4) | approved 2026-12-15: (a) |
| Q-PLUGIN-56 | Script memory-limit setting range | platform | (a) 16-16384 MiB: clamped, not a whole number ignored (default 512 MiB), each with PLUGIN-SCR-004. | plugin-security-and-platforms "Script plugin memory accounting" | R2 SCRIPT (13.3) | approved 2026-12-15: (a) |
| Q-PLUGIN-57 | Tcl form of script registrations and host errors | ambiguity | (a) `register_command name argspec body ?-help? ?-mutates?`, `register_importer|exporter id extensions body ?-name? ?-kind?`, `on_shutdown body`; a refused call is a Tcl error `hefesto::plugin::<cmd>: <HF_E_*>: <code> <text>`. | plugin-api "Script plugins" | R2 SCRIPT (13.2) | approved 2026-12-15: (a) |
| Q-PLUGIN-58 | Handles and large results in Tcl | platform | (a) Opaque handle words; `snapshot_paint` at most 1 000 000 rectangles and `istream_read` at most 16 MiB per call, PLUGIN-SCR-005 past them (review fix: `snapshot_paint` also at most memory limit / 512 bytes); streams and an exporter's snapshot borrowed for the callback. | plugin-api "Plugin input limits" | R2 SCRIPT (13.2), INTEGRATION (28.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-59 | Registrations when a script plugin's init runs again | ambiguity | (a) A memory reset keeps and re-binds the registrations; a second failure answers `HF_E_STATE` with PLUGIN-SCR-008; a developer reload is shutdown plus init. | plugin-security-and-platforms "Script plugin memory accounting" | R2 SCRIPT (13.3) | approved 2026-12-15: (a) |
| Q-PLUGIN-60 | Secondary caps of a panel tree | platform | (a) 1024 variables, 256 columns, 256 choice values of 64 bytes; per tree 100 000 table cells, 16 000 000 plot points, 64 MiB of images; Q-PLUGIN-16 string caps; PLUGIN-PANEL-002 past a cap. | plugin-api "Plugin input limits" | R2 PANEL (14.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-61 | Binary image payloads in hf_value | ambiguity | (a) STRING values under the image keys `rgba` and `png` only, read as raw bytes, length-capped. | plugin-api "Panels and views" | R2 PANEL (14.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-62 | Overlay dataset caps | platform | (a) 64 datasets per plugin; per dataset 4 194 304 points, 4096 polygon vertices, 1024 time steps, 16 777 216 samples, 4 KiB strings; PLUGIN-OVL-002 past a cap. | plugin-api "Plugin input limits" | R2 OVERLAY (15.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-63 | How a panel button's command uses panel variables | ambiguity | (a) The host substitutes `$name` of a declared variable with its value as one Tcl word; an undeclared `$name` is refused at registration (PLUGIN-PANEL-001). Review fix: vertical tab and form feed quoted too. | plugin-api "Panels and views" | R2 PANEL (14.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-64 | Panel updates: replace and set semantics | ambiguity | (a) Replace resets values to the new tree's; `set` is all or nothing (PLUGIN-PANEL-003 / -001); plugin updates post no callback. | plugin-api "Panels and views" | R2 PANEL (14.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-65 | How the test harness hosts a test file | platform | (a) One in-process `hefesto-cli` session per test file in a fresh copy of its folder; the plugin in installed form plus its dependencies (`--plugin <id>`, `--plugin-path` roots); grants = declared permissions unless `--yes-permissions`. | plugin-sdk "Test harness sessions" (ADDED) | R2 HARNESS (16.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-66 | What expect_layout_equal and expect_diagnostics compare | ambiguity | (a) `.mag` byte for byte except the `timestamp` line, first differing line printed; golden JSON Lines compared member by member in order with equal counts; expect_error by Tcl error or emitted code. | plugin-sdk "Test harness sessions" (ADDED) | R2 HARNESS (16.1) | approved 2026-12-15: (a) |
| Q-PLUGIN-67 | The engine of --fuzz-importer | platform | (a) A time-bounded mutation loop through the harness's session (`import`), batches in fresh sessions, deterministic per seed; failures are crashes, sanitizer reports, hangs. | plugin-sdk "Test harness sessions" (ADDED) | R2 HARNESS (16.2) | approved 2026-12-15: (a) |
| Q-PLUGIN-68 | What --sanitize does in a build without sanitizers | platform | (a) Runs in a sanitizer build, else re-executes `hefesto-plugin-test-sanitize` next to it, else exits 2 naming the missing build. | plugin-sdk "Test harness sessions" (ADDED) | R2 HARNESS (16.2) | approved 2026-12-15: (a) |

## Entries raised after round 2

Raised by fixes after the round-2 merge. The user's standing rule of 2026-12-02 approves each row with its recommended option; crafted-input limits are pre-approved at the recommended value.

| ID | Question | Kind | Approved option | Spec | Implemented by | Status |
|---|---|---|---|---|---|---|
| Q-PLUGIN-69 | One command that allocates past a script plugin's memory limit | platform | (a) While an account with a limit is current, `lrepeat`, `string repeat`, `format` and `binary format` estimate their result from their words; past the bytes left under the limit they allocate nothing, fail, and mark the account exceeded (call fails with `plugin memory limit exceeded`, interpreter reset); compile procedures dropped; safe children wrapped too. | plugin-security-and-platforms "Script plugin memory accounting" (sentence and scenario flagged for the spec team) | SCRIPT fix (`fuzz_plugin_script_api` OOM) | approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation) |
