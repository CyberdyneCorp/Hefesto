# Diagnostic codes: plugin area

Codes `PLUGIN-<GROUP>-<NNN>` emitted by `src/core/src/plugin/` (plugins and
their host; capabilities `plugin-api`, `plugin-sdk`,
`plugin-packaging-and-distribution`, `plugin-security-and-platforms`;
`openspec/changes/m13-plugins/design.md` D3, D12). Conventions and the
renderings are described in [../codes.md](../codes.md).

Each code group has one owning workstream, which declares its rows in its
module's fragment `src/core/src/plugin/<module>/codes.inc` (assembled by
`plugin/codes.cpp`) and adds its notes to its section below. Until a
workstream lands its part, the host functions and commands it owns report
`CORE-NOTIMPL-014` ([../codes.md](../codes.md)), retired at the change's exit.

Diagnostics that a plugin emits itself carry the plugin's own codes
(`<PREFIX>-<WORD>-<nnn>`, with `<PREFIX>` its manifest prefix upper-cased)
and the origin `plugin:<id>@<version>`; they are not listed here. A plugin
code that does not follow that form is recorded as `PLUGIN-DIAG-001`.

## Groups

### LOAD: loading (ABI: 001-003; LOADER: 004-099 registry, 100-199 loader)

- `PLUGIN-LOAD-001`: the API version check of Requirement "API versioning"
  against the manifest's `api.major` and `api.minorMin`, with the exact text
  `plugin requires API <M>.<m> or later; this Hefesto provides <M>.<n>`, or,
  while the API is provisional (Q-PLUGIN-9), the build-id check after
  `hf_plugin_entry`: `Plugin built from another provisional header: plugin
  build id 0x<16 hex>, this Hefesto 0x<16 hex> (provisional API 1.0; rebuild
  the plugin)`. No plugin callback runs after a refusal.
- `PLUGIN-LOAD-002`: `hf_plugin_entry` returned an error status.
- `PLUGIN-LOAD-003`: the `hf_plugin_api` the plugin filled is shorter than
  the API 1.0 size (56 bytes on the 64-bit platforms).

LOADER (registry, 004-099; Requirements "Plugin lifecycle", "Discovery
locations", "Grant and state store", "Native plugin hardening on desktop"):

- `PLUGIN-LOAD-004`: a plugin was skipped because a dependency is not active
  (its init failed, or it was not loaded); the plugin stays `verified`, the
  text names the dependency, and startup continues.
- `PLUGIN-LOAD-005`: a plugin's `init` returned an error status; the plugin
  is `failed`, its registrations are removed, and its own diagnostics follow.
- `PLUGIN-LOAD-006`: Q-PLUGIN-10. A native library's dependency is neither a
  file in the plugin's `bin/<platform>/` nor on the system allow list
  (`src/core/src/plugin/loader/system_libs.cpp`: glibc, libstdc++, libgcc_s
  and libm sonames on Linux; `/usr/lib/` and `/System/Library/` on macOS), a
  run path is not the library's own directory (`$ORIGIN`, `@loader_path`), or
  a path uses `@executable_path`. Nothing is mapped.
- `PLUGIN-LOAD-007`: an unsigned plugin (round 1: every plugin of a user,
  system or extra root) was not loaded because developer mode is off.
- `PLUGIN-LOAD-008` (info): safe mode; no third-party plugin is loaded
  (built-ins, which are app code, still load).
- `PLUGIN-LOAD-009`: `plugin info|enable|disable` or `--plugin` names an id
  that is not installed.
- `PLUGIN-LOAD-010`: a native plugin's `platforms` does not include this
  platform.
- `PLUGIN-LOAD-011` (warning): `plugin.json` lies in an `<id>/<version>/`
  directory whose names differ from its `id` and `version`.
- `PLUGIN-LOAD-012`: another active plugin already uses the prefix.
- `PLUGIN-LOAD-014`: the request cannot be served in this state (a session
  without a plugin runtime).
- `PLUGIN-LOAD-016` (warning): a plugin was disabled because a plugin it
  depends on was disabled.
- `PLUGIN-LOAD-017` (warning): desktop developer mode granted a
  development-root plugin its declared permissions without a consent sheet
  (design D13; removed when the consent sheet lands).
- `PLUGIN-LOAD-018`: a plugin of manifest kind `script` on a host without a
  script-plugin factory (`registry::Services::script_factory` empty): `<id>
  <version> is a script plugin; script plugins are not available on this
  host`; the plugin is `failed` (round 2; the SCRIPT workstream installs the
  factory).

LOADER (loader, 100-199; Requirement "Native library dependency
resolution"):

- `PLUGIN-LOAD-101`: the file is not a 64-bit little-endian ELF or 64-bit
  Mach-O library (thin, or a universal file with an arm64 slice), or a header
  structure lies outside the file.
- `PLUGIN-LOAD-102`: the host could not map a library (the system's reason,
  e.g. `dlerror()`), or the path was not absolute.
- `PLUGIN-LOAD-103`: the library exports no `hf_plugin_entry`.
- `PLUGIN-LOAD-104`: this host loads no native code (no `NativeLoader`, as on
  iPadOS).
- `PLUGIN-LOAD-105`: a dependency-reader cap: 64 MiB of headers read, 256
  dependencies, 64 run paths, or 256 libraries for one plugin. The caps are
  the same with `magic-compat` ON and OFF.
- `PLUGIN-LOAD-106`: a generated built-in table row is invalid.

### REG: registration (ABI)

`PLUGIN-REG-001` undeclared extension kind (`HF_E_UNDECLARED`), `-002` a
command name or prefix that breaks the naming rules, `-003` a registration
outside `init` (`HF_E_STATE`), `-004` past a cap of Requirement "Plugin input
limits" (`HF_E_LIMIT`), `-005` a malformed descriptor or string
(`HF_E_INVALID_ARG`: `struct_size` below 4, differing element sizes in an
array, invalid UTF-8, an embedded NUL, a null pointer with a length).

### DEPR: deprecation (ABI)

`PLUGIN-DEPR-001` (info): a deprecated host function was called; reported
once per plugin, function and session, naming the replacement.

### DIAG: plugin diagnostics (ABI)

`PLUGIN-DIAG-001`: a plugin diagnostic code that is not
`<PREFIX>-<WORD>-<nnn>` was replaced; the record keeps the plugin's severity
and its text reads `[<original code>] <original text>`. `PLUGIN-DIAG-002`:
more than 10 000 records in one callback; the rest were dropped and this one
record closes the callback with the count. Both limits are the same with
`magic-compat` ON and OFF.

### MAN: manifests (MANIFEST)

- `PLUGIN-MAN-001`: `schema` is newer than this host reads:
  `plugin manifest schema <n> requires a newer Hefesto`.
- `PLUGIN-MAN-002`: ``plugin manifest key `<key>`: <reason>``, for a missing
  required key, a wrong type, a value that breaks the key's rule (including a
  prefix equal to a built-in command or a Tcl namespace, PLUGIN-CMD-04), or a
  cap of Q-PLUGIN-16: the file over 1 MiB or not UTF-8 JSON (key
  `plugin.json`), nesting deeper than 32, a duplicate key (named; a nested
  one under its top-level key), `provides` over 7 unique entries,
  `permissions` or `dependencies` over 64, `authors` over 32 or one over 256
  characters. The caps are the same with `magic-compat` ON and OFF.
- `PLUGIN-MAN-003` (warning): an unknown top-level key, ignored.

### DEP: dependency resolution (LOADER)

Resolution (Requirement "Dependency and version compatibility") tries
installed versions highest first, ids in code-point order, with
backtracking; nothing changes when it fails.

- `PLUGIN-DEP-001`: no assignment satisfies every range; the text names the
  plugin and each requirement (`as ^2.0.0 by org.example.a@1.0.0; as ^3.0.0
  by org.example.b@1.0.0`), or the requirement of a plugin that is not
  installed.
- `PLUGIN-DEP-002`: the plugin's `hefesto` range does not contain this
  Hefesto's version (rule 1).
- `PLUGIN-DEP-003`: the chosen plugins form a cycle, listed from its smallest
  id: `dependency cycle: a -> b -> c -> a`.
- `PLUGIN-DEP-004`: the search tried more than 10 000 candidates.

### SEC: permissions, grants and command classes (PERM)

- `PLUGIN-SEC-001`: a host function or a command run through `run_command`
  needs a permission the plugin was not granted, or the command is in the
  `denied` class (`quit`, `exit`, `shell`, `source`, `plugin`, `crash`,
  `mcp`, ...): `plugin <id>: <function> needs permission <permission>`.
  Permissions are never inherited through dependencies. Also `undo` or
  `redo` run through `run_command` inside a plugin callback (they would move
  the history the callback's undo group is built on), and any command that
  is not `read`-class run by an exporter.
- `PLUGIN-SEC-002`: `<app data>/plugins/state.json` cannot be read or
  written: over 4 MiB, not JSON, or a schema other than 1.
- `PLUGIN-SEC-003`: a `file-write` command run by a plugin names a target
  outside the project folder, or its output path cannot be determined.
- `PLUGIN-SEC-004`: a plugin from a development root declares a permission
  that `--yes-permissions` does not list (Q-PLUGIN-19).
- `PLUGIN-SEC-005`: a `read`-class command changed the design when a plugin
  ran it; the change is rolled back and the command is misclassified.
- `PLUGIN-SEC-006`: a permission string outside the permission table, or a
  `network:` host that is not lowercase LDH labels.

### CMD: plugin commands (CMD)

- `PLUGIN-CMD-001`: the plugin's handler returned an error status (or a
  plugin that is no longer active was called). A mutating command's undo
  group is rolled back, so the layout is unchanged and no redo entry is
  left; the script caller gets an error with the plugin's diagnostics.
- `PLUGIN-CMD-002`: `<prefix>::<name>: argument -<name>: ...`. An unknown
  name, a repeated name, a name without a value (also for `bool`), a
  missing required argument, a value longer than 1 MiB, not UTF-8 without
  NUL, or not of the argument's type (Q-PLUGIN-12). Decided before any
  plugin code runs. Also a `run_command` line longer than 1 MiB
  (`HF_E_LIMIT`) or not UTF-8 without NUL (`HF_E_INVALID_ARG`); nothing ran.
- `PLUGIN-CMD-003`: `run_command` from a thread other than the command
  thread (the thread that owns the session's dispatcher, Q-PLUGIN-11);
  `HF_E_WRONG_THREAD`, nothing ran. Not emitted to the plugin (no side
  effect from a foreign thread); it is the text of the refusal.
- `PLUGIN-CMD-004`: a result past 1 000 000 list elements, 64 MiB of text or
  32 levels of list nesting, or a malformed result (unknown kind, a string
  that is not UTF-8 without NUL); the call fails and is rolled back.
- `PLUGIN-CMD-005`: one plugin callback ran more than 1 000 000 commands
  (`HF_E_LIMIT`).
- `PLUGIN-CMD-006`: `run_command` nested deeper than 16 levels
  (`HF_E_RECURSION`).
- `PLUGIN-CMD-007`: `run_command` was given an empty line, several commands
  or an unknown command (`HF_E_INVALID_ARG`, `HF_E_NOT_FOUND`), or no
  session is attached (`HF_E_STATE`).

Every cap is the same with `magic-compat` ON and OFF.

### IO: import, export and streams (IO: 001-049 commands, 050-099 registry and streams)

- `PLUGIN-IO-001`: `import`/`export` with an id no plugin format has. When
  the id is a built-in format the text names its command (`gds read` for
  `import -format gds`, `gds write` for `export -format gds`).
- `PLUGIN-IO-002`: usage: `import -format <id> <file> | -list`,
  `export -format <id> [-cell <name>] <file> | -list`.
- `PLUGIN-IO-003`: the input is larger than `plugins.import.maxBytes`
  (default 4 GiB); checked from the file size before the importer runs.
- `PLUGIN-IO-004`: the output passed `plugins.export.maxBytes` (default
  16 GiB); the write that would pass it returns `HF_E_LIMIT` to the
  exporter, `<file>.hf-tmp` is removed and `<file>` is unchanged.
- `PLUGIN-IO-005`: the importer or exporter returned an error status; an
  import is rolled back as one undo group, an export keeps the old file.
- `PLUGIN-IO-006`: the file could not be opened, read, written or renamed
  through the platform file services.
- `PLUGIN-IO-007`: no cell to export (`-cell` names no loaded cell, or there
  is no edit cell).
- `PLUGIN-IO-050`: an invalid format descriptor: the id is not
  `<prefix>.<name>` with the plugin's own prefix and `<name>` matching
  `[a-z][a-z0-9_-]{0,47}`, the display name is empty or not UTF-8, an
  extension is not a dot and 1-16 of `[a-z0-9_-]`, or the format declares
  more than 32 extensions (Q-PLUGIN-36; `HF_E_INVALID_ARG`).
- `PLUGIN-IO-051`: a format id already registered for that direction.

Registration caps (64 importers, 64 exporters, 4 KiB strings) answer
`HF_E_LIMIT` with the ABI group's `PLUGIN-REG-004`.

### SNAP: snapshots (IO)

- `PLUGIN-SNAP-001`: `snapshot_cell_find` names no cell of the snapshot
  (`HF_E_NOT_FOUND`).
- `PLUGIN-SNAP-002`: `snapshot_paint_begin` names no layer of the
  technology the snapshot was taken with (`HF_E_NOT_FOUND`).

### THR: plugin threads (THREAD; Requirement "Threading rules")

- `PLUGIN-THR-001`: a command a plugin queued with `post_command` did not run,
  or failed, when the command thread reached it (between two commands). The
  text names the line, the plugin and the first diagnostic, e.g. the
  `PLUGIN-SEC-001` of a class the plugin's grants do not cover (the class is
  checked when the line runs, Q-PLUGIN-52) or `invalid command name`.
- `PLUGIN-THR-002`: `post_command` while 10 000 lines of the plugin already
  wait (`HF_E_LIMIT`; Q-PLUGIN-50). A line longer than 1 MiB or not UTF-8
  without NUL is refused at once with `PLUGIN-CMD-002`, as for `run_command`.
- `PLUGIN-THR-003`: `submit_task` while 64 tasks of the plugin are queued or
  running (`HF_E_LIMIT`; Q-PLUGIN-50).
- `PLUGIN-THR-004` (info): lines a plugin posted were dropped because the
  plugin stopped (disabled, faulted or the session ended); the text gives the
  count.
- `PLUGIN-THR-005`: `task_progress` or `task_cancelled` with a task that is not
  running for this plugin, or a fraction outside 0 to 1 (`HF_E_INVALID_ARG`).
- `PLUGIN-THR-006`: a task returned an error status other than
  `HF_E_CANCELLED` (the status also feeds the fault counter).

Every cap is the same with `magic-compat` ON and OFF.

### PERF: long callbacks (THREAD)

- `PLUGIN-PERF-001` (warning): a plugin callback ran longer than 2 s on the
  command thread (the UI thread on the desktop), measured with the monotonic
  clock around each callback (`bridge::invoke`): `plugin <id> <version>:
  <kind> callback ran <s> s on the command thread (longer than 2 s); move long
  work to a task (submit_task)`. Callbacks on workers (tasks, exporters) are
  not timed.

### FAULT: faults and crash breadcrumbs (FAULT; Requirements "Fault handling", "Fault counter and breadcrumbs")

- `PLUGIN-FAULT-001` (warning): the plugin returned `HF_E_INTERNAL`, or a
  status outside the documented set, from 5 consecutive callbacks of any kind
  (Q-PLUGIN-20). It is disabled for the session between two commands, not
  stored; `plugin enable <id>` re-runs `init` with the counter at 0.
- `PLUGIN-FAULT-002` (warning): the previous session ended during a call into
  a plugin (an open breadcrumb in `<app state>/plugins/breadcrumb` without
  `clean`, Q-PLUGIN-21): `the previous session ended during a call into <id>
  <version> (<kind> callback); start with --safe-mode, or run `plugin disable
  <id>`, to start without it`. hefesto-cli prints it and still loads the
  plugin unless `--no-plugins` or `--safe-mode` is given.
- `PLUGIN-FAULT-003` (warning): the breadcrumb file could not be created or
  mapped when the session's first native plugin loaded (the file is opened
  then, not at startup); the session keeps its breadcrumbs in memory only (a
  crash is then not attributed at the next launch).
  A second session started while another holds the file (an exclusive lock
  that ends with the process) also keeps its breadcrumbs in memory, without
  this warning, and reports nothing of the other session's open records.

### SCR: script plugins (SCRIPT)

Script plugins run in their own sandboxed Tcl interpreter and call the host
through the `hefesto::plugin` namespace (`src/sdk/tcl/hefesto-plugin.tcl`),
which uses the native host table: permission, argument and result refusals
keep their own groups (`PLUGIN-SEC-001`, `PLUGIN-CMD-002`, `PLUGIN-REG-*`),
and the Tcl error a refused call raises starts with
`hefesto::plugin::<command>: <HF_E_* status>` followed by that record's
code and text.

- `PLUGIN-SCR-001`: a callback raised a Tcl error; the text names the
  callback (`<prefix>::<command>`, `importer <id>`, `init`, `shutdown`),
  the message and the entry script with Tcl's line. A command fails
  (`HF_E_INTERNAL`) and its edits are undone.
- `PLUGIN-SCR-002`: text `plugin time limit exceeded: <callback> of <id> ran
  longer than <n> s` (Requirement "Script plugin sandbox"); `catch` cannot
  absorb it. The limit is `plugins.script.timeLimitSeconds.<id>`, 10 s by
  default.
- `PLUGIN-SCR-003`: text `plugin memory limit exceeded: ...` (Requirement
  "Script plugin memory accounting", Q-PLUGIN-27): the bytes the plugin's
  callbacks hold through Tcl's allocator passed
  `plugins.script.memoryLimitMiB.<id>` (512 MiB by default). The call fails
  at the next command boundary, and once no callback of the plugin runs the
  interpreter is recreated and the entry script run again.
- `PLUGIN-SCR-004` (warning): a limit setting outside its range (1-600 s,
  16-16384 MiB) is clamped to the nearest bound; one that is not a whole
  number is ignored and the default applies (Q-PLUGIN-55, -56).
- `PLUGIN-SCR-005`: a `hefesto::plugin::*` call with malformed words: a
  wrong word count, an unknown option, handle or severity, a number that
  does not parse, more than 1 000 000 rectangles from `snapshot_paint` (or
  more than the plugin's memory limit holds at 512 bytes a rectangle, 32 768
  at the 16 MiB minimum) or more than 16 MiB asked of `istream_read`
  (Q-PLUGIN-58).
- `PLUGIN-SCR-006`: the script loader refused the plugin: not of kind
  `script`, no entry script, or no session (dispatcher, file system) to run
  it in.
- `PLUGIN-SCR-007`: a developer-mode reload outside developer mode.
- `PLUGIN-SCR-008`: the entry script failed again after a memory reset;
  the plugin answers `HF_E_STATE` until it is reloaded or re-enabled.

### PANEL: plugin panels (PANEL)

Requirement "Panels and views" (design D20; the layout of a panel tree is
the comment of `src/core/include/hefesto/plugin/panel/tree.hpp`). Each
refusal text starts with the host function (`register_panel`, `panel_set`).

- `PLUGIN-PANEL-001`: a malformed panel tree or update (`HF_E_INVALID_ARG`):
  a node type outside the fixed set (a `canvas` node is refused,
  Q-PLUGIN-6), an unknown or repeated key, a missing key, a value of the
  wrong kind, a duplicate node or panel id, a field bound to an undeclared
  variable or one of another type, a button without an id or whose command
  uses an undeclared `$name`, a choice value that is not listed, a table row
  of another width, image bytes that are not `width * height * 4` or not a
  PNG header, plot series with different x and y counts.
- `PLUGIN-PANEL-002`: a panel past a cap (`HF_E_LIMIT`): 10 000 nodes, depth
  32, 100 000 table cells per tree, images of 4096 pixels a side or 16 MiB
  of PNG, plots of 16 series of 1 000 000 points (design D20), and the caps
  of Q-PLUGIN-60 (1024 variables, 256 table columns, 256 choice values of
  64 bytes, 16 000 000 plot points and 64 MiB of images per tree, 4 KiB ids
  and titles, 64 KiB label text, 1 MiB commands and string variables).
- `PLUGIN-PANEL-003`: `panel_set` names a panel or variable the plugin has
  not registered (`HF_E_NOT_FOUND`).

More than 64 panels per plugin, a registration outside `init` or without
`panel` in the manifest's `provides` answer with the REG group
(`PLUGIN-REG-004`, `-003`, `-001`).

### OVL: plugin overlays (OVERLAY)

Requirement "Overlays" (design D20; the layout of a dataset is the comment
of `src/core/include/hefesto/plugin/overlay/dataset.hpp`). Each refusal
text starts with the host function (`overlay_publish`, `overlay_clear`).

- `PLUGIN-OVL-001`: a malformed dataset (`HF_E_INVALID_ARG`): an unknown
  kind, key or colour map (the host palette set is `heat` and `diverging`),
  a missing key or cell, a range that is not finite or has MIN above MAX, a
  time axis that is empty, not finite or not strictly increasing, an item
  whose geometry, label or values do not fit its kind or the time axis, an
  empty id given to `overlay_clear`.
- `PLUGIN-OVL-002`: a dataset past a cap of Q-PLUGIN-62 (`HF_E_LIMIT`):
  4 194 304 geometry points (a net counts one), 4096 polygon vertices, 1024
  time steps, 16 777 216 samples (items times time steps), 4 KiB strings.
- `PLUGIN-OVL-003`: `overlay_clear` names a dataset the plugin has not
  published (`HF_E_NOT_FOUND`).

A 65th dataset of one plugin answers `PLUGIN-REG-004` (`HF_E_LIMIT`), and a
plugin whose manifest does not provide `overlay` gets `PLUGIN-REG-001`
(`HF_E_UNDECLARED`).

## Table

<!-- BEGIN DIAGNOSTIC CODES (generated by `hefesto-cli --diagnostic-codes=plugin`) -->
| Code | Default severity | Meaning |
|---|---|---|
| `PLUGIN-DEP-001` | error | The plugin set does not resolve: no assignment satisfies every dependency range; the text names each conflicting requirement and nothing changes. |
| `PLUGIN-DEP-002` | error | A plugin's `hefesto` range does not contain this Hefesto's version; the plugin is not loaded. |
| `PLUGIN-DEP-003` | error | The chosen plugins form a dependency cycle, listed from its smallest id; nothing changes. |
| `PLUGIN-DEP-004` | error | Dependency resolution stopped after 10 000 steps; nothing changes. |
| `PLUGIN-DEPR-001` | info | The plugin called a deprecated function (reported once per plugin, function and session, with the replacement). |
| `PLUGIN-DIAG-001` | warning | A plugin diagnostic whose code is not `<PREFIX>-<WORD>-<nnn>`; the plugin's severity is kept and its code is in the text. |
| `PLUGIN-DIAG-002` | warning | More than 10 000 diagnostics in one plugin callback; the rest were dropped (the text gives the count). |
| `PLUGIN-FAULT-001` | warning | A plugin returned HF_E_INTERNAL, or a status outside the documented set, from 5 consecutive callbacks; it is disabled for this session (not stored; `plugin enable` enables it again). |
| `PLUGIN-FAULT-002` | warning | The previous session ended during a call into a plugin (an open breadcrumb); the text names the plugin, its version and the callback. |
| `PLUGIN-FAULT-003` | warning | The breadcrumb file could not be mapped; this session keeps its breadcrumbs in memory only. |
| `PLUGIN-LOAD-001` | error | The plugin's API version is not supported by this Hefesto, or it was built from another provisional header (the text names both versions or build ids); the plugin is not loaded. |
| `PLUGIN-LOAD-002` | error | hf_plugin_entry returned an error status; the plugin is not loaded. |
| `PLUGIN-LOAD-003` | error | hf_plugin_entry returned an hf_plugin_api smaller than the API 1.0 size; the plugin is not loaded. |
| `PLUGIN-LOAD-004` | error | A plugin was skipped because a plugin it depends on is not active (it failed or was not loaded). |
| `PLUGIN-LOAD-005` | error | A plugin's init failed; the plugin is `failed` and its registrations are removed. |
| `PLUGIN-LOAD-006` | error | A native plugin's dependency or run path is refused: not in its bin/<platform>/, not a system library, a run path other than its own directory, or @executable_path. |
| `PLUGIN-LOAD-007` | warning | An unsigned plugin (user, system or extra root) was not loaded because developer mode is off. |
| `PLUGIN-LOAD-008` | info | Safe mode: no third-party plugin is loaded. |
| `PLUGIN-LOAD-009` | error | No plugin with this id is installed. |
| `PLUGIN-LOAD-010` | error | A native plugin has no library for this platform. |
| `PLUGIN-LOAD-011` | warning | A manifest's id or version does not match its <id>/<version> directory; it is not loaded. |
| `PLUGIN-LOAD-012` | error | A plugin's prefix is already used by another active plugin; it is not loaded. |
| `PLUGIN-LOAD-014` | error | The plugin set cannot do this in the current state (no plugin runtime, or no state store). |
| `PLUGIN-LOAD-016` | warning | A plugin was disabled because a plugin it depends on was disabled. |
| `PLUGIN-LOAD-017` | warning | A development-root plugin was granted its declared permissions without a consent sheet (desktop developer mode, until the consent sheet lands). |
| `PLUGIN-LOAD-018` | error | A script plugin cannot load: this host has no script-plugin support (no script factory); the plugin is `failed`. |
| `PLUGIN-LOAD-101` | error | A native plugin library is malformed, truncated or not a supported ELF or Mach-O library. |
| `PLUGIN-LOAD-102` | error | A native plugin library could not be mapped; the text gives the system's reason. |
| `PLUGIN-LOAD-103` | error | A native plugin library exports no hf_plugin_entry. |
| `PLUGIN-LOAD-104` | error | This host loads no native code (no native loader service). |
| `PLUGIN-LOAD-105` | error | The dependency reader reached a cap: 64 MiB of headers, 256 dependencies, 64 run paths or 256 libraries. |
| `PLUGIN-LOAD-106` | error | The built-in plugin table has an invalid row (no entry function or a duplicate prefix). |
| `PLUGIN-MAN-001` | error | The plugin manifest's schema is newer than this Hefesto supports. |
| `PLUGIN-MAN-002` | error | The plugin manifest is invalid: a missing key, a wrong type, a broken rule or an input cap; the text names the key. |
| `PLUGIN-MAN-003` | warning | The plugin manifest has a top-level key this Hefesto does not know; it is ignored. |
| `PLUGIN-OVL-001` | error | A malformed plugin overlay dataset: unknown kind, key or colour map, wrong value kind, missing key, bad range, geometry or time axis (HF_E_INVALID_ARG). |
| `PLUGIN-OVL-002` | error | A plugin overlay dataset past a cap: items, polygon vertices, time steps, samples, strings (HF_E_LIMIT). |
| `PLUGIN-OVL-003` | error | overlay_clear names a dataset the plugin has not published (HF_E_NOT_FOUND). |
| `PLUGIN-PANEL-001` | error | A malformed plugin panel tree or panel update: unknown node or key, wrong value kind, missing key, duplicate id, undeclared or mistyped variable, unreadable image header (HF_E_INVALID_ARG). |
| `PLUGIN-PANEL-002` | error | A plugin panel past a cap: nodes, depth, table cells, image size, plot series or points, variables, strings (HF_E_LIMIT). |
| `PLUGIN-PANEL-003` | error | A panel update names a panel or variable the plugin has not registered (HF_E_NOT_FOUND). |
| `PLUGIN-PERF-001` | warning | A plugin callback ran longer than 2 s on the command thread or the UI thread; the text names the plugin, the callback and the time (move long work to a task). |
| `PLUGIN-REG-001` | error | A registration of an extension kind the manifest does not declare (HF_E_UNDECLARED). |
| `PLUGIN-REG-002` | error | A command name or prefix that breaks the naming rules. |
| `PLUGIN-REG-003` | error | A registration outside init (HF_E_STATE). |
| `PLUGIN-REG-004` | error | A registration past a cap: registrations per kind, schema arguments, enum values, descriptor strings (HF_E_LIMIT). |
| `PLUGIN-REG-005` | error | A malformed descriptor or string from a plugin: struct_size too small, invalid UTF-8, an embedded NUL, a null pointer with a length (HF_E_INVALID_ARG). |
| `PLUGIN-SCR-001` | error | A script plugin callback (init, a command, an importer, an exporter or shutdown) raised a Tcl error; the text names the callback, the entry script and the line. |
| `PLUGIN-SCR-002` | error | A script plugin callback ran longer than its time limit (10 s by default) and was interrupted: plugin time limit exceeded. |
| `PLUGIN-SCR-003` | error | A script plugin held more than its memory limit through Tcl's allocator: plugin memory limit exceeded; the interpreter is recreated and init runs again. |
| `PLUGIN-SCR-004` | warning | A plugins.script.timeLimitSeconds.<id> or plugins.script.memoryLimitMiB.<id> value outside its range was clamped, or one that is not a whole number was ignored. |
| `PLUGIN-SCR-005` | error | A hefesto::plugin call with malformed words: a wrong word count, an unknown option, handle or severity, a bad number, or a result past its cap. |
| `PLUGIN-SCR-006` | error | A script plugin cannot be loaded: it is not a script plugin, it names no entry script, or no session is attached to run it in. |
| `PLUGIN-SCR-007` | error | A developer-mode reload of a script plugin was asked outside developer mode. |
| `PLUGIN-SCR-008` | error | A script plugin's init failed again after a memory reset; it answers no call until it is reloaded or re-enabled. |
| `PLUGIN-SEC-001` | error | A host call or command needs a permission the plugin was not granted, or is denied to plugins (HF_E_PERMISSION; the text names plugin, function and permission). |
| `PLUGIN-SEC-002` | error | The plugin state file state.json cannot be read or written: too large, malformed or of an unknown schema. |
| `PLUGIN-SEC-003` | error | A file-writing command run by a plugin targets a path outside the project folder, or its output path cannot be determined (HF_E_PERMISSION). |
| `PLUGIN-SEC-004` | error | A plugin from a development root declares a permission that --yes-permissions does not list; the plugin is not loaded. |
| `PLUGIN-SEC-005` | error | Internal error: a command classified read changed the design when a plugin ran it; it was rolled back (the command is misclassified). |
| `PLUGIN-SEC-006` | error | A permission string that is not in the permission table, or a malformed network host. |
| `PLUGIN-THR-001` | error | A command a plugin posted with post_command did not run, or failed, when the command thread reached it; the text names the command and the reason. |
| `PLUGIN-THR-002` | error | post_command refused: 10 000 posted commands of this plugin are already waiting (HF_E_LIMIT). |
| `PLUGIN-THR-003` | error | submit_task refused: 64 tasks of this plugin are already queued or running (HF_E_LIMIT). |
| `PLUGIN-THR-004` | info | Posted commands of a plugin that was disabled, or of a session that ended, were dropped; the text gives the count. |
| `PLUGIN-THR-005` | error | task_progress or task_cancelled was given a task that is not running for this plugin, or a progress fraction outside 0 to 1 (HF_E_INVALID_ARG). |
| `PLUGIN-THR-006` | error | A plugin task returned an error status other than HF_E_CANCELLED. |
<!-- END DIAGNOSTIC CODES -->
