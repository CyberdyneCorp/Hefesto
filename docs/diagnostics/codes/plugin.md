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

### DEP: dependency resolution (LOADER)

### SEC: permissions, grants and command classes (PERM)

- `PLUGIN-SEC-001`: a host function or a command run through `run_command`
  needs a permission the plugin was not granted, or the command is in the
  `denied` class (`quit`, `exit`, `shell`, `source`, `plugin`, `crash`,
  `mcp`, ...): `plugin <id>: <function> needs permission <permission>`.
  Permissions are never inherited through dependencies.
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
  plugin code runs.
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
  `[a-z][a-z0-9_-]{0,47}`, the display name is empty or not UTF-8, or an
  extension is not a dot and 1-16 of `[a-z0-9_-]`.
- `PLUGIN-IO-051`: a format id already registered for that direction.

Registration caps (64 importers, 64 exporters, 4 KiB strings, 32 extensions
per format) answer `HF_E_LIMIT` with the ABI group's `PLUGIN-REG-004`.

### SNAP: snapshots (IO)

- `PLUGIN-SNAP-001`: `snapshot_cell_find` names no cell of the snapshot
  (`HF_E_NOT_FOUND`).
- `PLUGIN-SNAP-002`: `snapshot_paint_begin` names no layer of the
  technology the snapshot was taken with (`HF_E_NOT_FOUND`).

## Table

<!-- BEGIN DIAGNOSTIC CODES (generated by `hefesto-cli --diagnostic-codes=plugin`) -->
| Code | Default severity | Meaning |
|---|---|---|
| `PLUGIN-DEPR-001` | info | The plugin called a deprecated function (reported once per plugin, function and session, with the replacement). |
| `PLUGIN-DIAG-001` | warning | A plugin diagnostic whose code is not `<PREFIX>-<WORD>-<nnn>`; the plugin's severity is kept and its code is in the text. |
| `PLUGIN-DIAG-002` | warning | More than 10 000 diagnostics in one plugin callback; the rest were dropped (the text gives the count). |
| `PLUGIN-LOAD-001` | error | The plugin's API version is not supported by this Hefesto, or it was built from another provisional header (the text names both versions or build ids); the plugin is not loaded. |
| `PLUGIN-LOAD-002` | error | hf_plugin_entry returned an error status; the plugin is not loaded. |
| `PLUGIN-LOAD-003` | error | hf_plugin_entry returned an hf_plugin_api smaller than the API 1.0 size; the plugin is not loaded. |
| `PLUGIN-REG-001` | error | A registration of an extension kind the manifest does not declare (HF_E_UNDECLARED). |
| `PLUGIN-REG-002` | error | A command name or prefix that breaks the naming rules. |
| `PLUGIN-REG-003` | error | A registration outside init (HF_E_STATE). |
| `PLUGIN-REG-004` | error | A registration past a cap: registrations per kind, schema arguments, enum values, descriptor strings (HF_E_LIMIT). |
| `PLUGIN-REG-005` | error | A malformed descriptor or string from a plugin: struct_size too small, invalid UTF-8, an embedded NUL, a null pointer with a length (HF_E_INVALID_ARG). |
| `PLUGIN-SEC-001` | error | A host call or command needs a permission the plugin was not granted, or is denied to plugins (HF_E_PERMISSION; the text names plugin, function and permission). |
| `PLUGIN-SEC-002` | error | The plugin state file state.json cannot be read or written: too large, malformed or of an unknown schema. |
| `PLUGIN-SEC-003` | error | A file-writing command run by a plugin targets a path outside the project folder, or its output path cannot be determined (HF_E_PERMISSION). |
| `PLUGIN-SEC-004` | error | A plugin from a development root declares a permission that --yes-permissions does not list; the plugin is not loaded. |
| `PLUGIN-SEC-005` | error | Internal error: a command classified read changed the design when a plugin ran it; it was rolled back (the command is misclassified). |
| `PLUGIN-SEC-006` | error | A permission string that is not in the permission table, or a malformed network host. |
<!-- END DIAGNOSTIC CODES -->
