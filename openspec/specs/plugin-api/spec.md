# Plugin API

## Purpose
Defines what Hefesto plugins can do and the binary contract they use (decision P-20). A plugin extends Hefesto through a fixed set of extension points: commands in the single command API, panels and views, file importers and exporters, DRC and analysis checks, overlays, and PDK adapters. It does not patch the core.

The host-plugin contract is a stable, versioned C ABI. A header-only C++20 wrapper sits on top of it. This capability covers the extension points, the ABI rules, versioning and deprecation, the plugin lifecycle, threading, and error handling.

Related capabilities:
- `plugin-packaging-and-distribution`: manifests, packages, signing, install and update
- `plugin-security-and-platforms`: permissions, sandboxing, consent, and platform availability, including iPadOS
- `plugin-sdk`: headers, samples, test harness and documentation
- `hefesto-architecture`: the single command API, platform services and the concurrency model
- `hefesto-scripting`: the sandboxed Tcl runtime that script plugins use
- `hefesto-diagnostics`: diagnostic records and command results

Terms used below:
- **host**: the Hefesto process that loads plugins: a desktop app, the iPadOS app, or `hefesto-cli`.
- **native plugin**: a shared library that implements the C ABI.
- **script plugin**: a set of Tcl files that run in the sandboxed interpreter.
- **built-in plugin**: a native plugin compiled into the host at build time and registered statically.
- **plugin id**: the reverse-DNS identifier from the manifest, for example `org.example.viafix`.
- **prefix**: the plugin's short command prefix from the manifest, for example `viafix`.

## Requirements

### Requirement: Extension points
A plugin SHALL extend Hefesto only through these extension points:

| Kind | Id | What the plugin supplies |
|---|---|---|
| Command | `command` | A named operation in the single command API |
| Panel or view | `panel` | A declarative UI tree, shown as a dockable panel (desktop) or a sheet or sidebar (iPadOS) |
| Importer | `importer` | A reader from a byte stream into layout, schematic or netlist data, through commands |
| Exporter | `exporter` | A writer from a read-only snapshot to a byte stream |
| Check | `check` | A DRC-style or analysis check that produces diagnostics and markers |
| Overlay | `overlay` | A dataset drawn over the 2D layout view and the 3D view |
| PDK adapter | `pdk-adapter` | PDK data for the PDK store: layer maps, simulation model descriptors, EM rule files, LVS setup, and device-generator bindings |

A plugin SHALL declare every extension point it registers in its manifest (capability `plugin-packaging-and-distribution`). The host SHALL reject a registration of a kind the manifest does not declare. The error is `HF_E_UNDECLARED` with diagnostic `PLUGIN-REG-001`.

Plugins SHALL NOT replace or wrap built-in commands, readers, writers, DRC rules or renderers, and SHALL NOT receive raw pointers into the layout database.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20)

#### Scenario: Undeclared extension point
- **GIVEN** a plugin whose manifest declares only `command`
- **WHEN** its init function registers an overlay
- **THEN** the registration SHALL fail with `HF_E_UNDECLARED`, diagnostic `PLUGIN-REG-001` SHALL be emitted, and the plugin's commands SHALL still be registered

### Requirement: Stable C ABI
The contract between the host and native plugins SHALL be a C ABI declared in the single header `hefesto/plugin.h`. That header SHALL compile as C11 and as C++20. The ABI rules are:

1. **Symbols.** A native plugin exports exactly one symbol: `hf_plugin_entry`, with C linkage and the platform's default calling convention:
   ```c
   HF_EXPORT hf_status hf_plugin_entry(const hf_host_api* host, hf_plugin_api* out);
   ```
   The host resolves every other function through function-pointer tables, never by symbol lookup.
2. **Types.** Only fixed-width integers (`int32_t`, `uint64_t` and so on), `double`, `bool` (C11 `_Bool`), opaque handle types (`typedef struct hf_cell_s* hf_cell;`), plain structs of these, and function pointers cross the boundary. No C++ types, no `long`, no `size_t` in structs (use `uint64_t`), no bit-fields, and no `enum` types in structs: enumerations are `int32_t` with `#define` or `enum` constants.
3. **Struct versioning.** Every struct that crosses the boundary SHALL begin with `uint32_t struct_size`, except `hf_str` (rule 4), a two-field value type that is frozen and never extended (Q-PLUGIN-30). The receiver SHALL read only fields that lie entirely within `struct_size`. Fields beyond it, and a field that `struct_size` ends inside, take their documented default (zero unless stated). Every boundary struct is 8-byte aligned, so the host reads a `struct_size` that is not a multiple of 8 as if rounded down to one (Q-PLUGIN-44). New fields SHALL be added only at the end.
4. **Strings.** Strings are UTF-8 `hf_str {const char* data; uint64_t len;}`. They are not required to be NUL-terminated. Embedded NUL bytes SHALL be rejected with `HF_E_INVALID_ARG`.
5. **Ownership.** Memory is freed by the side that allocated it. Host-returned buffers are released with `host->release(handle)`. Plugin-returned buffers are released through the plugin's `release` callback. Borrowed pointers are valid only until the callback that received them returns, unless the API names a longer lifetime.
6. **Errors.** Every function returns `hf_status` (`int32_t`). `HF_OK` is 0, and errors are negative. Details are attached as diagnostic records through `host->emit_diagnostic`. No C++ exception, `longjmp` or signal SHALL cross the boundary.
7. **Coordinates.** Layout coordinates are `int64_t` internal units with the cell's scale available from the host. Physical quantities are `double` in SI-prefixed units named in the function's documentation.

A plugin that returns from `hf_plugin_entry` with `out->struct_size` smaller than the version-1.0 size SHALL be refused with `PLUGIN-LOAD-003`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20) (See Q-PLUGIN-1.)

#### Scenario: Older plugin, newer struct
- **GIVEN** a plugin built against API 1.0, whose `hf_check_desc` has `struct_size` = 48
- **AND** a host at API 1.3, whose `hf_check_desc` is 64 bytes, with a field `max_markers` at offset 48
- **WHEN** the plugin registers a check
- **THEN** the host SHALL read only the first 48 bytes and SHALL use the default `max_markers` = 0 (no limit)

#### Scenario: Struct size inside a field
- **GIVEN** a plugin whose `hf_arg_desc` has `struct_size` = 52, which ends 4 bytes into the 8-byte `enum_values` pointer at offset 48
- **WHEN** the plugin registers the command
- **THEN** the host SHALL read `enum_count` (offset 44) and SHALL read `enum_values` as null, never as the pointer's low bytes (Q-PLUGIN-44)

#### Scenario: Exception at the boundary
- **GIVEN** a native plugin compiled with exceptions enabled, whose command handler throws `std::runtime_error` and does not catch it
- **WHEN** the handler is built with the C++20 wrapper
- **THEN** the wrapper SHALL catch it and return `HF_E_INTERNAL` with the exception's `what()` text as a diagnostic, and no exception SHALL reach host code

#### Scenario: String value without struct_size
- **GIVEN** the API 1.0 header
- **WHEN** a C11 and a C++20 translation unit check `sizeof(hf_str)` and `offsetof(hf_str, len)` on an LP64 target
- **THEN** both SHALL be 16 and 8, and `hf_str` SHALL have no `struct_size` field (Q-PLUGIN-30)

#### Scenario: Exception that is not a std::exception
- **GIVEN** a C++20-wrapper plugin with prefix `thrower` whose command handler throws an `int`, and another whose handler throws `std::runtime_error("boom")`
- **WHEN** each handler runs
- **THEN** each call SHALL return `HF_E_INTERNAL` with one `error` diagnostic of code `THROWER-EXCEPTION-001`, whose text is `unknown exception` for the `int` and exactly `boom` for the `std::runtime_error` (Q-PLUGIN-29)

### Requirement: Header-only C++20 wrapper
The SDK SHALL provide `hefesto/plugin.hpp`, a header-only C++20 layer over the C ABI. It SHALL:
- depend only on `hefesto/plugin.h` and the C++20 standard library
- wrap handles in move-only RAII types that release them in their destructors
- expose strings as `std::string_view` and arrays as `std::span`
- return `hf::Result<T>`, a value or a status plus diagnostics, instead of throwing
- convert every exception that escapes a plugin callback into `HF_E_INTERNAL` at the boundary, and mark every callback trampoline `noexcept`
- provide a `HF_PLUGIN(ClassName)` macro that defines `hf_plugin_entry`

Everything in the wrapper SHALL be `inline` or a template, so that no wrapper symbol is exported and two plugins built with different compilers or standard libraries can be loaded in one host. The C ABI is the compatibility contract; the wrapper MAY change between SDK releases as long as it keeps compiling against the same C ABI version.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20)

#### Scenario: Two compilers in one host
- **GIVEN** plugin A built with GCC 13 and libstdc++, and plugin B built with Clang 18 and libc++, both against API 1.2
- **WHEN** both are loaded into the same Linux host
- **THEN** both SHALL load, register and run, because only C types cross the boundary

### Requirement: API versioning
The plugin API SHALL carry a version `major.minor`, given in `hefesto/plugin.h` as `HF_API_VERSION_MAJOR` and `HF_API_VERSION_MINOR`. The rules are:
- **Minor releases** only add: new functions at the end of function tables, new fields at the end of structs, new status codes, new enum constants, and new extension-point options. They SHALL NOT change the meaning, signature or layout of anything already published.
- **Major releases** MAY remove deprecated items or change signatures. Each major release ships a migration guide (capability `plugin-sdk`).
- **Negotiation.** `hf_host_api` carries the host's `(major, minor)` and a list of supported majors. The manifest declares `api.major` and `api.minorMin`. The host SHALL load a plugin if and only if it supports the plugin's major, and its minor for that major is ≥ `api.minorMin`. Otherwise it SHALL refuse with `PLUGIN-LOAD-001` and text naming both versions.
- **Support window.** A host SHALL support the current major and the previous major. It SHALL keep supporting a major for at least 24 months after the next major ships, and through at least two host major releases, whichever is longer.
- **Calling newer functions.** A plugin built for minor m that runs on a host at minor m' ≥ m SHALL see the function tables at their m' size. A plugin built with `api.minorMin` < m and wanting to use a function added in m SHALL check `host->struct_size` or `hf_host_has(host, HF_FN_<name>)` before calling it.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20)

#### Scenario: Minor too new
- **GIVEN** a host at API 2.3 and a plugin with `api.major` = 2 and `api.minorMin` = 5
- **WHEN** the host loads it
- **THEN** the load SHALL be refused with `PLUGIN-LOAD-001` and text `plugin requires API 2.5 or later; this Hefesto provides 2.3`

#### Scenario: Previous major still supported
- **GIVEN** a host whose current API is 3.0 and which supports major 2 at minor 7
- **WHEN** a plugin with `api.major` = 2 and `api.minorMin` = 4 is loaded
- **THEN** it SHALL load through the major-2 compatibility tables

### Requirement: Deprecation policy
An API item SHALL be deprecated before it is removed, and SHALL be removed only in a major release. Deprecation SHALL:
- mark the item with `HF_DEPRECATED("<replacement>")` in the header, which compilers report as a warning
- list it in the SDK changelog with the replacement and the earliest major that may remove it
- keep the item working for at least the rest of that major, and for at least 2 minor releases and 12 months after the release that deprecated it

When a loaded plugin calls a deprecated function, the host SHALL emit one `info` diagnostic `PLUGIN-DEPR-001` per plugin, function and session, naming the plugin, the function and its replacement.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20)

#### Scenario: Deprecated call reported once
- **GIVEN** a plugin that calls the deprecated `hf_layout_get_paint` 10 000 times in a session
- **WHEN** the session ends
- **THEN** exactly one `PLUGIN-DEPR-001` diagnostic SHALL have been emitted for that plugin and function

### Requirement: Plugin lifecycle
A plugin SHALL pass through these states in order: `discovered`, `verified`, `loaded`, `initialized`, `active`, and finally `disabled` or `unloaded`.

1. **Discovered.** The host found its installed package (capability `plugin-packaging-and-distribution`).
2. **Verified.** The signature and file hashes check out, and the user has consented to its permissions (capability `plugin-security-and-platforms`).
3. **Loaded.** Native: the library is mapped and `hf_plugin_entry` returned `HF_OK`. Script: a dedicated sandboxed interpreter has sourced the entry script.
4. **Initialized.** The plugin's `init(ctx)` returned `HF_OK`. All registrations SHALL be made inside `init`. Registrations attempted later SHALL fail with `HF_E_STATE`.
5. **Active.** The registered extension points are visible.
6. **Disabled.** On user request or after a fault, the host calls `shutdown(ctx)`, removes every registration, and closes the plugin's panels and overlays. A native library SHALL stay mapped until the process exits, because unloading code is not reliable on every platform. Enabling it again re-runs `init` in the same process. Script plugins are unloaded by deleting their interpreter.

Plugins SHALL be loaded in dependency order (dependencies first). They SHALL be initialized before the first document is opened. A plugin whose `init` fails SHALL be marked `failed`, with its diagnostics shown, and its dependents SHALL NOT be loaded. Startup SHALL continue.

The host SHALL provide a safe mode (desktop: `--safe-mode` or holding Shift at launch; iPadOS: a Settings switch) in which no third-party plugin is loaded.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20)

#### Scenario: Failing init does not block startup
- **GIVEN** plugins A and B, where B depends on A and A's `init` returns `HF_E_INTERNAL`
- **WHEN** Hefesto starts
- **THEN** A SHALL be `failed`, B SHALL be skipped with diagnostic `PLUGIN-LOAD-004` naming A, and the main window SHALL open normally

#### Scenario: Disable at runtime
- **GIVEN** an active native plugin with prefix `viafix` and command `viafix::stitch`
- **WHEN** the user disables it
- **THEN** `viafix::stitch` SHALL return "unknown command", its panels SHALL close, and the library SHALL remain mapped until exit

### Requirement: Plugin commands in the command API
Every plugin command SHALL be a command of the single command API (capability `hefesto-architecture`), named `<prefix>::<name>`. `<prefix>` is the manifest prefix, and `<name>` matches `[a-z][a-z0-9_]{0,47}`. A plugin command SHALL:
- be callable from the GUI, key bindings, scripts (as `<prefix>::<name>` in the Tcl `magic::` binding) and `hefesto-cli`, exactly like a built-in command
- declare its arguments as an ordered schema: name, type (`int`, `double`, `string`, `bool`, `coord`, `layer`, `cell`, `enum(<values>)`), whether it is required, and a default
- return a status, a result value (`none`, `int`, `double`, `string`, or a list of these) and diagnostics, as capability `hefesto-diagnostics` requires
- be recorded in the command log with its arguments
- declare `mutates: true|false`

The host SHALL validate arguments against the schema before calling the plugin. A type error SHALL fail the command with `PLUGIN-CMD-002` without calling the plugin. A command with `mutates: true` SHALL run on the command thread, inside one undo group that the host opens before the call and closes after it. If the command fails, the host SHALL roll back that undo group, so a failed plugin command leaves the layout unchanged. Because the undo group and its rollback rest on the undo history, `host->run_command` SHALL refuse `undo` and `redo` with `HF_E_PERMISSION` and `PLUGIN-SEC-001` while a plugin callback is running or `run_command` is nested. If a command the plugin ran cleared the undo history (for example `load`), the rollback is impossible, and the failure diagnostic SHALL say that the edits stay.

Prefixes SHALL be unique among installed plugins. A prefix SHALL NOT equal a built-in command name or a built-in Tcl namespace (`magic`, `hefesto`, `tcl`, `ns`, `oo`). Abbreviated (unique-prefix) matching of command names SHALL NOT apply to plugin commands.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/cross-cutting.md#X-3)

#### Scenario: Plugin command is one undo step
- **GIVEN** plugin command `viafix::stitch` that issues 40 `paint` commands
- **WHEN** it is run and the user then undoes once
- **THEN** all 40 paint operations SHALL be undone together

#### Scenario: Failure rolls back
- **GIVEN** `viafix::stitch` paints 3 rectangles and then returns `HF_E_INTERNAL`
- **WHEN** the command completes
- **THEN** the layout SHALL be identical to its state before the command, and the script caller SHALL receive an error with the plugin's diagnostic

#### Scenario: Argument type checked by the host
- **WHEN** a script runs `viafix::stitch -pitch abc`, where `pitch` is declared `double`
- **THEN** the command SHALL fail with `PLUGIN-CMD-002` and the plugin handler SHALL NOT be called

#### Scenario: Plugin command cannot undo a user step
- **GIVEN** a user step that painted metal2, and a plugin command whose handler runs `undo`, then `paint metal1`, then returns `HF_E_INTERNAL`
- **WHEN** the plugin command is run
- **THEN** `undo` SHALL return `HF_E_PERMISSION` with `PLUGIN-SEC-001`, the metal2 paint SHALL remain, and the layout SHALL be identical to its state before the plugin command

### Requirement: Layout access
A plugin SHALL read design data only through read-only snapshot handles, and SHALL change it only by invoking commands through `host->run_command`. A snapshot SHALL expose:
- the technology: layer types, planes, contacts, the connectivity table, and extract-section parameters
- cells: bounding box, paint per layer as rectangles (clipped to an optional area), labels, ports, properties, and child uses with their transforms and arrays
- connectivity queries: the net containing a point or label
- the current selection, the box, and the edit cell

A snapshot is immutable: it SHALL reflect the database at the moment it was taken, and SHALL remain valid until released, even while the command thread makes later edits. Commands run through `host->run_command` from a mutating plugin command SHALL join the caller's undo group. A plugin MAY store its own data only in cell or label properties whose keys start with `<prefix>:`. The host SHALL preserve these keys when the plugin is missing (capability `plugin-packaging-and-distribution`).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/cross-cutting.md#X-3)

#### Scenario: Snapshot isolation
- **GIVEN** a background check holding a snapshot of cell `inv`
- **WHEN** the user paints metal1 in `inv` on the command thread
- **THEN** the check SHALL keep seeing the paint as it was when its snapshot was taken

#### Scenario: Namespaced property
- **WHEN** plugin `viafix` sets property `viafix:pitch` to `0.34` on cell `inv` and the cell is saved
- **THEN** the `.mag` file SHALL contain `string viafix:pitch 0.34` (capability `layout-properties`)

### Requirement: Panels and views
A plugin panel SHALL be described as a declarative UI tree. The plugin SHALL NOT draw with platform widgets or GPU APIs. The node types are:
- `column` and `row` (children, spacing)
- `label` (text)
- `button` (title, the command line to run)
- `text-field`, `number-field` and `toggle` (each bound to a named panel variable)
- `choice` (enum values, bound to a variable)
- `table` (columns and rows; a row MAY carry a cross-probe target: cell plus area, or net)
- `image` (RGBA8 pixels or PNG bytes)
- `plot` (x/y series, with axis labels and units)

Each shell SHALL render the tree in its own toolkit: Raven on the desktop, SwiftUI on iPadOS. Extending the node set is tracked in Q-PLUGIN-6. A plugin updates its panel by replacing the tree or by setting variables. Panel callbacks SHALL be delivered on the UI thread, and SHALL interact with the layout only by running commands.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/product.md#P-11)

#### Scenario: Same panel on both shells
- **GIVEN** a script plugin whose panel has a `number-field` bound to `pitch` and a button running `viafix::stitch -pitch $pitch`
- **WHEN** it is opened on macOS and on iPadOS
- **THEN** both shells SHALL show the field and the button, and pressing the button SHALL issue the same command in both

#### Scenario: Image from PNG bytes
- **GIVEN** a panel `image` node whose `png` value holds the bytes of a 3 x 5 PNG
- **WHEN** the panel is registered
- **THEN** it SHALL be accepted with width 3 and height 5 (See Q-PLUGIN-61.)

#### Scenario: Button command with a string variable
- **GIVEN** a panel variable `note` with the value `two words` and a button running `note $note`
- **WHEN** the button is pressed
- **THEN** the command issued SHALL be `note {two words}` (See Q-PLUGIN-63.)

#### Scenario: Button command with a form feed in a variable
- **GIVEN** a panel variable `note` whose value is `a`, a form feed, then `b`, and a button running `note $note`
- **WHEN** the button is pressed
- **THEN** the value SHALL reach the command as one word (brace-quoted), because Tcl separates words at a form feed or a vertical tab as at a space (See Q-PLUGIN-63.)

#### Scenario: Refused update changes nothing
- **GIVEN** a panel variable `pitch` with the value 0.5
- **WHEN** `panel_set` sets `pitch` to 0.9 and an unknown variable in one update
- **THEN** it SHALL return `HF_E_NOT_FOUND` with `PLUGIN-PANEL-003`, and `pitch` SHALL stay 0.5 (See Q-PLUGIN-64.)

### Requirement: Importers and exporters
An importer or exporter SHALL declare:
- a format id (`<prefix>.<name>`)
- a display name
- the file extensions
- the data it handles: `layout`, `schematic`, `netlist` or `other`

An importer SHALL receive its input as a host byte stream, never as a file path. It SHALL create design data only by running commands. Its run is one undo group. An importer is a file reader under capability `hefesto-security`: it SHALL bound its allocations and reject malformed input with diagnostics. An exporter SHALL receive a read-only snapshot and a host output stream. While an exporter runs, `host->run_command` SHALL admit only `read`-class commands (capability `plugin-security-and-platforms`, Requirement "Built-in command classes for plugins") and refuse every other command with `HF_E_PERMISSION` and `PLUGIN-SEC-001`; the exporter's run has its own budget of commands per callback (Requirement "Plugin input limits").

Importers and exporters SHALL appear in the open, import and export UI next to the built-in formats. They SHALL be reachable through the commands `import -format <id> <file>` and `export -format <id> <file>`. If a plugin format claims an extension that a built-in format also uses, the built-in format SHALL stay the default for that extension.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20)

#### Scenario: Extension collision
- **GIVEN** a plugin exporter claiming extension `.gds`
- **WHEN** the user saves `top.gds` without choosing a format
- **THEN** the built-in GDS writer SHALL be used, and the plugin format SHALL be offered only when chosen explicitly

#### Scenario: Exporter cannot change the design
- **GIVEN** an exporter that runs `paint metal1` through `host->run_command`
- **WHEN** `export -format example.rect-csv top.csv` is run
- **THEN** the `paint` SHALL return `HF_E_PERMISSION` with `PLUGIN-SEC-001`, and the layout SHALL be unchanged

### Requirement: Checks
A plugin check SHALL declare:
- an id (`<prefix>.<name>`)
- a title
- a category (`drc`, `electrical`, `reliability`, `manufacturing` or `other`)
- a default severity
- whether it runs incrementally on edited areas or only on demand

A check SHALL run on a background worker with a read-only snapshot and a cancellation token. It SHALL report results only as diagnostic records with codes `<PREFIX>-<CHECK>-<nnn>` (the prefix upper-cased), each with a cell and an area or a related object.

For the same snapshot and parameters, a check SHALL produce the same records in the same order. The host SHALL sort the records by (cell name, area lower-left y, x, code) before showing them. A check MAY register as an optional item of the sign-off checklist (capability `tapeout-signoff-checklist`). It then takes part in the checklist's staleness rules, and its failures SHALL be `warning` unless the program profile marks the item blocking.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/product.md#P-15)

#### Scenario: Cancelled check
- **GIVEN** a running plugin check
- **WHEN** the user edits the cell that the check is examining
- **THEN** the host SHALL signal cancellation, discard the partial results, and restart the check on a new snapshot

### Requirement: Overlays
A plugin overlay SHALL supply a dataset that the host draws in the 2D layout view and, where it has a 3D meaning, in the 3D view (capability `hefesto-3d-visualization`). A dataset SHALL be one of:
- **region scalars:** rectangles or polygons in a cell, each with a value
- **markers:** points or rectangles with a label
- **edges:** pairs of points with a value
- **net scalars:** a value per net

Every dataset SHALL carry a name, a unit, a value range, and a color-map choice from the host palette set. The host SHALL draw the legend. Datasets MAY be time series with a shared time axis, and the host's time cursor then selects the sample. Overlays SHALL NOT modify the layout and SHALL NOT be saved in cells.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/product.md#P-4)

#### Scenario: Overlay is not saved
- **GIVEN** an active plugin overlay of density per 10 µm window on cell `top`
- **WHEN** `top` is saved
- **THEN** the `.mag` file SHALL be byte-identical to one saved with the overlay off

### Requirement: PDK adapters
A PDK adapter SHALL supply PDK data for a named PDK family and version range. It can supply:
- GDS layer maps
- simulation model descriptors (capability `simulation-netlist-preparation`)
- EM rule files (capability `reliability-em-rules`)
- LVS setup files
- bindings that expose a PDK's device generators as commands

Adapter output SHALL go through the same validation as files installed in the PDK store. It SHALL be recorded in the PDK store with provenance `plugin:<id>@<version>`. When both an adapter and the installed PDK supply the same item, the PDK's own file SHALL win unless the user selects the adapter for that item in project settings.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/product.md#P-14)

#### Scenario: Adapter supplies EM rules for sky130A
- **GIVEN** sky130A installed with no EM rule file, and an adapter plugin that supplies one
- **WHEN** an EM check runs on a sky130A design
- **THEN** the adapter's rules SHALL be used, and the report SHALL name `plugin:<id>@<version>` as the rule source

### Requirement: Threading rules
Plugin callbacks SHALL be called on these threads:

| Callback | Thread |
|---|---|
| `init`, `shutdown` | main thread, before any document is open or after all are closed |
| command handler, `mutates: true` | the command thread |
| command handler, `mutates: false` | the command thread |
| importer | the command thread |
| exporter, check, overlay producer | a host background worker |
| panel callbacks | the UI thread |

Every host API function SHALL be documented as either `any-thread` or `command-thread`. Calling a `command-thread` function from another thread SHALL return `HF_E_WRONG_THREAD` without side effects. `host->run_command` is `command-thread`. Background work that needs a mutation SHALL post a command with `host->post_command`, which is `any-thread` and runs the command later on the command thread.

Plugins SHOULD use `host->submit_task` (the host's background executor) rather than create threads. A plugin that creates threads SHALL join them in `shutdown`. A callback on the command thread or the UI thread that runs longer than 2 s SHALL produce a `warning` diagnostic `PLUGIN-PERF-001` naming the plugin. Long work SHALL be moved to a task that reports progress and honors cancellation.

A plugin SHALL NOT call back into the host from inside a host-owned lock. The only nesting the host supports is `run_command` from a command handler, up to a nesting depth of 16. Deeper nesting SHALL fail with `HF_E_RECURSION`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/product.md#P-1)

#### Scenario: Mutation from a background check
- **WHEN** a plugin check calls `host->run_command("paint m1")` from its worker
- **THEN** the call SHALL return `HF_E_WRONG_THREAD`, and the layout SHALL be unchanged

#### Scenario: Snapshot opened from a worker
- **WHEN** a plugin calls `host->snapshot_open` from a thread it created
- **THEN** the call SHALL return `HF_E_WRONG_THREAD` (`snapshot_open` is `command-thread`), while a snapshot opened on the command thread SHALL be readable from that thread (See Q-PLUGIN-47.)

#### Scenario: Posted command
- **WHEN** the same check calls `host->post_command("paint m1")`
- **THEN** the paint SHALL run later on the command thread as its own undo group, and SHALL be logged

#### Scenario: Posted command refused when it runs
- **GIVEN** a plugin granted `layout.read` only that posts `paint m1` from a worker
- **WHEN** the command thread reaches the line between two commands
- **THEN** the line SHALL NOT run, the layout SHALL be unchanged, and `PLUGIN-THR-001` SHALL name the line and the `PLUGIN-SEC-001` refusal (See Q-PLUGIN-52.)

#### Scenario: Exporter served by the command thread
- **GIVEN** a native exporter running on a worker
- **WHEN** it calls `host->run_command("box")`, then `host->run_command("paint m1")`
- **THEN** the first call SHALL run on the command thread and return its result, and the second SHALL return `HF_E_PERMISSION` with `PLUGIN-SEC-001`; a script plugin's exporter SHALL run on the command thread (See Q-PLUGIN-51.)

#### Scenario: Task cancelled before it starts
- **GIVEN** a plugin task still queued behind other work when the plugin is disabled (or its `init` fails)
- **WHEN** the host cancels and joins the plugin's tasks
- **THEN** the host SHALL still call the task's function exactly once, with `host->task_cancelled` answering true from its first call, so the plugin can release the `user` pointer it passed to `submit_task` (the host never frees it); the C++ wrapper SHALL then free its task record without starting the body

#### Scenario: Export while the plugin's tasks fill the workers
- **GIVEN** a plugin with as many tasks running as the task workers, each waiting until it is cancelled
- **WHEN** the user runs `export` with that plugin's native exporter
- **THEN** the export SHALL complete while the tasks keep running: an exporter SHALL run on a thread of its own, never on a worker that plugin tasks share (See Q-PLUGIN-51.)

#### Scenario: Script plugin's posted lines dropped when it is disabled
- **GIVEN** a script plugin with one posted line waiting
- **WHEN** the plugin is disabled
- **THEN** the line SHALL be dropped with `PLUGIN-THR-004` and SHALL NOT run, also after the plugin is enabled again (See Q-PLUGIN-52.)

### Requirement: Fault handling
The host SHALL treat plugin faults as follows:
- **Errors.** An error status from a plugin callback SHALL be reported as diagnostics attributed to the plugin. The host SHALL continue.
- **Repeated errors.** A plugin that returns `HF_E_INTERNAL` from 5 consecutive callbacks SHALL be disabled for the session, with a `warning` diagnostic `PLUGIN-FAULT-001`.
- **Native crashes.** Before each native plugin callback, the host SHALL record a breadcrumb naming the plugin. If the process terminates abnormally with a breadcrumb open, the next launch SHALL name the plugin and offer to start with it disabled. Crash reports (capability `hefesto-product-operations`) SHALL include the plugin id and version.
- **Script plugins.** A Tcl error SHALL behave like an error status. A script that exceeds its time limit SHALL be interrupted by the sandbox (capability `plugin-security-and-platforms`).

Native plugins run in process and are not isolated from crashes (Q-PLUGIN-2).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20)

#### Scenario: Crash attribution
- **GIVEN** native plugin `org.example.viafix` 1.2.0 dereferences a null pointer inside `viafix::stitch`
- **WHEN** Hefesto is started again
- **THEN** it SHALL show that the previous session ended during a call into `org.example.viafix` 1.2.0, and offer "start with this plugin disabled"

#### Scenario: Nested callbacks name the innermost plugin
- **GIVEN** a command of plugin A that runs a command of plugin B, and B crashes
- **WHEN** Hefesto is started again
- **THEN** the report SHALL name plugin B, the open breadcrumb record with the highest sequence (See Q-PLUGIN-53.)

### Requirement: Script plugins
A script plugin SHALL use the same manifest, extension points and permissions as a native plugin. Its implementation is Tcl that runs in a dedicated interpreter of the sandbox of capability `hefesto-scripting`. The interpreter SHALL provide a `hefesto::plugin` namespace that mirrors the C API one to one:
- `register_command`, `register_check`, `register_panel`, `register_importer`, `register_exporter`, `register_overlay` and `register_pdk_item`
- snapshot queries
- `run_command` and `post_command`
- `emit_diagnostic`

A script plugin SHALL see the `magic::` commands only through `run_command` (see Q-PLUGIN-8), and SHALL get the same results as a native plugin calling the same API. Script plugins SHALL be supported on every platform.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/cross-cutting.md#X-3)

#### Scenario: Script command
- **GIVEN** a script plugin with prefix `hello` whose entry script calls `hefesto::plugin::register_command greet {name string required} {return "hi $name"}`
- **WHEN** a script runs `hello::greet -name ada`
- **THEN** the result SHALL be the string `hi ada`

#### Scenario: Refused call is a Tcl error
- **WHEN** a script plugin's entry script runs `hefesto::plugin::register_command Bad {} {}`
- **THEN** the call SHALL raise a Tcl error that starts with `hefesto::plugin::register_command:` and contains `PLUGIN-REG-002`, which the script MAY catch (See Q-PLUGIN-57.)

### Requirement: Plugins in headless runs
`hefesto-cli` SHALL load enabled plugins as the GUI does. It SHALL provide `--no-plugins` and `--plugin <id>[@<version>]` (repeatable) to control the set. In headless runs, the following SHALL be inert, and registering them SHALL succeed:
- panels
- overlay drawing (the overlay datasets stay computable through commands)
- UI callbacks

A plugin's commands, importers, exporters, checks and PDK adapters SHALL behave identically in headless and GUI runs.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/cross-cutting.md#X-6)

#### Scenario: Plugin command in batch
- **WHEN** `hefesto-cli --plugin org.example.viafix -T sky130A -c "load top; viafix::stitch; save top; quit"` is run
- **THEN** the command SHALL run, `top.mag` SHALL be written, and the tool SHALL exit 0

### Requirement: Provisional API before Desktop 1.0
Until the Desktop 1.0 release (the M13 exit), `hefesto/plugin.h` SHALL define `HF_API_VERSION_MAJOR 1`, `HF_API_VERSION_MINOR 0`, `HF_API_PROVISIONAL 1` and `HF_API_BUILD_ID`, a 64-bit hash of the header text. While the API is provisional:
- struct layouts and function tables MAY change between Hefesto builds without a version change
- a plugin SHALL pass back the `HF_API_BUILD_ID` it was compiled with in `hf_plugin_api`, and the host SHALL load it only if that value equals its own; otherwise it SHALL refuse with `PLUGIN-LOAD-001` and text naming both build ids and the word `provisional`
- the deprecation policy and the support window SHALL NOT apply

At the M13 exit, `HF_API_PROVISIONAL` SHALL become 0, the build-id check SHALL be removed, and the 1.0 headers SHALL become the baseline of the release ABI comparison (capability `plugin-sdk`, Requirement "Header guarantees").

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20) (See Q-PLUGIN-9.)

#### Scenario: Plugin built from another provisional header
- **GIVEN** a provisional host whose `HF_API_BUILD_ID` is `0x1a2b3c4d5e6f7081`
- **WHEN** a plugin built against a header with build id `0x99aabbccddeeff00` is loaded
- **THEN** the load SHALL be refused with `PLUGIN-LOAD-001`, the text SHALL name both build ids and the word `provisional`, and no plugin callback SHALL be called after `hf_plugin_entry`

### Requirement: Command thread identity
The command thread SHALL be the thread that owns the session's command dispatcher. The host SHALL record its identity when the session starts, and every `command-thread` host function SHALL compare the calling thread against it. Plugins SHALL NOT assume that the command thread and the UI thread are different threads, or that they are the same.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/product.md#P-1) (See Q-PLUGIN-11.)

#### Scenario: Wrong thread checked against the dispatcher
- **GIVEN** `hefesto-cli` running a session whose dispatcher runs on the main thread
- **WHEN** a plugin calls `host->run_command` from a thread it created
- **THEN** the call SHALL return `HF_E_WRONG_THREAD` and run no command

### Requirement: Plugin command arguments and results
Plugin command arguments SHALL be written as `-<name> <value>` pairs, in any order. The host SHALL fail the command with `PLUGIN-CMD-002`, naming the argument, without calling the plugin, for: an unknown name, a repeated name, a name without a value (also for `bool`), a missing required argument, and a value that does not parse as its type. The types parse as follows:

| Type | Accepted values |
|---|---|
| `int` | a decimal integer that fits in 64 bits |
| `double` | a finite decimal or exponent number; `inf` and `nan` are refused |
| `string` | any UTF-8 text without NUL |
| `bool` | a Tcl boolean: `1 0 true false yes no on off`, case-insensitive |
| `coord` | the coordinate syntax of the `box` command, converted to internal units |
| `layer` | the name of a layer type of the current technology |
| `cell` | the name of a loaded cell |
| `enum(...)` | exactly one of the declared values |

Defaults SHALL be applied before the call. Results SHALL be shown to Tcl, the console and `hefesto-cli` as: `none` the empty string; `int` in decimal; `double` as the shortest text that reads back to the same value, with `.0` appended to an integral value; `string` unchanged; a list as a Tcl list with Tcl's quoting. The command log SHALL record `<prefix>::<name>` followed by every argument, given or defaulted, as `-<name> <value>` in schema order, with values in the result format and Tcl-quoted when needed.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20, docs/decisions/cross-cutting.md#X-3) (See Q-PLUGIN-12, Q-PLUGIN-13.)

#### Scenario: Defaulted argument is logged
- **GIVEN** `viafix::stitch` with arguments `pitch double default 0.34` and `layer layer required`
- **WHEN** a script runs `viafix::stitch -layer metal1`
- **THEN** the command log SHALL contain `viafix::stitch -pitch 0.34 -layer metal1`

#### Scenario: Repeated argument
- **WHEN** a script runs `viafix::stitch -layer metal1 -layer metal2`
- **THEN** the command SHALL fail with `PLUGIN-CMD-002` naming `layer`, and the plugin handler SHALL NOT be called

#### Scenario: Commands a plugin runs are not logged twice
- **GIVEN** `viafix::stitch`, whose handler runs `box` and `paint` through `run_command`
- **WHEN** a script runs `viafix::stitch -layer metal1 -count 2`
- **THEN** the command history SHALL gain exactly one line, `viafix::stitch -pitch 0.34 -layer metal1 -count 2`, so replaying the history runs the work once (Q-PLUGIN-13)

#### Scenario: Logged coordinate replays exactly
- **GIVEN** a plugin command `viafix::at` with a `coord` argument `x`, after `scalegrid 1 2` (1 lambda = 2 internal units)
- **WHEN** a script runs `viafix::at -x 10`
- **THEN** the command log SHALL contain `viafix::at -x 20i`, and replaying that line SHALL pass 20 internal units again (Q-PLUGIN-31)

#### Scenario: Double result
- **GIVEN** a plugin command that returns the double 2.0
- **WHEN** it is run from Tcl
- **THEN** the Tcl result SHALL be `2.0`

### Requirement: Import and export commands
Hefesto SHALL provide two native top-level commands for plugin formats:
- `import -format <id> <file>` and `import -list`
- `export -format <id> [-cell <name>] <file>` and `export -list`

They SHALL accept plugin format ids only. Built-in formats keep their own commands, and the desktop's open, import and export dialogs SHALL list both kinds. `-list` SHALL print one line per plugin format, sorted by id: the id, the display name, the extensions and the data kind, separated by tabs. An exporter's snapshot SHALL be the cell named by `-cell`, or the edit cell, with its hierarchy.

Streams: an importer's input stream SHALL offer reading, seeking and the total size; an exporter's output stream SHALL offer writing only. The host SHALL refuse an import whose input is larger than the setting `plugins.import.maxBytes` (default 4 GiB) with `PLUGIN-IO-003` before calling the plugin, and SHALL fail an export whose output exceeds `plugins.export.maxBytes` (default 16 GiB) with `PLUGIN-IO-004`.

Output: an export SHALL write to `<file>.hf-tmp` in the same directory and rename it over `<file>` only when the exporter returns `HF_OK`. On failure, the host SHALL remove the temporary file and SHALL leave an existing `<file>` unchanged. Files SHALL be opened through the platform file services, and the plugin SHALL NOT receive a path.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20) (See Q-PLUGIN-14, Q-PLUGIN-15.)

#### Scenario: Failed export keeps the old file
- **GIVEN** an existing `top.csv` and an exporter that writes 10 bytes and returns `HF_E_INTERNAL`
- **WHEN** `export -format example.rect-csv top.csv` is run
- **THEN** `top.csv` SHALL be byte-identical to before, and no `top.csv.hf-tmp` SHALL remain

#### Scenario: Built-in format id refused
- **WHEN** `import -format gds top.gds` is run and no plugin format has id `gds`
- **THEN** the command SHALL fail with `PLUGIN-IO-001` naming the unknown format, and the text SHALL point to `gds read`

### Requirement: Plugin input limits
Manifests and every value a plugin passes to the host SHALL be treated as untrusted input, with these caps, identical with `magic-compat` ON and OFF:

| Input | Cap | Past the cap |
|---|---|---|
| `plugin.json` | 1 MiB, JSON nesting 32, no duplicate keys, `provides` 7 unique, `permissions` 64, `dependencies` 64, `authors` 32 of 256 characters | `PLUGIN-MAN-002` naming the key |
| Registrations per plugin | 1024 commands, 64 importers, 64 exporters, 256 checks, 64 panels, 64 overlays, 256 PDK items | `HF_E_LIMIT`, `PLUGIN-REG-004` |
| Command schema | 32 arguments; 256 `enum` values of at most 64 bytes | `HF_E_LIMIT`, `PLUGIN-REG-004` |
| Descriptor strings | 4 KiB; help text 64 KiB | `HF_E_LIMIT`, `PLUGIN-REG-004` |
| One string argument, one `run_command` line | 1 MiB | `PLUGIN-CMD-002` (`HF_E_LIMIT` for a `run_command` line) |
| One result | 1 000 000 list elements, 64 MiB of text, 32 nested lists | the call fails, `PLUGIN-CMD-004` |
| Extensions per format | 32 | `PLUGIN-IO-050` |
| Diagnostics per callback | 10 000 | the rest dropped; one `PLUGIN-DIAG-002` with the count |
| Commands run by one callback | 1 000 000 | `HF_E_LIMIT`, `PLUGIN-CMD-005` |
| Posted lines waiting, tasks queued or running, per plugin | 10 000 lines; 64 tasks | `HF_E_LIMIT`, `PLUGIN-THR-002` / `PLUGIN-THR-003` |
| Script plugin calls | `snapshot_paint` 1 000 000 rectangles, and at most the plugin's memory limit / 512 bytes (32 768 at the 16 MiB minimum); `istream_read` 16 MiB per call | Tcl error, `PLUGIN-SCR-005` |
| Panel tree | 1024 variables, 256 table columns, 256 choice values of 64 bytes; per tree 100 000 table cells, 16 000 000 plot points, 64 MiB of images | `HF_E_LIMIT`, `PLUGIN-PANEL-002` |
| Overlay dataset | 4 194 304 points (a net counts one), 4096 polygon vertices, 1024 time steps, 16 777 216 samples, 4 KiB strings | `HF_E_LIMIT`, `PLUGIN-OVL-002` |

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20) (See Q-PLUGIN-16, Q-PLUGIN-36, Q-PLUGIN-50, Q-PLUGIN-58, Q-PLUGIN-60, Q-PLUGIN-62.)

#### Scenario: Too many commands
- **GIVEN** a plugin whose `init` registers 1025 commands
- **WHEN** it is initialized
- **THEN** the first 1024 SHALL be registered, the 1025th registration SHALL return `HF_E_LIMIT` with `PLUGIN-REG-004`, and the plugin SHALL become active

#### Scenario: Nested list result
- **GIVEN** a plugin command whose result is 33 lists nested inside each other
- **WHEN** it is run
- **THEN** the command SHALL fail with `PLUGIN-CMD-004`, while the same result with 32 nested lists SHALL succeed

#### Scenario: Duplicate manifest key
- **WHEN** a manifest contains the key `prefix` twice
- **THEN** it SHALL be refused with `PLUGIN-MAN-002` naming `prefix`

#### Scenario: Too many posted commands
- **GIVEN** a plugin with 10 000 posted lines waiting
- **WHEN** it posts one more
- **THEN** `post_command` SHALL return `HF_E_LIMIT` with `PLUGIN-THR-002`; likewise the 65th task queued or running SHALL be refused with `PLUGIN-THR-003` (See Q-PLUGIN-50.)

#### Scenario: Script read past its cap
- **WHEN** a script plugin calls `hefesto::plugin::istream_read $in 16777217`
- **THEN** it SHALL raise a Tcl error naming the 16777216-byte cap (`PLUGIN-SCR-005`), while a count of 16777216 SHALL be accepted (See Q-PLUGIN-58.)

#### Scenario: Script paint past its memory-limit cap
- **GIVEN** a script plugin with a 16 MiB memory limit and a cell with 32 769 separate `m1` rectangles
- **WHEN** it calls `hefesto::plugin::snapshot_paint` for `m1` in that cell
- **THEN** it SHALL raise a Tcl error naming the 32 768-rectangle cap (`PLUGIN-SCR-005`), while 32 768 rectangles SHALL be returned (See Q-PLUGIN-58.)

#### Scenario: Panel tree past a cap
- **GIVEN** a panel with 1025 variables
- **WHEN** it is registered
- **THEN** `register_panel` SHALL return `HF_E_LIMIT` with `PLUGIN-PANEL-002`, while 1024 variables SHALL be accepted (See Q-PLUGIN-60.)

#### Scenario: Overlay dataset past a cap
- **GIVEN** an overlay time series of 1025 steps
- **WHEN** it is published
- **THEN** `overlay_publish` SHALL return `HF_E_LIMIT` with `PLUGIN-OVL-002`, while 1024 steps SHALL be accepted (See Q-PLUGIN-62.)

### Requirement: Diagnostics from plugins
Every diagnostic a plugin emits SHALL carry the plugin id and version as its origin. Its code SHALL match `<PREFIX>-<WORD>-<nnn>`, where `<PREFIX>` is the manifest prefix upper-cased, `<WORD>` matches `[A-Z][A-Z0-9]{0,15}`, and `<nnn>` is three digits. The host SHALL replace a code that does not match with `PLUGIN-DIAG-001`, keeping the severity and putting the original code in the text. A severity other than `info`, `warning` or `error` SHALL be recorded as `error`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20) (See Q-PLUGIN-17.)

Until the core diagnostic record has an origin field, the origin SHALL be written at the head of the text as `plugin:<id>@<version>: `.

#### Scenario: Plugin imitates a host code
- **GIVEN** plugin `viafix` emitting a warning with code `DRC-RULE-001`
- **WHEN** the diagnostic is recorded
- **THEN** its code SHALL be `PLUGIN-DIAG-001`, its severity `warning`, its text SHALL contain `DRC-RULE-001`, and its origin SHALL name `org.example.viafix`

### Requirement: Fault counter and breadcrumbs
The host SHALL keep one consecutive-error counter per plugin, across all its callbacks. A callback that returns `HF_E_INTERNAL`, or a status outside the documented set, SHALL increment it; any other return SHALL reset it to 0. At 5, the plugin SHALL be disabled for the session with `PLUGIN-FAULT-001`. The user MAY enable it again in the same session, which resets the counter and re-runs `init`. This disabled state SHALL NOT be stored.

On desktop and in `hefesto-cli`, the breadcrumb SHALL be a 4 KiB file `<app state>/plugins/breadcrumb`, mapped once, when the session's first native plugin loads; a session without native plugins SHALL hold no descriptor for it after startup. Before each native plugin callback the host SHALL write the plugin id, version, callback kind and a sequence number into it and mark it open; after the callback it SHALL mark it closed. A clean exit SHALL mark the file `clean`. At launch, an open breadcrumb without `clean` SHALL trigger the prompt of Requirement "Fault handling". The plugin area SHALL expose the last breadcrumb to the crash reporter (capability `hefesto-product-operations`) through one function, and SHALL NOT write crash reports itself.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20) (See Q-PLUGIN-20, Q-PLUGIN-21.)

#### Scenario: Success resets the counter
- **GIVEN** a plugin whose callbacks return `HF_E_INTERNAL` four times, then `HF_OK`, then `HF_E_INTERNAL` four times
- **WHEN** those nine callbacks have run
- **THEN** the plugin SHALL still be active and no `PLUGIN-FAULT-001` SHALL have been emitted

#### Scenario: Re-enable after faults
- **GIVEN** a plugin disabled with `PLUGIN-FAULT-001`
- **WHEN** the user runs `plugin enable <id>` in the same session
- **THEN** `init` SHALL run again, and the plugin SHALL be active with its counter at 0; a script plugin likewise, so five more faults disable it again (See Q-PLUGIN-54.)

#### Scenario: Faulted plugin disabled between commands
- **GIVEN** a plugin whose fifth consecutive faulting callback is a task, and a plugin that depends on it
- **WHEN** the command thread reaches the next boundary between two commands
- **THEN** both SHALL be disabled for the session, and `state.json` SHALL be unchanged (See Q-PLUGIN-54.)

#### Scenario: Two sessions at once
- **GIVEN** a `hefesto-cli` session inside a plugin callback, with its breadcrumb record open
- **WHEN** a second session starts with the same app state folder
- **THEN** the second session SHALL NOT report `PLUGIN-FAULT-002` and SHALL NOT change the file: one session at a time holds the breadcrumb file (an exclusive lock that ends with its process), and a session that cannot take it keeps its breadcrumbs in memory, without a warning

#### Scenario: Session without native plugins
- **GIVEN** a `hefesto-cli` session that loads no native plugin
- **WHEN** it runs `*files`
- **THEN** the breadcrumb file SHALL NOT be among the descriptors listed, so the output matches Magic's; a session that has loaded a native plugin lists it

### Requirement: Snapshot paint enumeration
A plugin SHALL read paint by pulling batches of rectangles: it opens an iterator for a cell, a layer type and an optional clip area, calls the next-batch function with its own buffer until the host returns zero rectangles, and releases the iterator. The rectangles SHALL be the tiles of that layer in the cell's own paint (not flattened), clipped to the area, in the canonical tile enumeration order of the plane, so that the same snapshot always gives the same sequence. An iterator SHALL be valid only for the lifetime of its snapshot.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-20) (See Q-PLUGIN-28, Q-PLUGIN-1.)

#### Scenario: Batches cover the paint once
- **GIVEN** cell `inv` with 1000 metal1 tiles and a plugin buffer of 64 rectangles
- **WHEN** the plugin enumerates metal1 with no clip area
- **THEN** it SHALL receive 16 batches (15 of 64 and one of 40), then a batch of 0, and the rectangles SHALL equal the tiles of the metal1 plane in enumeration order
