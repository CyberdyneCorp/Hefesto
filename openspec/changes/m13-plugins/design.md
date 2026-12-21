# Design: M13 plugins (plugin-api, plugin-sdk, plugin-packaging-and-distribution, plugin-security-and-platforms)

> **Status: decisions approved 2026-12-06; gate G0 passed.** Every decision this design depends on is listed at the end with its approved option.

## Context

Decision P-20 makes Hefesto extensible by third-party plugins through a fixed set of extension points and a stable, versioned C ABI with a header-only C++20 wrapper. The four plugin capabilities are `native`: Magic has no plugin API, so there is no Magic behaviour to port. Magic is the reference only where a plugin's effect on a layout can be expressed with built-in commands (the `.mag` a plugin command produces must equal what Magic writes for the same paint commands).

What the core already offers and this change builds on:
- **Command API.** `cmd::Registry` (one table per window client, exact and abbreviated lookup), `cmd::Dispatcher` with observers, `cmd::CommandLog`; every built-in command is a `CommandSpec` with a `Handler`. Plugin commands become `CommandSpec`s in the layout client whose handler is the plugin bridge.
- **Undo.** `undo::UndoLog` with steps closed per user command (`close_step`) and replay. A failed plugin command must roll back its open step without leaving a redo entry; that needs one small function (`abort_open_step`, D4).
- **Scripting.** The X-3 sandbox (`script/tcl/sandbox.hpp`): removed commands, a filesystem layer with granted roots, evaluation limits. Script plugins get one sandboxed interpreter each (R2).
- **Platform services.** `platform::FileSystem`, `Storage`, `TaskExecutor`, `ProcessRunner`, `WorkerHost` (interfaces in the core, implemented by the hosts). This change adds interfaces in its own area, in the same style: `plugin::NativeLoader` and `plugin::BreadcrumbStore`, plus `plugin::Crypto`, an adapter over the platform crypto module `hefesto/platform/signature.hpp` that `m13-operations` plans for both changes (Q-TAPEOUT-154).
- **Readers.** nlohmann/json with the bounded-reading pattern of the MCP server (`mcp/json/json.hpp`), zlib, the PDK manager's safe-unpacking rules and tar reader, `pdk::Sha256`.
- **Hosts.** `hefesto-cli` (argv modes, `-c` lines, the POSIX worker host) and the Raven desktop shell with dock panels, menu bar model and the 3D view's overlay layer (`view3d/overlay/`).

## Goals / Non-Goals

**Goals**
- A provisional 1.0 C ABI usable from round 1, frozen as 1.0 at the M13 exit (Q-PLUGIN-9).
- Every extension point of `plugin-api`, on desktop and in `hefesto-cli`, with the threading, fault and permission rules of the specs.
- The SDK: headers, CMake package, harness, conformance suite, packaging tool, eight samples, documentation.
- Signed packages, installation, catalogs, updates and the desktop Plugin Manager.
- The iPadOS rules in the core, tested in the simulator for script plugins.

**Non-Goals**
- Out-of-process or WebAssembly plugins (Q-PLUGIN-2; spike only).
- iPadOS screens (M14), the public catalog service, crash report formats (operations plan).

## Decisions

### D1. Rounds and gates

G0 (decisions approved, spec amended) passed on 2026-12-06. Each round ends with its golden captures run in CI (`golden-capture.yml`, step `plugin`), an integration pass and a merge to main.

| Round | Workstreams (tasks.md sections) | Gate before merge |
|---|---|---|
| R1 | SCAFFOLD (2), ABI (3), SDK (4), MANIFEST (5), LOADER (6), PERM (7), CMD (8), IO (9), SAMPLES R1 (10.1–10.4), GOLDEN R1 (11.1–11.3), INTEGRATION (28.1–28.2) | G1: PLUGIN round-1 cases authored; the Magic `.mag` references of PLUGIN-CMD-01/-02, -IO-01, -DB-02 and -CLI-01 captured three times identically; replay passes |
| R2 | THREAD and FAULT (12), SCRIPT (13), PANEL (14), OVERLAY (15), HARNESS (16), DESIGN (17), SAMPLES R2 (10.5–10.7), GOLDEN R2 (11.4) | G2: round-2 cases replay; the Plugins board signed off (delegated) before SHELL starts |
| R3 | CHECK (18), PDKADAPT (19), PACKAGE (20), TOOL (21), PROJECT (22), SAMPLES R3 (10.8–10.9), GOLDEN R3 (11.5) | G3: package, signature and conformance cases replay on Linux and macOS |
| R4 | CATALOG (23), SHELL (24), IPAD (25), DOCS (26), PERF (27), INTEGRATION exit (28) | Exit table D25 |

A round may start workstreams of the next round whose inputs have landed; the gates only stop merges. Spec amendments found during implementation follow the M13 pattern: a new Q-PLUGIN row (fetch origin/main first, take the next free number), approved under the standing rule, an ADDED requirement with a scenario, and a regression test of the same name.

### D2. Licence boundary

All four capabilities are native: no Magic source is read for them, and no GPL code enters the SDK. The SDK headers, samples, harness and tool are Apache-2.0 (Q-PLUGIN-5); third-party plugins may use any licence, and bundled plugins must be Apache-2.0-compatible. libsodium (ISC) comes with the shared crypto module of Q-TAPEOUT-154 and is listed in `THIRD_PARTY_NOTICES.md` by whichever change creates the module. The out-of-tree SDK build test (PLUGIN-SDK-01) proves that a plugin needs nothing but the SDK.

### D3. Layout of the code, workstreams and ownership

New core area `plugin` (diagnostic prefix `PLUGIN-`, `docs/diagnostics/codes/plugin.md`). This change owns `src/core/{include/hefesto,src}/plugin/**`, `src/sdk/**`, `plugins/samples/**`, `tests/unit/plugin/**`, `tests/fuzz/fuzz_plugin_*`, `tests/golden/PLUGIN/**`, `bench/plugin/**`, and the desktop files `src/shell/desktop/src/plugin_*`.

**SDK folder.** `src/sdk/` holds what ships in the SDK archive: `include/hefesto/plugin.h`, `include/hefesto/plugin.hpp`, `cmake/HefestoPluginSDKConfig.cmake.in`, `pkgconfig/hefesto-plugin.pc.in`, `tcl/hefesto-plugin.tcl`, `tools/hefesto-plugin/` (R3), `harness/` (`hefesto-plugin-test`, R2), `docs/` (R4). The core includes `hefesto/plugin.h` through an INTERFACE target `hefesto::plugin_abi` (include directory `src/sdk/include`); `plugin.hpp` is never included by the core, only by samples and fixtures. `check_core_includes.py` needs no change (`hefesto/` headers are allowed; `dlfcn.h` and Mach-O headers stay forbidden in the core, which is why loading is a host service).

**Code groups.** Codes are `PLUGIN-<GROUP>-NNN`; each group has one owner, so workstreams never collide. The groups the specs already use keep their numbers.

| Module | Path (`src/core/{include/hefesto,src}/plugin/…`) | Owner | Code groups |
|---|---|---|---|
| Host function tables, struct readers, negotiation, provisional build id, `hf_str` checks | `abi/` | ABI | `LOAD` 001–003, `REG`, `DEPR` |
| Plugin diagnostics: code rewrite, origin, per-call caps | `diag/` | ABI | `DIAG` |
| Manifest reader and validation, SemVer and ranges | `manifest/` | MANIFEST | `MAN` |
| Plugin set, states, discovery of installed-form roots, dependency resolution, load order, safe mode, the `plugin` command | `registry/` | LOADER | `LOAD` 004–099, `DEP` |
| `NativeLoader` interface, ELF and Mach-O dependency readers, static built-in table | `loader/` | LOADER | `LOAD` 100–199 |
| Permissions, grants store, built-in command classes | `perm/` | PERM | `SEC` |
| Plugin command bridge: schema, parsing, undo group, rollback, nesting, results, log line | `bridge/` | CMD | `CMD` |
| `import` and `export` commands | `cmd/` | IO | `IO` 001–049 |
| Importer and exporter registry, host streams, atomic output | `io/` | IO | `IO` 050–099 |
| Read-only snapshots and paint enumeration | `snapshot/` | IO (R1), CHECK (R3: nets) | `SNAP` |
| Fault counter, breadcrumbs | `fault/` | FAULT | `FAULT` |
| `post_command`, `submit_task`, worker pool use, long-callback timer | `thread/` | THREAD | `PERF`, `THR` |
| Script plugin interpreters, `hefesto::plugin` namespace, memory accounting | `script/` | SCRIPT | `SCR` |
| Panel tree model, variables, callbacks (toolkit-free) | `panel/` | PANEL | `PANEL` |
| Overlay datasets, legend data, time axis | `overlay/` | OVERLAY | `OVL` |
| Check registry, background runs, cancellation, sorting, checklist seam | `check/` | CHECK | `CHK` |
| PDK adapter items, provenance, store seam | `pdk/` | PDKADAPT | `PDK` |
| ZIP reader and writer, `SIGNATURE`, canonical JSON, install, uninstall, verify, project requirements, data preservation | `package/` | PACKAGE, PROJECT | `PKG`, `SIG`, `INST`, `PRJ` |
| `Crypto` adapter over `hefesto/platform/signature.hpp`, and the test service | `crypto/` | PACKAGE | `SIG` 100–149 |
| Catalog index, revocation, updates, `http_request` | `catalog/` | CATALOG | `CAT`, `UPD`, `NET` |
| Plugin Manager and consent view models | `view/` | SHELL | `VIEW` |
| iPadOS refusal paths, curated switch | `registry/platform.cpp` | IPAD | `PLAT` |

| Workstream (tasks.md section) | Requirements | Owns (may edit) |
|---|---|---|
| DECIDE (1) | — | Q-PLUGIN rows, the living `plugin-*` specs, `docs/specs-index.md` (regenerated), `docs/decisions/m13-plugins-decision-table.md` |
| SCAFFOLD (2) | — | the `plugin/` skeleton; the shared registrations of D4 (append-only); `docs/diagnostics/codes/plugin.md`; `tests/unit/plugin/` and the fuzz block |
| ABI (3) | "Stable C ABI", "API versioning", "Provisional API before Desktop 1.0", "Deprecation policy" (mechanism), "Diagnostics from plugins" | `src/sdk/include/hefesto/plugin.h`, `abi/`, `diag/` |
| SDK (4) | "Header-only C++20 wrapper", "SDK contents and license" (headers, CMake, pkg-config), "Header guarantees" (compile checks) | `src/sdk/include/hefesto/plugin.hpp`, `src/sdk/cmake/`, `src/sdk/pkgconfig/`, `src/sdk/CMakeLists.txt`, `tests/sdk/` (out-of-tree build test) |
| MANIFEST (5) | "Manifest format", "Plugin input limits" (manifest rows) | `manifest/` |
| LOADER (6) | "Plugin lifecycle", "Discovery locations", "Dependency and version compatibility", "Plugins in headless runs", "Native plugin hardening on desktop" (location, search paths), "Native library dependency resolution", "Built-in plugin table", "Plugin command" (list, info, enable, disable) | `registry/`, `loader/`, `src/cli/plugin_loader_posix.{hpp,cpp}`, `src/cli/plugin_mode.{hpp,cpp}`, the plugin lines of `src/cli/{options,app}.cpp` |
| PERM (7) | "Trust model", "Permissions", "Grant and state store", "Built-in command classes for plugins" | `perm/` |
| CMD (8) | "Plugin commands in the command API", "Plugin command arguments and results", "Command thread identity", "Threading rules" (run_command, nesting), "Plugin input limits" (command rows) | `bridge/`; the named shared addition `undo::UndoLog::abort_open_step` |
| IO (9) | "Importers and exporters", "Import and export commands", "Layout access", "Snapshot paint enumeration" | `cmd/`, `io/`, `snapshot/` |
| SAMPLES (10) | "Sample plugins" | `plugins/samples/**`, `tests/unit/plugin/fixtures/**` |
| GOLDEN (11) | the PLUGIN cases | `tests/golden/PLUGIN/**`, `tools/golden/authoring/plugin_cases.py`, the `plugin` step of `golden-capture.yml` (append-only) |
| THREAD and FAULT (12) | "Threading rules" (post, tasks, perf warning), "Fault handling", "Fault counter and breadcrumbs" | `thread/`, `fault/`, `src/cli/plugin_breadcrumb_posix.{hpp,cpp}` |
| SCRIPT (13) | "Script plugins", "Script plugin sandbox", "Script plugin memory accounting" | `script/`, `third_party/patches/tcl/<n>-alloc-accounting.patch` and its `cmake/Tcl.cmake` entry (append-only) |
| PANEL (14) | "Panels and views", "Plugins in headless runs" (inert panels) | `panel/`, `src/shell/desktop/src/plugin_panel_host.{hpp,cpp}` |
| OVERLAY (15) | "Overlays" | `overlay/`, `src/shell/desktop/src/plugin_overlay_host.{hpp,cpp}`; the overlay source registration call into `view3d/overlay/` (append-only) |
| HARNESS (16) | "Test harness" | `src/sdk/harness/` |
| DESIGN (17) | `hefesto-design-system` patterns | `docs/design/mockups/Plugins.dc.html`, `docs/design/m13-plugins-ui-conformance.md`, the mockups `README.md`/`canvas.json` rows, the "Plugins" bullet of `hefesto-design-system` |
| CHECK (18) | "Checks", "Layout access" (net queries) | `check/`, `snapshot/net*`; the call into the sign-off registry (append-only) |
| PDKADAPT (19) | "PDK adapters" | `pdk/` (plugin area); the provenance hook in the PDK store (append-only) |
| PACKAGE (20) | "Package format", "Package archive rules", "Package signatures", "Signature and digest providers", "Installation", "Uninstall and disable", "Command-line management", "Consent UI" (model), "Developer mode" (core), "Native plugin hardening on desktop" (unsigned, macOS code signature), "Plugin command" (verify) | `package/`, `crypto/`, `src/cli/plugin_cli.{hpp,cpp}`; `hefesto/platform/signing.hpp` and its implementations in `src/platform_crypto/` (append-only); the whole module only if `m13-operations` has not created it (Q-TAPEOUT-154) |
| TOOL (21) | "Packaging tool", "Conformance suite", "SDK and host version compatibility" | `src/sdk/tools/hefesto-plugin/`, `src/sdk/harness/conformance/` |
| PROJECT (22) | "Project plugin requirements", "Preservation of plugin data" | `package/project*` |
| CATALOG (23) | "Plugin catalog", "Updates", "Plugin network and privacy rules" | `catalog/`; `http_request` host implementations in `src/cli/plugin_http_*` and the desktop |
| SHELL (24) | the Plugin Manager, consent sheets, crash prompt, developer-mode indicator, the safe-mode Shift check | `view/`, `src/shell/desktop/src/plugin_{manager,consent,crash_prompt}*`; Options > Plugins… in `menu_bar_model.cpp` and the status-bar segment (append-only) |
| IPAD (25) | "Platform matrix", "No runtime code loading on iPadOS", "Script plugins on iPadOS under App Review" | `registry/platform.cpp`, the iPadOS simulator test target for script samples |
| DOCS (26) | "Documentation", "Header guarantees" (ABI check) | `src/sdk/docs/`, the `sdk-abi` and `sdk-archive` jobs (append-only in `release.yml`) |
| PERF (27) | D23 targets | `bench/plugin/`, the `plugin-bench` job of `perf.yml` (append-only) |
| INTEGRATION (28) | exit | `docs/roadmap.md` (M13 plugin lines), `CHANGELOG.md`, `THIRD_PARTY_NOTICES.md`, `docs/contributing/plugins.md` (all append-only) |

**Parallel efforts and their areas (no overlap):**

| Effort | Owns | Contact with this change |
|---|---|---|
| M9 round 10 | `src/core/**/lvs/**`, `src/core/**/sim/**` | none |
| M11 MCP server round 2 | `src/core/**/mcp/**`, `src/cli/mcp_*` | `mcp` is in the `denied` command class (D13); plugin commands are ordinary commands, so an MCP tool that runs commands sees them with no extra code |
| M10 digital flow round 2 | `src/core/**/digital/**` | none |
| M13 tapeout round 2 | `src/core/**/tapeout/**` | R3: plugin checks register as optional checklist items through the sign-off registry; until it is on main, CHECK keeps a stub seam in `check/checklist_seam.hpp` |
| M13 operations (`openspec/changes/m13-operations`) | `src/core/**/ops/**`, `src/platform_ops/`, `src/platform_crypto/` (shared; Q-TAPEOUT-154), packaging and entitlements | R2: its crash reporter reads `plugin::last_breadcrumb()`, and this change writes no crash report; R3: both use `hefesto/platform/signature.hpp`, created by whichever lands first, and this change adds only `signing.hpp`; Q-PLUGIN-3: INTEGRATION asks `m13-operations` to add the library-validation entitlement to its entitlements file |

**Merge protocol for shared files.** Additive edits only, one commit per file, in the workstream that owns the line. Anything more goes to INTEGRATION as an open item.

### D4. Shared interfaces and session state

- **`plugin::Runtime`** (registry/) is owned by the session (`app::Session` or the CLI's session object), created after settings and before the first document. It holds the plugin set, grants, the command bridge and the io registry. The desktop and CLI hand it the host services: `NativeLoader`, `Crypto` (R3), `FileSystem`, `Storage`, `TaskExecutor`, the app-data and app-state directories, and the platform name.
- **Registration in the command API.** Plugin commands go into the script client's table (`cmd::kScriptClient`, Q-PLUGIN-32) through `cmd::Registry::add`; disabling removes them (`Registry::remove`, added if missing as an append-only function). `import`, `export` and `plugin` are registered in `cmd/all_commands.cpp` by one line each.
- **Undo.** `UndoLog::abort_open_step(editor::EditorState&)` replays the open step backwards and discards it, leaving no redo entry; used only by the bridge to roll back a failed mutating plugin command. This is the one named exception in `undo/` (owner UNDO; reviewed by its owner in the round-1 pull request).
- **Settings keys** (append-only rows in the settings table): `plugins.developerMode`, `plugins.extraRoots`, `plugins.import.maxBytes`, `plugins.export.maxBytes`, `plugins.script.timeLimitSeconds.<id>`, `plugins.script.memoryLimitMiB.<id>`, `plugins.autoUpdateCheck`, `plugins.catalogs`.
- **Not-implemented code.** Unimplemented host functions and commands answer `CORE-NOTIMPL-0xx` (the next free number on origin/main at SCAFFOLD; 014 at the time of planning), retired at the exit.

### D5. The C ABI (ABI; Q-PLUGIN-1, -9)

`plugin.h` includes only `<stdint.h>`, `<stddef.h>` and `<stdbool.h>` and compiles as C11 and C++20 without warnings. Content of 1.0 (provisional until the exit):
- Version macros, `HF_API_PROVISIONAL`, `HF_API_BUILD_ID` (FNV-1a 64 of the header text with the macro line blanked, computed at build time by `cmake/plugin_build_id.cmake` and written into a generated `plugin_build_id.h` that `plugin.h` includes when `HF_API_PROVISIONAL` is 1; removed at the exit).
- `hf_status` codes: `HF_OK` 0; `HF_E_INVALID_ARG` −1, `HF_E_INTERNAL` −2, `HF_E_STATE` −3, `HF_E_UNDECLARED` −4, `HF_E_PERMISSION` −5, `HF_E_WRONG_THREAD` −6, `HF_E_RECURSION` −7, `HF_E_LIMIT` −8, `HF_E_NOT_FOUND` −9, `HF_E_CANCELLED` −10, `HF_E_UNSUPPORTED` −11, `HF_E_IO` −12.
- Handles: `hf_ctx`, `hf_snapshot`, `hf_cell`, `hf_paint_iter`, `hf_istream`, `hf_ostream`, `hf_task`, `hf_cancel`, `hf_buffer`.
- Plain structs, each starting with `uint32_t struct_size`: `hf_str`, `hf_rect`, `hf_point`, `hf_transform`, `hf_diagnostic`, `hf_arg_desc`, `hf_command_desc`, `hf_value` (tagged by an `int32_t` kind), `hf_command_call`, `hf_format_desc`, `hf_importer_desc`, `hf_exporter_desc`; later rounds append `hf_check_desc`, `hf_panel_node`, `hf_overlay_desc`, `hf_pdk_item_desc`, `hf_http_request`.
- `hf_host_api`: `struct_size`, version, supported majors (array of 4), then function pointers grouped as core (`release`, `emit_diagnostic`, `has_fn`, `host_version`), registration (`register_command`, `register_importer`, `register_exporter`, then later rounds' registrations appended), commands (`run_command`; `post_command` in R2), snapshots (`snapshot_tech`, `snapshot_cell_find`, `snapshot_cell_info`, `snapshot_children`, `snapshot_paint_begin`, `paint_iter_next`, `snapshot_labels`, `snapshot_properties`, `snapshot_selection`), streams (`istream_read`, `istream_seek`, `istream_size`, `ostream_write`). Each pointer's comment gives its thread class, permission and "since" version (the reference docs are generated from these comments, R4).
- `hf_plugin_api`: `struct_size`, built-against major/minor, `build_id`, `user`, `init(hf_ctx, user)`, `shutdown(hf_ctx, user)`, `release(user, ptr)`.
- `HF_FN_<name>` indices for `has_fn`.
- Static size and alignment assertions for each struct on the 64-bit platforms (LP64; both platforms of the matrix).

Host side (`abi/`): `StructReader<T>` copies `min(struct_size, sizeof(T))` bytes into a zeroed `T` (the "fields beyond take their default" rule in one place), string checks (UTF-8, no NUL, length cap), the negotiation function (`negotiate(manifest_api, plugin_api, host) -> Outcome`), and the host table built once per plugin (so `release` and diagnostics know the caller). `PLUGIN-LOAD-003` for a short `hf_plugin_api`. The deprecation mechanism (`HF_DEPRECATED`, one `PLUGIN-DEPR-001` per plugin, function and session) is built in R1 and tested in R2 through a test-only deprecated function compiled under `HF_TESTING`.

### D6. The SDK and the C++20 wrapper (SDK)

`plugin.hpp` gives `hf::Status`, `hf::Result<T>` (value or status plus diagnostics), move-only `hf::Snapshot`, `hf::PaintIter` (a range over batches), `hf::IStream`/`hf::OStream`, `hf::Host` (thin calls over `hf_host_api`), `hf::Plugin` base class with `init`/`shutdown`, `hf::CommandBuilder` (schema), and `HF_PLUGIN(Class)` defining `hf_plugin_entry` (or `hf_plugin_entry_<prefix>` when `HF_BUILTIN_PREFIX` is defined, D7). Every trampoline is `noexcept`, catches `std::exception` and `...` into `HF_E_INTERNAL` with `what()` as a diagnostic, and is compiled without the catch under `-fno-exceptions` (`__cpp_exceptions`). No RTTI. Everything is `inline` or a template.

`hefesto_add_plugin(<target> MANIFEST plugin.json SOURCES …)` builds a `MODULE` library with hidden visibility, an export list (`-exported_symbols_list` on macOS, a version script on Linux) that exports only `hf_plugin_entry`, places the output under `bin/<platform>/` of a staging directory with the manifest, and adds a `<target>_check_exports` test (`nm`) to CTest. The in-tree build adds `plugins/samples/` when `HEFESTO_BUILD_PLUGIN_SAMPLES` is ON (default ON for development and CI presets, OFF for release packaging), using the same CMake package through `HefestoPluginSDK_DIR` pointing at the build tree. `tests/sdk/out_of_tree/` configures a sample against an installed SDK only (PLUGIN-SDK-01).

### D7. Native loading and the built-in table (LOADER; Q-PLUGIN-10, -26)

`plugin::NativeLoader` (core interface): `open(absolute_path) -> Outcome<LibraryHandle>`, `symbol(handle, "hf_plugin_entry")`, `platform()`. `hefesto-cli` and the desktop link `src/cli/plugin_loader_posix.cpp` (dlopen `RTLD_NOW | RTLD_LOCAL`; never `dlclose`, as the lifecycle requires). Before `open`, the registry calls `loader::dependencies(bytes)` (core, bounded: at most 64 MiB of headers read, 256 dependencies, 64 run paths; `PLUGIN-LOAD-105` past a cap) on the file bytes, then resolves each per the ADDED requirement, mapping plugin-local dependencies depth-first by absolute path. The allow lists are data in `loader/system_libs.cpp`. On macOS (R3) the host also checks the code signature (`SecStaticCodeCheckValidity`) before mapping (Q-PLUGIN-3).

Built-in table: CMake reads `HEFESTO_BUILTIN_PLUGINS`, compiles each listed sample with `-DHF_BUILTIN_PREFIX=<prefix>`, embeds its manifest, and generates `builtin_table.cpp` with `{prefix, manifest_json, entry_fn}` rows. The registry treats a built-in like an installed plugin of trust `hefesto` with no file hashes. The test host `plugin_builtin_test_host` links `hello-c` and `hello-cpp` (PLUGIN-PLAT-04).

### D8. Lifecycle, discovery and dependency resolution (LOADER; Q-PLUGIN-22)

States follow the spec (`discovered`, `verified`, `loaded`, `initialized`, `active`, `failed`, `disabled`, `unloaded` for script plugins). Round 1 discovers installed-form roots only (`<root>/<id>/<version>/plugin.json`): the user and system roots, built-ins, and extra roots under developer mode; packages and signatures come in R3, so in R1 a plugin in a user or system root is treated as `unsigned` and loads only with developer mode on (the R3 install flow then makes signed installs the normal path). Resolution implements the five rules of "Dependency and version compatibility" as a deterministic search: candidates per id sorted by version descending, constraints intersected, backtracking bounded by 10 000 steps (`PLUGIN-DEP-004` past it), cycle detection with the cycle listed in id order starting at the smallest id. Load order is a topological sort with ties by id. `init` runs on the main thread before the first document; a failing plugin is `failed` and its dependents are skipped with `PLUGIN-LOAD-004`.

`hefesto-cli` flags: `--no-plugins`, `--plugin <id>[@<range>]` (repeatable; restricts the enabled set), `--plugin-path <dir>` (repeatable; extra root), `--developer-mode`, `--safe-mode`, `--yes-permissions <list>`. The `plugin` command (list, info, enable, disable in R1; verify in R3) and the `hefesto-cli plugin` argv mode (list, enable, disable in R1; install, remove, verify, update in R3/R4).

### D9. Threading (CMD, THREAD; Q-PLUGIN-11)

The bridge records the dispatcher's thread id at session start (Q-PLUGIN-11) and checks it in every `command-thread` function. R1 has only command-thread callbacks (commands, importers) and exporters, which R1 runs on the command thread too, with the snapshot queries marked `any-thread` so that R2 can move exporters to a worker without an ABI change. `snapshot_open` itself is `command-thread`: it reads the edit cell, and the dispatcher holds the database lock exclusively for a whole command, so a worker could race on the edit cell or wait for the command that joins it. R2 adds `post_command` (a queue drained by the dispatcher between commands; each posted command is its own undo group and is logged with origin `plugin:<id>`), `submit_task` over `platform::TaskExecutor` with progress and a cancellation token, the 2 s long-callback timer (`PLUGIN-PERF-001`, measured with the monotonic clock around each UI- or command-thread callback), and `shutdown` joining (the harness checks that no thread created by the plugin remains, conformance item 8). Nesting: `run_command` from a command handler is allowed to depth 16; the 17th level returns `HF_E_RECURSION`.

### D10. Plugin commands (CMD; Q-PLUGIN-12, -13)

The bridge's handler for `<prefix>::<name>`: parse arguments per D10's grammar (Q-PLUGIN-12) into `hf_value`s, fail with `PLUGIN-CMD-002` before any plugin call, check the 1 MiB string cap, then for `mutates: true` open the undo group (the dispatcher's step for this command; inner `run_command` calls do not close it), call the handler, and on an error status call `abort_open_step` so the layout is unchanged; convert the result (Q-PLUGIN-13) with the caps of Q-PLUGIN-16; write the log line in the Q-PLUGIN-13 form through the command log observer (the bridge rewrites the logged invocation to the canonical form). Abbreviated lookup never matches plugin commands (the registry entry is flagged `exact_only`). `<name>` and prefix rules are checked at registration (`PLUGIN-REG-002`) and installation (PLUGIN-CMD-04).

### D11. Importers, exporters and the import/export commands (IO; Q-PLUGIN-14, -15)

`io::FormatRegistry` keeps plugin formats by id with their extensions and data kind and answers the desktop's "formats for extension" query with built-in formats first, so a built-in stays the default for its extension. `import` opens the file through `platform::FileSystem` as an `hf_istream`, checks `plugins.import.maxBytes` from the file size before the importer runs (R1 reads the file into memory up to that cap through `platform::FileSystem`, which has no ranged read; a chunked reader replaces it when the file services gain one), runs the importer on the command thread inside one undo group (rolled back on error), and counts the commands it runs. `export` takes a snapshot of `-cell` or the edit cell, opens `<file>.hf-tmp`, calls the exporter inside its own command budget and a read-only scope (`run_command` from an exporter admits only `read`-class commands, `PLUGIN-SEC-001` otherwise), and renames on `HF_OK` or removes the temporary file on failure; the output cap is checked on each write. The plugin never receives a path.

### D12. Diagnostics (ABI; Q-PLUGIN-17)

`plugin::diag::Emitter` wraps the session's diagnostic sink: it validates or rewrites codes, sets the origin (`plugin:<id>@<version>`), maps severities, counts per callback (10 000 cap, then `PLUGIN-DIAG-002` once), and attaches the result to the command result as `hefesto-diagnostics` requires. Host-emitted plugin codes are listed in `docs/diagnostics/codes/plugin.md` by group, with the owning workstream adding its rows.

### D13. Permissions, grants and command classes (PERM; Q-PLUGIN-18, -19)

`perm::PermissionSet` parses the permission strings (exact grammar of the table, `network:<host>` with an IDNA-free host check: lowercase LDH labels, no wildcard; optional marker `?` for `process.exec?` on iPadOS). Every host function entry calls `require(permission)` first; a refusal returns `HF_E_PERMISSION` and emits `PLUGIN-SEC-001` naming plugin, function and permission. `perm::CommandClassTable` maps every built-in command (and subcommand where the class differs, such as `gds read` versus `gds write`) to a class; a unit test enumerates `cmd::all_commands()` and fails on any unclassified command. `run_command` resolves the command, checks the class, and for `read` runs it under an undo watch (any recorded event or modified cell → roll back, `HF_E_PERMISSION`). `file-write` targets are checked by resolving the command's output path argument against the project root; commands whose output path cannot be determined statically are `denied`.

`perm::StateStore` reads and writes `<app data>/plugins/state.json` (bounded, atomic); grants compare (sorted permission set, key id, kind), so a new permission, key or kind asks again. In R1 the desktop has no consent sheet yet (R4), so the desktop loads plugins only from developer roots with a temporary developer setting that grants the declared permissions and logs a warning; this path is removed when the consent sheet lands (task 24.2).

### D14. Input limits and fuzz targets (Q-PLUGIN-16)

Every reader and every value crossing the ABI has a cap (the ADDED requirement "Plugin input limits"); each cap gets a test at and one past the cap, in both `magic-compat` modes. Fuzz targets (libFuzzer, registered in `tests/fuzz/CMakeLists.txt`, seeds in `tests/fuzz/corpus/fuzz_plugin_*`), each run 10 minutes in CI with no finding before its round merges:

| Round | Target | Input |
|---|---|---|
| R1 | `fuzz_plugin_manifest` | `plugin.json` bytes |
| R1 | `fuzz_plugin_semver` | versions and ranges |
| R1 | `fuzz_plugin_command_args` | a schema plus a command line |
| R1 | `fuzz_plugin_abi_desc` | descriptor structs with arbitrary `struct_size`, strings and counts, fed to the registration functions through a fake plugin |
| R1 | `fuzz_plugin_rect_csv` | bytes into the `rect-csv-io` importer through an in-process host (the sample statically linked) |
| R1 | `fuzz_plugin_state_store` | `state.json` bytes |
| R1 | `fuzz_plugin_elf_deps`, `fuzz_plugin_macho_deps` | library headers |
| R2 | `fuzz_plugin_panel_tree`, `fuzz_plugin_overlay_dataset`, `fuzz_plugin_script_api` | panel trees, datasets, script calls |
| R3 | `fuzz_plugin_zip`, `fuzz_plugin_signature`, `fuzz_plugin_project_reqs`, `fuzz_plugin_check_results` | archives, `SIGNATURE`, project `plugins` keys, check diagnostics |
| R4 | `fuzz_plugin_catalog_index` | `index.json` with revocation list |

The harness's `--fuzz-importer <format-id>` (R2) gives plugin authors the same for their own importers (PLUGIN-IO-03).

### D15. Faults (FAULT; Q-PLUGIN-2, -20, -21)

`fault::Counter` per plugin (Q-PLUGIN-20) wraps every callback through one `invoke()` helper in the bridge, which also writes the breadcrumb (`fault::Breadcrumb` over a 4 KiB writable byte span; the core cannot call `mmap`, so the hosts provide the span through a `plugin::BreadcrumbStore` interface: `src/cli/plugin_breadcrumb_posix.cpp`, shared with the desktop, maps `<app state>/plugins/breadcrumb`; the iPadOS host and the unit tests use an in-memory store). At startup, `fault::check_previous_session()` returns the open record, and the shell shows the prompt (R4; `hefesto-cli` prints a warning and, with `--safe-mode` absent, still loads the plugin unless `--no-plugins`). `plugin::last_breadcrumb()` is the seam for the operations change. iPadOS keeps the breadcrumb in memory only.

### D16. Snapshots and the paint query (IO; Q-PLUGIN-28, Q-PLUGIN-1)

A snapshot pins the database version through the existing concurrent-reader mechanism (the same one background DRC uses): `snapshot::take(editor, cell)` returns a reference-counted immutable view, valid until released, while the command thread keeps editing. R1 exposes technology layers, cells (bounding box, children with transforms and arrays), paint enumeration, labels, ports, properties, selection, box and edit cell. Net queries (`net_at`, `net_of_label`) come in R3 with CHECK. Paint enumeration copies plane tiles into the plugin's buffer in batches. Task 4.5 measures it over 10^7 tiles: the C ABI must stay within 1.15× of the core's own plane walk, and the wrapper within 1.02× of the C ABI (D23).

### D17. Packages, signatures, install, catalogs and updates (PACKAGE, CATALOG; Q-PLUGIN-3, -7, -24, -25)

R3: `package::ZipReader` (Q-PLUGIN-24) feeds the safe-unpacking rules of the PDK manager (reused, not copied) into a staging directory inside the target root; `package::Signature` parses `SIGNATURE`, builds the RFC 8785 canonical form of `{alg, keyId, files}` (keys sorted by code point, minimal escaping; a small writer in `package/`, because nlohmann's dump does not guarantee RFC 8785 number and escape rules), checks every file hash and the signature through `plugin::Crypto` (Q-PLUGIN-25), the adapter over the shared module `hefesto/platform/signature.hpp` (Q-TAPEOUT-154); the SDK tool signs through `hefesto/platform/signing.hpp`, which this change adds to that module. Trust levels `hefesto` (keys compiled in, list in `package/keys.cpp`, empty until the user creates the official key), `publisher` (trusted keys in `state.json`) and `unsigned` (developer mode only). Hashes are re-verified at every load before mapping or sourcing. Installation follows the six steps of the spec and is atomic by rename; uninstall and disable follow "Uninstall and disable". The `hefesto-cli plugin` argv mode gets install, remove, verify; `--yes-permissions` is required (`PLUGIN-SEC-004`).

R4: catalogs (`index.json` plus `index.json.sig`, verified with the catalog's key), a signed revocation list inside `index.json` (`revoked: [{keyId, since, reason}]` and `revokedVersions: [{id, version, reason}]`), key rotation (a catalog key list with `validFrom`/`validUntil`, the new key signed by the old), revocation applied at load (a revoked key or version is not loaded; `PLUGIN-CAT-005`), downloads verified against `sha256` and `size`, offline browsing from local files, and updates with the consent rules and rollback (the previous version kept until the new one initializes once). `http_request` (HTTPS only, granted hosts only, session-log lines without bodies, in-flight indicator) uses libcurl on Linux and URLSession on Apple platforms through a host service.

### D18. Desktop (DESIGN, PANEL, OVERLAY, SHELL; Q-PLUGIN-23)

Boards first (R2, DESIGN): `docs/design/mockups/Plugins.dc.html` draws the Plugin Manager (installed list, details, catalogs tab, developer-mode section), the consent sheet (each trust level and kind, warning-styled `process.exec` and unlisted `network:` hosts), the update-consent sheet, the post-crash prompt, the developer-mode status-bar segment, the safe-mode banner, and a plugin panel docked beside the DRC panel with every node type. The conformance table is `docs/design/m13-plugins-ui-conformance.md`. The design review is signed off by delegation under the user's rule of 2026-12-04, recorded as delegated in the conformance file.

R2: the panel host renders `panel::Tree` with Raven widgets in a dock panel (column, row, label, button, fields, toggle, choice, table with cross-probe, image, plot), binds variables, and delivers callbacks on the UI thread; the overlay host draws datasets in the 2D canvas overlay layer and registers them as a source of the 3D view's overlay interface, with the host legend and time cursor. R4 (SHELL): the Plugin Manager window from Options > Plugins… (and the macOS app menu), the sheets, the indicator, the Shift-at-launch safe-mode check; all logic in the toolkit-free view models in `plugin/view/`, tested headless.

### D19. Script plugins (SCRIPT; Q-PLUGIN-8, -27)

Each script plugin gets its own sandboxed interpreter (`script/tcl` sandbox with a policy whose granted roots come from its permissions: `plugin-data`, `user-picked` files of this session, project folders for `project.*`), its own time limit (10 s default, 1–600 s) through the existing interpreter limit mechanism, and the memory accounting patch of Q-PLUGIN-27. The `hefesto::plugin` namespace mirrors the C API one to one (`register_command`, …, `run_command`, `post_command`, `emit_diagnostic`, snapshot queries returning Tcl lists); `magic::` is not visible (Q-PLUGIN-8). Script and native plugins share the bridge, so permission, argument and result rules are identical, which the shared golden cases check (PLUGIN-SCR-01 against PLUGIN-ABI-01's result).

### D20. Panels and overlays as data (PANEL, OVERLAY)

`panel::Tree` is a validated, immutable tree (node count ≤ 10 000, depth ≤ 32, table cells ≤ 100 000, image ≤ 4096 × 4096 pixels or 16 MiB of PNG, plot ≤ 16 series of ≤ 1 000 000 points; PNG decoded by the existing PNG reader of the display export code), replaced whole or updated by variable. Headless runs accept registrations and make panels inert. `overlay::Dataset` (region scalars, markers, edges, net scalars; name, unit, range, colour map from the host palette set; optional time series) is published by the plugin from a worker; datasets are never saved in cells (PLUGIN-OVL-01).

### D21. Checks and PDK adapters (CHECK, PDKADAPT)

Checks run on a worker with a snapshot and a cancellation token; an edit inside the checked cell cancels the run, discards its partial records and restarts on a new snapshot. Records are validated (`<PREFIX>-<CHECK>-<nnn>`, a cell and an area or object) and sorted by (cell name, area lower-left y, x, code). A check that declares a checklist item registers it through the sign-off registry of `m13-tapeout-signoff` (`checklist_seam.hpp` stub until it is on main), with the staleness rules of that capability and `warning` failures unless the program profile marks the item blocking. PDK adapters supply items through the PDK store's validation path with provenance `plugin:<id>@<version>`; the PDK's own file wins unless the project selects the adapter. PLUGIN-PDK-01 needs `emcheck` from the reliability change; until it lands the case is recorded as `blocked` in `tests/golden/PLUGIN/CASES.md` and covered by a unit test on the PDK store lookup.

### D22. Golden cases (GOLDEN)

Cases live in `tests/golden/PLUGIN/cases/<id>/case.toml` (the repository's case format, so `check_requirement_coverage.py` counts them), generated by `tools/golden/authoring/plugin_cases.py`. Captures run only in CI (`golden-capture.yml`, step `plugin`); expected files are committed from three identical captures. References:

| Reference | Cases |
|---|---|
| Magic 8.3.694 @ fc5daa9e, headless, running the built-in command sequence the plugin issues (the `.mag` output) | PLUGIN-CMD-01, -CMD-02, -IO-01 (paint of the three CSV rows), -DB-02 (`property viafix:pitch 0.34`), -CLI-01, -OVL-01 (save with no overlay), -ARG-01 (`.mag` after the defaulted call) |
| Hefesto's built-in writer golden (already captured GDS cases) | PLUGIN-IO-02 |
| RFC 8032 Ed25519 test vectors, RFC 8785 canonicalization examples, and a libsodium/CryptoKit cross-check run in CI on Linux and macOS | PLUGIN-SIG-02, -SIG-03 |
| CI toolchain facts (`nm -D`/`nm -gU` symbol lists, compiler warnings, libabigail report) | PLUGIN-ABI-01, -ABI-03, -SDK-01, -SDK-02, -SDK-03 |
| Hand-derived oracles from the spec text (diagnostic codes, exit codes, states, file trees), written in each case's `README.md` | every other case |

No case needs KLayout or open_pdks: plugins do not change DRC, fill or export behaviour, and PLUGIN-PDK-01 compares the rule source named in `run.json`, not rule results. New cases for the ADDED requirements (appended to `CASES.md` with the existing rows): PLUGIN-PROV-01, -THRD-01, -ARG-01..03, -IO-04, -IO-05, -LIM-01, -LIM-02, -DIAG-01, -FLT-03, -FLT-04, -SNAP-01, -SEC-07..10, -LOAD-06, -PLAT-05, -PKG-03, -CLI-03, -SIG-03.

| Round | Cases |
|---|---|
| R1 | ABI-01..04, PROV-01, THRD-01, CMD-01..04, ARG-01..03, IO-01, IO-02, IO-04, IO-05, DB-02 (layout part), LIM-01, LIM-02, DIAG-01, SNAP-01, LIFE-01, LIFE-03, CLI-01, PKG-02, DEP-01, DEP-02, DISC-01, SEC-06, SEC-07, SEC-08, SEC-09, LOAD-06, PLAT-04, PLAT-05, SDK-01, SDK-02 |
| R2 | LIFE-02, DB-01, UI-01 (desktop part), OVL-01, THR-01..03, FLT-01, FLT-02, FLT-03, FLT-04, SCR-01, SEC-01, SEC-04, SEC-10, VER-03, IO-03 |
| R3 | CHK-01, CHK-02, PDK-01 (blocked until `emcheck`), PKG-01, PKG-03, SIG-01..03, INST-01, SEC-03, SEC-05, CLI-02, CLI-03, PRJ-01, DB-02 (project part), SDK-03..06 |
| R4 | CAT-01, UPD-01, UPD-02, SEC-02, PLAT-01..03, UI-01 (iPadOS simulator part), VER-01, VER-02 (through a test host built with a synthetic major 2 table), SDK-07 |

VER-01 and VER-02 need a non-provisional numbering to be meaningful; they run against test hosts built with `HF_TEST_API_VERSION` overrides in R4, after the provisional flag is dropped.

### D23. Performance targets (PERF)

Reference machines: the CI Linux runner (x86-64) and the user's M3 Pro. Benchmarks in `bench/plugin/`, run by the `plugin-bench` job.

| Measure | Target |
|---|---|
| Host startup with no plugins installed, versus a build without the plugin area | ≤ +5 ms |
| Discovery and manifest validation of 100 installed plugins | ≤ 100 ms (warm file cache) |
| Native load and `init` of `hello-c` | ≤ 5 ms |
| Plugin command overhead beyond the handler (`hello::greet -name ada`, from Tcl) | median ≤ 10 µs; ≥ 100 000 calls/s |
| A mutating plugin command issuing 10 000 `paint` commands through `run_command` | ≤ 1.2× the same 10 000 built-in lines from Tcl |
| Paint enumeration of 10^7 tiles | C ABI ≤ 1.15× the core's plane walk; wrapper ≤ 1.02× the C ABI (Q-PLUGIN-1) |
| `rect-csv-io`: import of 10^6 rows / export of 10^6 rectangles | ≤ 4 s / ≤ 2 s |
| Breadcrumb write per callback | ≤ 50 ns |
| Script plugin command overhead | median ≤ 50 µs |
| Verify a 100 MiB package (R3) | ≤ 1.5 s |
| Panel tree of 1 000 nodes rendered (R2) | ≤ 16 ms |

Batch runs with plugins disabled stay no slower than Magic (the M13 performance gate is unaffected because the plugin area does nothing when no plugin is enabled).

### D24. iPadOS (IPAD; Q-PLUGIN-4)

The core refuses `kind: native` packages on `ipados-arm64` with `PLUGIN-PLAT-001` before opening anything under `bin/`, never calls `NativeLoader` there (the iPadOS host provides none), lists native requirements as "not available on iPad (native code)", and supports the curated build switch `HEFESTO_PLUGINS_CURATED` (only built-in plugins and script plugins bundled with the app or curated PDK packs load). `process.exec` must be marked optional on iPadOS. Script samples run in the iPadOS simulator test target (PLUGIN-SDK-07, PLUGIN-UI-01). The App Review inquiry (Q-PLUGIN-4, `docs/decisions/app-review-inquiry.md`) is the user's and decides only whether M14 turns the curated switch on.

### D25. Exit table

| Exit item | How it is shown |
|---|---|
| Every requirement of the four capabilities is covered | `check_requirement_coverage.py --capability plugin-api` (and the other three) lists no uncovered requirement |
| PLUGIN golden cases pass or carry an approved deviation | replay of every R1–R4 case on Linux and macOS; PLUGIN-PDK-01 replays once `emcheck` exists, or is recorded as blocked with the user |
| All eight samples build and pass their harness tests on Linux and macOS; script samples pass in the iPadOS simulator | PLUGIN-SDK-07 JUnit results in CI |
| The ABI is frozen | `HF_API_PROVISIONAL` 0, build-id check removed, libabigail baseline committed, `sdk-abi` job green (PLUGIN-SDK-03) |
| The SDK archive builds out of tree | PLUGIN-SDK-01 in CI on Linux and macOS |
| Every reader is fuzzed | each D14 target 10 minutes in CI with no finding |
| Performance targets met | `plugin-bench` results against D23 |
| Desktop screens built and conformant | the conformance table complete; board signed off (delegated) |
| No `CORE-NOTIMPL-0xx` of this change remains | grep and the diagnostic-codes check |
| Docs | SDK reference generated with thread class, permission and "since" for every function; every code example compiled in CI; `docs/contributing/plugins.md` |
| User items recorded | Q-PLUGIN-5 counsel review, Q-PLUGIN-3 release signing, Q-PLUGIN-7 catalog key, Q-PLUGIN-4 App Review: each recorded with its state in the roadmap; none blocks the plugin exit, and the official catalog stays disabled until the key exists |

## Area contracts

### ABI: `plugin/abi/`, `plugin/diag/`
`template <class T> T read_struct(const void* p)`, `Outcome<std::string_view> check_str(hf_str, std::size_t cap)`, `Outcome<void> negotiate(const ManifestApi&, const hf_plugin_api&, const HostVersion&)`, `HostTable make_host_table(PluginSlot&)`; `diag::Emitter::emit(const hf_diagnostic&)`.

### MANIFEST: `plugin/manifest/`
`Outcome<Manifest> parse_manifest(std::string_view bytes, const Limits&)`; `SemVer`, `Range` with `parse`, `contains`, `intersect`; `Manifest` holds every key of the spec with defaults applied.

### LOADER: `plugin/registry/`, `plugin/loader/`
`Runtime(Services)`, `discover()`, `resolve(const EnableRequest&) -> Outcome<Plan>`, `load_and_init(const Plan&)`, `enable(id)`, `disable(id)`, `state(id)`; `NativeLoader` interface; `Outcome<DependencyList> dependencies(std::span<const std::byte>)`; `BuiltinTable builtin_plugins()`.

### PERM: `plugin/perm/`
`PermissionSet::parse`, `Grants::covers`, `StateStore::{load,save}`, `CommandClass classify(const cmd::Invocation&)`, `Outcome<void> require(const PluginSlot&, Permission)`.

### CMD: `plugin/bridge/`
`cmd::Handler make_command_handler(PluginSlot&, CommandDesc)`, `Outcome<std::vector<hf_value>> parse_args(const Schema&, std::span<const std::string>, const ParseContext&)`, `std::string format_result(const hf_value&)`, `std::string canonical_log_line(...)`, `hf_status run_command_from_plugin(PluginSlot&, std::string_view line)`.

### IO: `plugin/cmd/`, `plugin/io/`, `plugin/snapshot/`
`FormatRegistry::{add,remove,find,for_extension,list}`, `HostIStream`, `HostOStream`, `AtomicOutput`; `Snapshot take(EditorState&, CellRef)`, `PaintIter begin(const Snapshot&, Cell, Layer, std::optional<Rect>)`, `uint32_t next(PaintIter&, std::span<hf_rect>)`.

### Later rounds
THREAD `post_queue`, `TaskBridge`; FAULT `Counter`, `Breadcrumb`, `last_breadcrumb()`; SCRIPT `ScriptPlugin`; PANEL `panel::Tree`; OVERLAY `overlay::Dataset`; CHECK `CheckRunner`; PDKADAPT `AdapterItems`; PACKAGE `ZipReader`, `ZipWriter`, `Signature`, `Installer`, `Crypto`; CATALOG `CatalogIndex`, `Updater`; SHELL `PluginManagerModel`, `ConsentModel`. Each workstream records its as-landed contract in "As-landed scaffold contracts" (added by SCAFFOLD).

### As landed (R1): SDK
- `src/sdk/include/hefesto/plugin.hpp`. It provides `hf::Status`, `hf::Result<T>` (with `Result<void>`; a result built from `Status::ok` reports `internal`), `hf::Value` (none/int/double/bool/string/list), the move-only `hf::Snapshot` (owning from `Host::snapshot()`, borrowed in an exporter) and `hf::PaintIter` (with `next(span)` and the range `batches(buffer)`), plus `hf::IStream`, `hf::OStream`, `hf::Host` (`emit`, `run`, `snapshot`, `has`), `hf::Call` (lookup by name), `hf::CommandBuilder` (`arg_<type>(name[, default])`, `mutates`, `help`, `arg_help`, `handler`), `hf::Format`, and `hf::Plugin(prefix)` with `add`, `add_importer` and `add_exporter`. `HF_PLUGIN(Class)` uses plugin.h's `HF_PLUGIN_ENTRY`.
- **Visibility.** The whole `hf` namespace sits under `#pragma GCC visibility push(hidden)`, so no wrapper symbol is exported even without visibility flags. The CTest `plugin.sdk.no_wrapper_exports` checks this.
- **Exceptions.** An exception that escapes a callback becomes `HF_E_INTERNAL` with the diagnostic `<PREFIX>-EXCEPTION-001` and the text `what()` (`unknown exception` for a non-`std::exception`). The conversion is compiled out without `__cpp_exceptions`.
- **One instance per plugin class per process.** Each plugin class gets one instance per process (the library is never unloaded). `init` clears the class's records before registering again.
- **CMake package.** `src/sdk/cmake/HefestoPluginSDKConfig.cmake.in` defines the IMPORTED INTERFACE target `Hefesto::PluginSDK`. `HefestoPluginSDKFunctions.cmake` provides `hefesto_add_plugin(<target> MANIFEST … SOURCES … [OUTPUT_NAME] [STAGING_DIR])`, which builds a MODULE with C11/C++20 and hidden visibility. The macOS suffix is `.dylib`. The export list (`-exported_symbols_list`) or version script exports only `hf_plugin_entry`. The function reads `id` and `version` from the manifest with `string(JSON)`, stages the plugin in installed form at `<staging>/<id>/<version>/{plugin.json,bin/<platform>/lib<name>.<ext>}`, and stops the configure step if `entry.<platform>` names another file. It adds the test `<target>_check_exports` (`HefestoCheckExports.cmake`: `nm -gU` or `nm -D --defined-only`).
- **Build and install.** `HefestoPluginSDKBuild.cmake` is included from `src/sdk/CMakeLists.txt`. It writes the build-tree package to `${HEFESTO_PLUGIN_SDK_BUILD_CONFIG_DIR}` (`<build>/sdk/cmake`) and the install component `PluginSDK` (EXCLUDE_FROM_ALL). The SDK version is `HF_API_VERSION_MAJOR.MINOR.0` with SameMajorVersion compatibility. The pkg-config file is `src/sdk/pkgconfig/hefesto-plugin.pc.in`.
- **Samples option.** `HEFESTO_BUILD_PLUGIN_SAMPLES` defaults to ON, and to OFF for `CMAKE_BUILD_TYPE=Release` and iPadOS. It adds `plugins/samples` and `tests/sdk`.
- **Tests (`tests/sdk/`).** `fake_host.hpp` is an in-process host-table stand-in. It records diagnostics, registrations and `run_command` lines, serves memory streams, and serves snapshot paint (`snapshot_tech` is `LIST[LIST[name plane]…]`, the core's `[[name plane type contact] …]` shape). On top of it:
  - `hefesto_plugin_sdk_tests` covers the wrapper, PLUGIN-ABI-04, hello-c and hello-cpp, and rect-csv-io.
  - `plugin.sdk.header_matrix.<default|gcc|clang>` is PLUGIN-SDK-02. It covers plugin.h as C11 and C++20, and plugin.hpp with exceptions on and off and with `-fno-rtti`, at `-Wall -Wextra -pedantic -Werror`.
  - `plugin.sdk.out_of_tree` is PLUGIN-SDK-01. It installs the `PluginSDK` component into `<build>/tests/sdk/out_of_tree/sdk-prefix` and builds `samples/hello-cpp` from that prefix alone, with no package registry.
  - `fuzz_plugin_rect_csv` includes the sample source as a built-in (`HF_BUILTIN_PREFIX=example`) and runs it against the fake host.

### As landed (R1): SAMPLES
- **Samples.** All three are in `plugins/samples/`; each has a standalone CMakeLists, `plugin.json`, `LICENSE` (Apache-2.0) and `README.md`. They are staged under `${HEFESTO_PLUGIN_SAMPLES_ROOT}` (`<build>/plugins/samples`):

  | Target | Library | Id | Prefix |
  |---|---|---|---|
  | `plugin_sample_hello_c` | `libhello` | `org.hefesto.samples.hello-c` | `hello` |
  | `plugin_sample_hello_cpp` | `libhellocpp` | `org.hefesto.samples.hello-cpp` | `hellocpp` |
  | `plugin_sample_rect_csv_io` | `librectcsv` | `org.hefesto.samples.rect-csv-io` | `example`; format `example.rect-csv` |

  Each also has a static built-in `plugin_sample_<name>_builtin`, compiled with `HF_BUILTIN_PREFIX` (entry `hf_plugin_entry_hello`, `_hellocpp` or `_example`), for LOADER's `plugin_builtin_test_host`.
- **rect-csv-io.** `src/rect_csv.hpp` is the host-free bounded reader and writer. The codes are `EXAMPLE-CSV-001` (line > 4096 bytes; a CR before the LF does not count), `-002` (more than 500 000 rows, on import and export: each row costs the importer two commands of the 1 000 000-command callback budget), `-003` (field count), `-004` (coordinate not a decimal integer within ±10^9), `-005` (empty rectangle), `-006` (layer name not 1–64 bytes of `[A-Za-z0-9_.+-]`) and `-007` (stream error). Rows are painted with `box <x1>i <y1>i <x2>i <y2>i` and `paint <layer>`. The exporter takes layer names from `snapshot_tech`: one item per layer type, `[name plane type contact]` (IO's layout), or a bare STRING.
- **CLI CTests.** `plugin.sample.hello-c` and `plugin.sample.hello-cpp` run through `hefesto-cli --developer-mode --plugin-path`.
- **Fixtures.** They are in `tests/unit/plugin/fixtures/`, one plugin root per fixture at `${HEFESTO_PLUGIN_FIXTURE_ROOT}/<name>` (`<build>/plugins/fixtures/<name>`). Each fixture's MODULE target `plugin_fixture_<name>` carries the properties `HEFESTO_PLUGIN_ROOT`, `HEFESTO_PLUGIN_ID` and `HEFESTO_PLUGIN_VERSION`. Its static built-in `plugin_fixture_<name>_builtin` exports `hf_plugin_entry_<prefix>`.

  | Fixture | Id (prefix) | For |
  |---|---|---|
  | `viafix` | `org.example.viafix` 1.2.0 (`viafix`) | Commands `stitch`, `stitchn`, `stitch_fail`, `mark`, `double`, `spawn`, `calls`, `diag`, `run`, `recurse` |
  | `throwing` | `org.example.thrower` (`thrower`) | `boom`, `opaque`, `ok` |
  | `undeclared` | `org.example.undeclared` (`undecl`) | Registers an importer with only `command` declared; `undecl::status` returns its status |
  | `many_commands` | `org.example.manycmds` (`many`) | Registers 1025 commands; `c0000` returns the 1025th status, `c0001` the count |
  | `bad_status` | `org.example.badstatus` (`badstatus`) | `ret -value <int>` returns the value as the status |
  | `foreign_build_id` | `org.example.foreign` (`foreign`) | Reports `HF_API_BUILD_ID ^ 0x99aabbccddeeff00` |
  | `foreign_dep` | `org.example.foreigndep` (`foreigndep`) | Links `libgeom`, built into `<fixture root>/planted/` with no run path |

## As-landed scaffold contracts

Each workstream fills only its own subsection.

**Scaffold (round 1, SCAFFOLD).**
- Area `plugin` in `HEFESTO_CORE_AREAS`; `src/core/src/plugin/sources.cmake` includes `<module>/sources.cmake` for every module of D3 that exists (round-1 modules `abi diag manifest registry loader perm bridge cmd io snapshot`; later rounds only add their directory). Each round-1 module has its own `sources.cmake`, `codes.inc` (assembled by `plugin/codes.cpp`, one `#include` line per module) and `install.cpp` defining `void hefesto::plugin::<module>::install_host_functions(abi::HostFunctionTable&)`, a no-op until the owner replaces it.
- Diagnostic area row `plugin` / prefix `PLUGIN` / `docs/diagnostics/codes/plugin.md`; `CORE-NOTIMPL-014` (`diag::codes::kPluginNotImplemented`) and `hefesto::plugin::not_implemented(what)` in `hefesto/plugin/not_implemented.hpp`.
- `hefesto::plugin_abi` (INTERFACE, `src/sdk/CMakeLists.txt`) over `src/sdk/include` and the generated `hefesto/plugin_build_id.h`; `hefesto_core` links it PUBLIC; root `add_subdirectory(src/sdk)` before `src/core`.
- Namespace clash: modules `plugin/diag` and `plugin/cmd` open `hefesto::plugin::diag` and `hefesto::plugin::cmd`, which hide `hefesto::diag` and `hefesto::cmd` inside `hefesto::plugin`. `hefesto/plugin/namespaces.hpp` re-declares the common core names there (`Diagnostic`, `Severity`, `Outcome`, `Status`, `Done`, `make`, `Location`, ...; `Invocation`, `CommandResult`, `CommandContext`, `CommandRegistry`, `Origin`); every header that opens either namespace includes it first; any other core name is written `hefesto::diag::…` / `hefesto::cmd::…`.
- Tests: `tests/unit/plugin/CMakeLists.txt` builds one `hefesto_plugin_tests` from `<module>/*_test.cpp` for the module directories of D3 plus `scaffold/` and `cli/`; includes resolve from `tests/unit/plugin/`; `fixtures/CMakeLists.txt` and `abi/CMakeLists.txt` are added when present. `abi/test_slot.hpp` gives every workstream a ready `PluginSlot` (viafix, host table built, diagnostics collected).
- Fuzz: `tests/fuzz/CMakeLists.txt` registers `fuzz_plugin_<name>` for `manifest semver command_args abi_desc rect_csv state_store elf_deps macho_deps` once `tests/fuzz/fuzz_plugin_<name>.cpp` exists; seeds in `tests/fuzz/corpus/fuzz_plugin_<name>/` (required).

### ABI

- `hefesto/plugin.h`: 22 host functions in `HF_FN_*` order (D5's list plus `snapshot_open`); snapshot queries return `HF_VALUE_LIST` trees whose memory the host owns until `release(ctx, owner)`; `hf_value.owner_token` hands plugin-owned results back through `hf_plugin_api.release`; arrays of structs use the first element's `struct_size` as the stride; `hf_str` is the two-field view of rule 4 without `struct_size`.
- `struct hf_ctx_s { abi::PluginSlot* slot; }`; `abi::PluginSlot` (non-movable, owned by the registry): `id`, `version`, `prefix`, `api_major`, `api_minor_min`, `declared` (`declares(ExtensionKind)`), `state` (`SlotState`), `granted` (`perm::PermissionSet`), `compat`, `plugin_api`, `host_api`, `functions` (`HostFunctionTable`), `allocations` (`HostAllocations::adopt(handle, deleter)`), `emitter` (`diag::Emitter`), `in_init`, `registrations` (`RegistrationCounts[kind]`), `runtime` (`registry::Runtime*`, LOADER), `ctx()`, `origin()`; `slot_of(hf_ctx)`, `release_plugin_buffer(slot, ptr)`.
- `abi::HostFunctionTable::set<HF_FN_X>(fn)` / `get<HF_FN_X>()` / `implemented(i)`; an implementation has the slot's exact C signature and is only called with a valid ctx, in a loaded state, after the permission check; a throw becomes `HF_E_INTERNAL` with `CMD-INTERNAL-001`. `void hefesto::plugin::<module>::install_host_functions(abi::HostFunctionTable&)` per module, called by `abi::install_all_host_functions` in the order abi, diag, manifest, registry, loader, perm, bridge, cmd, io, snapshot; `const hf_host_api& abi::make_host_table(PluginSlot&, const HostVersion& = HostVersion::current())`. ABI sets `release`, `has_fn`, `host_version`; diag sets `emit_diagnostic`.
- `abi::read_struct<T>(const void*) -> std::optional<T>`, `read_struct_array<T>(first, count, what) -> Outcome<std::vector<T>>`, `check_str(hf_str, cap, what) -> Outcome<std::string_view>` (`kMaxDescriptorString` 4 KiB, `kMaxHelpText` 64 KiB, `kMaxStringArgument` 1 MiB), `status_of(diagnostic)`.
- `abi::HostVersion` (`supported` (major, minor) pairs, `provisional`, `build_id`), `ManifestApi{major, minor_min}`, `check_manifest_api`, `check_plugin_api(entry_status, plugin_api, host)`, `negotiate(...)`, all `diag::Status`; codes PLUGIN-LOAD-001 (versions or build ids), -002 (entry status), -003 (short table).
- `plugin::diag::Emitter`: `bind(id, version, prefix)`, `set_sink(Sink)`, `emit(const hf_diagnostic*)`, `emit_host(Diagnostic)`, `begin_callback()`/`end_callback() -> std::vector<PluginDiagnostic>`; `PluginDiagnostic{diagnostic, origin}`; `CallbackScope` RAII. The bridge wraps every plugin callback in begin/end and attaches the returned records to the command result.
- `abi::DeprecationRecorder`, `session_deprecations()`, `note_deprecated_call(slot, function, replacement)`.
- Codes: PLUGIN-REG-001 undeclared, -002 bad name, -003 outside init, -004 limit, -005 malformed (constants in `hefesto/plugin/abi/codes.hpp`); the registration functions themselves belong to CMD (commands) and IO (importers, exporters).

### MANIFEST
- `hefesto/plugin/manifest/manifest.hpp`: `diag::Outcome<ParsedManifest> parse_manifest(std::string_view bytes, const Limits& = {}, const ParseContext& = {})`; `ParsedManifest{Manifest manifest; std::vector<Diagnostic> warnings}` (one `PLUGIN-MAN-003` per unknown top-level key); `Manifest` holds every key with defaults applied (`hefesto` = `*`, script `platforms` empty = every platform) plus `provides_point()`, `supports_platform()`. `ParseContext::is_builtin_command` (the Runtime passes the session registry) adds the built-in-command prefix check; the Tcl namespaces are always checked. `Limits` names the Q-PLUGIN-16 caps once; `valid_id()`, `valid_prefix()` are exported for reuse.
- Reading is a bounded SAX pass over nlohmann (`plugin/manifest/bounded_json.hpp`): size, nesting, duplicate keys and string length stop the parse at the first violation; every refusal is `PLUGIN-MAN-002` with text ``plugin manifest key `<key>`: <reason>`` (`plugin.json` for whole-file caps and syntax; a nested duplicate under its top-level key). `schema` is checked before every other key, so a newer schema is `PLUGIN-MAN-001` whatever else it holds. Permission strings are checked against the permission table shape (PERM's `PermissionSet` remains the authority at load).
- `hefesto/plugin/manifest/semver.hpp`: `SemVer::parse/to_string/<=>` (strict 2.0.0, 64-bit components, 256-byte text), `Range::parse/contains/intersect/to_string` (npm subset, 1024-byte text, 64 alternatives × 64 comparators, intersection ≤ 4096 alternatives). `^`/`~` desugar to `>=v <next-0`; the implied upper bound never admits a pre-release (npm's rule: only a comparator the user wrote with the same core and a pre-release does).

### LOADER
- Namespaces: the lifecycle lives in `hefesto::plugin::registry` (where `abi::PluginSlot::runtime` points) and is re-exported as `plugin::Runtime`, `plugin::Services`, `plugin::Options`, `plugin::State`, `plugin::Instance`.
- `hefesto/plugin/registry/runtime.hpp`: `Runtime(Services, Options = {})`; `start()` (discover → verify → resolve the enabled set → `load_and_init`), `survey()` (discover + verify only), `discover()`, `resolve(requests) -> Outcome<Plan>` (active plugins pinned at their versions), `load_and_init(plan)`, `enable(id)`, `disable(id)` (active dependents disabled first, `PLUGIN-LOAD-016`), `state(id)`, `list()`, `info(id)`, `commands()`; `runtime_for(const cmd::CommandRegistry&)` finds the session's Runtime from a command handler. `Services{files, loader, commands, sink, platform, roots, builtins, host_version, factory, stored_enabled, store_enabled}`; `Options{plugins, safe_mode, developer_mode, extra_roots, only, yes_permissions, resolve_limits}`. `yes_permissions` nullopt is the desktop policy of D13 (declared permissions plus `PLUGIN-LOAD-017`); the CLI always passes a list (Q-PLUGIN-19, `PLUGIN-SEC-004`). A plugin whose dependency is not active stays `verified` with `PLUGIN-LOAD-004`; an unresolvable startup set loads the largest prefix (requests in id order) that resolves and reports each refusal.
- Loading is behind `Instance` (`init()`, `shutdown()`) and `InstanceFactory`; the default factory (`registry/native_instance.cpp`) builds one `abi::PluginSlot` per plugin (identity, declared kinds, granted `PermissionSet`, emitter bound to the session sink, `runtime`), calls the entry (`NativeLoader` after `plan_native_load`, or the built-in row), `abi::negotiate`, then `init` with `in_init` set; `shutdown()` calls the plugin's `shutdown`, removes every `<prefix>::*` command from the registry (`cmd::CommandRegistry::remove`, added append-only), frees host allocations, and keeps the Instance (the library stays mapped; `enable` re-runs `init`).
- `hefesto/plugin/registry/discovery.hpp`: `standard_roots(platform, home, xdg_data_home)`, `discover(files, roots, builtins, context) -> DiscoveryResult` (user, system, built-in, extra; first root wins; `PLUGIN-LOAD-011` for a manifest in the wrong directory; trust `unsigned` outside built-ins in R1). `hefesto/plugin/registry/resolve.hpp`: `resolve(candidates, requests, ResolveLimits{10000}) -> Outcome<Plan{chosen, order, steps}>` (pure; one step per candidate tried).
- `hefesto/plugin/loader/native_loader.hpp`: `NativeLoader{open(absolute path) -> Outcome<LibraryHandle>, symbol(handle, name) -> Outcome<void*>, platform()}`, `build_platform()`, `loader::is_system_library()`, `loader::plan_native_load(files, library, platform) -> Outcome<std::vector<Path>>` (local dependencies depth-first post-order, the plugin last; at most 256 libraries). `hefesto/plugin/loader/dependencies.hpp`: `dependencies(std::span<const std::byte>, DependencyLimits{64 MiB, 256, 64}) -> Outcome<DependencyList{format, needed, run_paths}>`.
- `hefesto/plugin/loader/builtin_table.hpp`: `BuiltinEntry{prefix, manifest_json, entry}`, `builtin_plugins()` defined only by the generated table of an executable (`src/core/src/plugin/loader/builtin_table.cmake`: `hefesto_add_builtin_plugin(<name> PREFIX MANIFEST SOURCES)`, `hefesto_builtin_plugin_table(<target> PLUGINS ...)`; `HEFESTO_BUILTIN_PLUGINS` empty by default); the core never calls it, hosts pass it in `Services::builtins`.
- `hefesto/plugin/registry/plugin_command.hpp`: `register_plugin_command(registry)` (one line in `cmd/all_commands.cpp`); refused through `cmd::refuse_host_access(..., HostAccess::trust)` for every origin that may not reach the host (script, key, plugin, agent), so `-c` lines and typed lines may use it and PDK/project scripts get `SCRIPT-SANDBOX-008` at their line.
- CLI: `src/cli/plugin_loader_posix.{hpp,cpp}` (`cli::PosixNativeLoader`, `dlopen(RTLD_NOW | RTLD_LOCAL)`, absolute paths only, never closed; also compiled into the desktop by one line), `src/cli/plugin_mode.{hpp,cpp}` (`PluginCliOptions`, `parse_plugin_option`, `runtime_options`, `host_roots`, `PluginSession` started in `Session::run` before `run_startup`, `run_plugin_argv`).

### PERM

- `perm::Kind`, `Permission{kind, host, optional}` (`parse`, `text`), `PermissionSet` (`parse(span<const string>)`, `all_fixed()`, `add`, `covers(Kind)`, `covers_host(host)`, `covers(Permission)`, `for_platform(platform)`, `sorted_texts()`), `valid_network_host`; PLUGIN-SEC-006.
- `diag::Status perm::require(const abi::PluginSlot&, Kind | const Permission&, std::string_view function)` and `hf_status require_or_report(abi::PluginSlot&, ..., function)` (emits PLUGIN-SEC-001 through the slot's emitter); `permission_refused(slot, function, permission)`.
- `perm::StateStore(platform::FileSystem&, platform::Path app_data)`: `path()`, `load() -> Outcome<State>`, `save(const State&) -> Status`, `kSynced = false`; `State{plugins: id -> PluginState{enabled, pinned_version, grant}}`, `Grant{permissions, key_id, kind, date}::covers(requested, key_id, kind)`, `consent_needed(grant, requested, key_id, kind) -> ConsentReason`, `make_grant`, `parse_state`, `serialize_state`; PLUGIN-SEC-002.
- `perm::CommandClass {read, mutate, file_write, denied}`, `class_permission(cls)`, `CommandClassTable::builtin()` (`classify(const cmd::Invocation&) -> Classification{cls, entry}`, `listed(name)`, `entries()`), `perm::classify(invocation)`, `admit(slot, invocation, project_root, function = "run_command", table) -> Status` (PLUGIN-SEC-001, -003), `inside_project(target, root)`, `security_setting(key)`; `ReadGuard(const undo::UndoLog&)::violated(log)` and `misclassified(command)` (PLUGIN-SEC-005). The bridge: `admit` before running; for `read`, a `ReadGuard` around the command and, on a violation, `abort_open_step`, `misclassified` and PLUGIN-SEC-001. `invocation.name` must be the name the registry resolved. The rows live in `perm/command_class_table.inc`; a new command needs a row (the enumeration test fails otherwise). `import` is `mutate`; `export` is `file-write` without a static target (refused) until IO asks for a target index.
- PLUGIN-SEC-004 (development root without `--yes-permissions`) is declared here for LOADER to emit.

### CMD

**As landed (round 1, BRIDGE workstream).** `plugin/bridge/`, namespace `hefesto::plugin::bridge`:
- `Schema`/`ArgSpec`/`ArgValue`/`ArgList`/`CommandDesc` (`schema.hpp`): the host form of a command, read once from `hf_command_desc` by `read_command_desc(const hf_command_desc*, prefix)` (`descriptor.hpp`; names `[a-z][a-z0-9_]{0,47}` for commands and arguments, `PLUGIN-REG-002`; 32 arguments, 256 enum values of 64 bytes, 4 KiB strings, 64 KiB help, `PLUGIN-REG-004`; unknown type, duplicate argument, default of kind LIST, `PLUGIN-REG-005`). Defaults are kept as command-line text and parsed at call time (a `coord` or `layer` default depends on the session).
- `parse_args(const Schema&, std::span<const std::string>, const ParseContext&) -> Outcome<ArgList>` (`args.hpp`): Q-PLUGIN-12; `coord` through `cmd::parse_distance` with the session's `editor::coordinate_units` (its "assuming 0" warning is a refusal), `layer` through `Technology::find_type` and passed as the long name, `cell` a loaded, non-internal cell; 1 MiB per value word; every refusal `PLUGIN-CMD-002` naming the argument.
- `format_result(const cmd::Value&)` = `cmd::Value::to_string()` (already the Q-PLUGIN-13 form); `canonical_invocation(desc, args, typed)` / `canonical_log_line(desc, args)` (`result.hpp`): every given or defaulted argument in schema order; `coord` is written `<n>i` (internal units with the suffix) so the line replays the same under any `units`/`snap`/`scalegrid` (regression test "Logged coordinates replay under other units"). The handler sets `CommandResult::logged_as`, so `CommandLog` records the canonical line.
- `make_command_handler(Session&, CommandDesc, PluginInvoke) -> cmd::Handler` and `register_plugin_command(CommandRegistry&, Session&, CommandDesc, PluginInvoke)` (`handler.hpp`). Plugin commands go into the exact-name table `cmd::kScriptClient`, which `resolve()` reaches by exact name only, so abbreviated lookup never matches them and no registry flag was needed; they are hidden from the layout client's listing (`help`).
- Undo group: a `StepMark` before the plugin call; on success `UndoLog::merge_since(mark, label)` makes the nested commands one step; on an error status or a result past its caps `roll_back_since(editor, mark, magic_compat)` merges, undoes and `discard_redo()`s (the rollback of `mcp/tools/undo_step.cpp`). Every nested `run_command` is a dispatcher command that closes its own step in `editor::post_command`, so the "open step" of D4 is never open when the plugin returns: **`UndoLog::abort_open_step` was not added** and `undo/` is unchanged. The group applies to `mutates: false` commands too (proposed row in the round-1 report).
- `Session` (`session.hpp`): `attach(cmd::Dispatcher&)` records the calling thread as the command thread (Q-PLUGIN-11); `on_command_thread()`; `Callback` (one per plugin callback, own command budget) and `Level` (one per `run_command`).
- `run_command(Session&, std::string_view line, const ClassCheck&) -> RunOutcome` (the core of `run_command_from_plugin`): thread check (`HF_E_WRONG_THREAD`, `PLUGIN-CMD-003`, no side effect), depth 16 (`HF_E_RECURSION`, `PLUGIN-CMD-006`), exactly one command (`ui::split_command_line`; `PLUGIN-CMD-007`), exact lookup (`HF_E_NOT_FOUND`), the class check (`ClassVerdict`; by default `perm::admit` against `Services::project_root`, `HF_E_PERMISSION` with PERM's `PLUGIN-SEC-001`/`-003`; a `read`-class command runs under `perm::ReadGuard` and is rolled back with `PLUGIN-SEC-005` if it changed the design), the scope check (`undo`/`redo` inside a plugin callback or a nested `run_command`, and any non-`read` command inside an exporter: `HF_E_PERMISSION`, `PLUGIN-SEC-001`), the budget of 1 000 000 commands per callback (`HF_E_LIMIT`, `PLUGIN-CMD-005`), then `Dispatcher::execute` with `Origin::plugin` inside a `cmd::ReplayedByOuterCommand` scope (the nested command is written to the logger, not to the replay history, because the plugin command's canonical line replays it). A failed built-in command answers `HF_E_INVALID_ARG`. A failed plugin command whose nested commands cleared the undo history cannot be rolled back; its diagnostic says so.
- Host functions (`bridge/install.cpp`): `register_command`, `run_command` (result text owned by the slot's `HostAllocations` until `release`). `begin_registration(slot, kind, cap, function)` and `refuse(slot, diagnostic)` (`registration.hpp`) are shared with io/.
- `values.hpp`: `to_plugin_args`, `from_plugin_value` (result caps through `ResultBudget`: 1 000 000 elements, 64 MiB, list depth 32; `PLUGIN-CMD-004`), `ValueTree` (host-owned `hf_value` trees for the snapshot queries).
- `Services { Session*, CommandRegistry*, FormatRegistry*, project_root, ClassCheck override }` bound per slot with `bind(slot, &services)` / `services_of(slot)` (`services.hpp`): the seam LOADER's `Runtime` fills; an unbound slot answers `HF_E_STATE`.

### IO

**As landed (round 1, BRIDGE workstream).**
- `plugin/io/` (`hefesto::plugin::io`): `ByteSource`/`FileSource` (size from `FileSystem::size`, so `PLUGIN-IO-003` is decided before any read; the bytes are read on the first read because `platform::FileSystem` has no ranged read yet, an open item), `HostIStream` (read, seek, size), `ByteSink`, `HostOStream` (cap checked before each write reaches the sink; the failure sticks), `AtomicOutput` (`<file>.hf-tmp` written empty at creation, appended in 1 MiB chunks, `commit()` renames over `<file>`, `abort()`/destructor removes it), `byte_cap(settings, key, default)` for `plugins.import.maxBytes` (4 GiB) and `plugins.export.maxBytes` (16 GiB) read from `EditorState::settings` (there is no central settings table to add rows to; the keys and defaults are constants in `streams.hpp`).
- `FormatRegistry::{add_importer, add_exporter, remove, find_importer, find_exporter, list, for_extension, validate}`: ids `<prefix>.<name>` with `<name>` `[a-z][a-z0-9_-]{0,47}`, extensions `.` plus 1-16 of `[a-z0-9_-]`, at most 32 per format, 64 importers and 64 exporters per plugin, 4 KiB strings; `for_extension` lists the built-in formats of `builtin_formats()` (magic, gds, oasis, cif, lef, def, each with its read and write command) first. `read_format_desc(const hf_format_desc&, prefix)` (`install.hpp`) for the host functions and the fuzzer.
- `plugin/cmd/` (`hefesto::plugin::io_cmd`): `register_import_command`, `register_export_command` (one line each in `cmd/all_commands.cpp`); the session's runtime attaches `IoServices { FormatRegistry*, bridge::Session* }` to its editor with `attach(editor, &services)`. Files go through `CommandContext::services().files` (the sandboxed file system for scripts). An import is one undo group with the bridge's rollback and the importer's own command budget; an export takes `snapshot::take(editor, -cell or edit cell)`.
- `plugin/snapshot/` (`hefesto::plugin::snapshot`): `take(EditorState&, const db::CellDef*) -> Snapshot` copies the cell, its hierarchy and the selection cell (`"(selection)"`), the layer table, the box and the edit cell under `DatabaseLock::Shared`; each cell keeps its tiles per layer type as rectangles in canonical enumeration order, from the type's home plane only (a contact is listed once; a split tile is listed by its bounding rectangle once per side, as `Plane::enumerate` reports it). `begin(snapshot, cell, layer, clip) -> optional<PaintIter>` and `PaintIter::next(cap, store)` copy ready rectangles (straight copy unclipped, filter and clip otherwise). `snapshot_open` (`command-thread`, `HF_E_WRONG_THREAD` elsewhere) snapshots the edit cell's hierarchy. Host functions in `snapshot/install.cpp` with the LIST layouts documented there; `hf_cell` is the snapshot cell index plus one (`io/handles.hpp`, which also defines `hf_istream_s`, `hf_ostream_s`, `hf_snapshot_s`, `hf_paint_iter_s`).
- `bench/plugin/paint_enum.cpp` (`HEFESTO_BUILD_PLUGIN_BENCH`): task 4.5; the C ABI path reads ready rectangles, so it runs well under the core's plane walk; the wrapper ratio is measured against it.

### SDK

### SAMPLES

## Risks / Trade-offs

- **In-process native plugins can crash Hefesto** (Q-PLUGIN-2). Mitigated by breadcrumbs, safe mode and the next-launch prompt; the out-of-process spike in R4 measures the cost of isolation for later.
- **The CryptoKit shim needs Swift in the macOS build.** Shared with `m13-operations` (Q-TAPEOUT-154). If the macOS CI cannot build it, libsodium on macOS is the fallback, a D-13 deviation raised with the user once for both changes.
- **`abort_open_step` touches undo.** Kept to one function, reviewed by the UNDO owner; covered by PLUGIN-CMD-02 and a unit test that checks no redo entry remains.
- **Command classification drifts as commands are added.** The enumeration test fails the build until a new command is classified.
- **Provisional ABI churn breaks out-of-tree plugins during development.** Intended: the build id makes the refusal explicit, and the samples are rebuilt in tree.
- **Parallel M13 changes.** The sign-off seam is a stub until that change lands; the operations seam is one function.

## Migration Plan

No user data exists for plugins. The settings keys of D4 are new. `state.json` is created on first use. The ABI baseline is created at the exit; there is nothing to migrate before it.

## Open Questions

None. Behaviour found undecided during implementation becomes a new Q-PLUGIN row (D1).

## Decisions this design depends on

| Entry | Approved option | Where |
|---|---|---|
| P-20 | Plugin and extension API | all |
| D-13 | CryptoKit/URLSession on Apple, libsodium/libcurl on Linux | D17 |
| Q-TAPEOUT-154 | (a) one Ed25519 and SHA-256 module `src/platform_crypto/` for updates and plugins | D17 |
| X-3 | Sandboxed Tcl on all platforms | D19, D24 |
| Q-PLUGIN-1 | (a) C ABI plus C++20 wrapper | D5, D6, D16 |
| Q-PLUGIN-2 | (a) in process, breadcrumbs, safe mode; spike (b) | D15, task 28.4 |
| Q-PLUGIN-3 | (a) disable library validation; code-signed dylibs | D7, D17 |
| Q-PLUGIN-4 | resolved 2026-11-07: user-installed script plugins on iPad, curated fallback | D24 |
| Q-PLUGIN-5 | (a) any licence; bundled plugins Apache-compatible | D2 |
| Q-PLUGIN-6 | (a) fixed node set | D20 |
| Q-PLUGIN-7 | (c) official and federated catalogs | D17 |
| Q-PLUGIN-8 | (a) `run_command` only | D19 |
| Q-PLUGIN-9 | (a) provisional 1.0 with build id | D5 |
| Q-PLUGIN-10 | (a) host loader with dependency pre-resolution | D7 |
| Q-PLUGIN-11 | (a) the dispatcher's thread | D9 |
| Q-PLUGIN-12 | (a) named arguments only | D10 |
| Q-PLUGIN-13 | (a) Tcl-form results, canonical log line | D10 |
| Q-PLUGIN-14 | (a) plugin-only `import`/`export`, atomic output | D11 |
| Q-PLUGIN-15 | (a) host streams with host caps | D11 |
| Q-PLUGIN-16 | (a) input caps | D14 |
| Q-PLUGIN-17 | (a) prefixed codes, `PLUGIN-DIAG-001` rewrite | D12 |
| Q-PLUGIN-18 | (a) command class table plus undo guard | D13 |
| Q-PLUGIN-19 | (a) local `state.json`, CLI `--yes-permissions` for dev roots | D13 |
| Q-PLUGIN-20 | (a) one counter per plugin, re-enable allowed | D15 |
| Q-PLUGIN-21 | (a) mapped breadcrumb file, `last_breadcrumb()` seam | D15 |
| Q-PLUGIN-22 | (a) `plugin` command plus argv mode | D8 |
| Q-PLUGIN-23 | (a) Plugin Manager window | D18 |
| Q-PLUGIN-24 | (a) strict in-core ZIP | D17 |
| Q-PLUGIN-25 | (a) shared platform crypto module (Q-TAPEOUT-154) behind an adapter | D17 |
| Q-PLUGIN-26 | (a) no built-ins in Desktop 1.0; tested table | D7 |
| Q-PLUGIN-27 | (a) Tcl allocation accounting patch | D19 |
| Q-PLUGIN-28 | (a) batched pull of paint | D16 |

### As landed (R1): INTEGRATION

- **Runtime wiring (D4).** `plugin::Runtime` owns the session's `bridge::Session`, `io::FormatRegistry`, the `bridge::Services` bound to every slot it creates (`bridge::bind` in `make_slot`, before `hf_plugin_entry`; unbound in `~NativeInstance`) and the `io_cmd::IoServices` attached to the editor. `Runtime::attach(dispatcher, project_root)` runs on the dispatcher's thread before `start()` and records it as the command thread (Q-PLUGIN-11); `detach()` (also in the destructor) undoes it. Disabling a plugin removes its commands (LOADER) and its formats (`formats.remove(prefix)`). `hefesto-cli` attaches with the `--project` folder, else the working directory (Q-PLUGIN-43). The desktop creates no Runtime yet (R2/R4, D13).
- **Undo (supersedes the `abort_open_step` text of the Undo bullet, D4 and the risk list).** `UndoLog::abort_open_step` was not added; the group is a step mark merged with `merge_since` and rolled back with `discard_redo` (Q-PLUGIN-40). `undo/` is unchanged.
- **Command table (supersedes "the registry entry is flagged `exact_only`" in D10).** Plugin commands live in the exact-name table `cmd::kScriptClient` (Q-PLUGIN-32); no registry flag was added.
- **History.** `cmd::CommandLog` no longer records commands with origin `plugin` (the nested commands a plugin runs through `run_command`): the plugin's canonical line replays them (Q-PLUGIN-13). Regression test "Commands a plugin runs are not replayed twice".
- **Classes (supersedes "`export` is `file-write` without a static target" in the PERM contract).** `ClassEntry::target_arg` takes `perm::kTargetLastArg` (-2) for a command whose output path is its last argument; `export` uses it, and `import -list` / `export -list` are `read` (Q-PLUGIN-43).
- **Tests across workstreams.** `tests/unit/plugin/cli/` is built (`cli` in the subdirectory list), and `plugin_fixture_test_host` loads the `viafix`, `undeclared`, `many_commands` and `foreign_build_id` built-ins through a Runtime attached to a real dispatcher ("Undeclared extension point", "Too many commands", PLUGIN-PROV-01, the undo step, disable and enable). `scripts/check_requirement_coverage.py` also scans `tests/sdk`.
- **Golden.** `plugin_cases.py --stage` takes several roots and `--if-built`; `tools/golden/CMakeLists.txt` stages the samples' and viafix's roots in the setup test `golden-plugin.stage` (fixture of the PLUGIN replays), and the CI replay step stages before `replay.py`.
- **SDK.** `hf::PaintIter::next` writes `struct_size` into the first element only; the host reads the stride from it and fills every element (the 4.5 wrapper target).
- **Still open for other owners.** `diag::Diagnostic` has no origin field (the bridge carries it); plugin commands registered after the project interpreter is bound are not defined in Tcl until rebinding (BINDING; affects `plugin enable` mid-session); `platform::FileSystem` has no ranged read (`io::FileSource` reads the whole input after the size check); the enabled state is not yet stored in `state.json` from `hefesto-cli plugin enable|disable` (PLUGIN-LOAD-014); no preference-sync list exists to exclude `state.json` from.

### As landed (R2): THREAD and FAULT

Workstream RUNTIME (branch `m13-plugins-round2-runtime`; tasks 3.5, 10.7, 12.1-12.5).

**ABI round 2 (`hefesto/plugin.h`, provisional 1.0).** Appended after `HF_FN_OSTREAM_WRITE`, every earlier index kept; `HF_FN_COUNT_1_0` is 31 (22 in R1; the build id tells older plugins apart, Q-PLUGIN-9); `sizeof(hf_host_api)` = 40 + 8 × 31; `hf_plugin_api` unchanged (`HF_PLUGIN_API_SIZE_1_0` 56). New type `typedef hf_status (*hf_task_fn)(hf_ctx ctx, void* user, hf_task task)`.

| Index | Member | Signature | Thread | Permission |
|---|---|---|---|---|
| 22 `HF_FN_POST_COMMAND` | `post_command` | `(hf_ctx, hf_str line)` | any-thread | the command's class, checked when it runs |
| 23 `HF_FN_SUBMIT_TASK` | `submit_task` | `(hf_ctx, hf_task_fn run, void* user, hf_str name)` | any-thread | none |
| 24 `HF_FN_TASK_PROGRESS` | `task_progress` | `(hf_ctx, hf_task, double fraction, hf_str message)` | any-thread | none |
| 25 `HF_FN_TASK_CANCELLED` | `task_cancelled` | `(hf_ctx, hf_task, bool* out)` | any-thread | none |
| 26 `HF_FN_REGISTER_PANEL` | `register_panel` | `(hf_ctx, const hf_value* panel)` | init-only | `ui.panel` |
| 27 `HF_FN_PANEL_SET` | `panel_set` | `(hf_ctx, const hf_value* update)` | any-thread | `ui.panel` |
| 28 `HF_FN_OVERLAY_PUBLISH` | `overlay_publish` | `(hf_ctx, const hf_value* dataset)` | any-thread | `ui.overlay` |
| 29 `HF_FN_OVERLAY_CLEAR` | `overlay_clear` | `(hf_ctx, const hf_value* which)` | any-thread | `ui.overlay` |
| 30 `HF_FN_TEST_DEPRECATED` | `test_deprecated` | `(hf_ctx)`, `HF_DEPRECATED("has_fn")` | any-thread | none |

`test_deprecated` is test-only: it exists so that PLUGIN-VER-03 runs end to end (one `PLUGIN-DEPR-001` per plugin, function and session, naming `has_fn`); plugins never call it. Host code that names the member (traits, the table, the trampoline) is compiled between `HEFESTO_PLUGIN_ALLOW_DEPRECATED_BEGIN/END` (`abi/host_table.hpp`), and the table is copied with `memcpy` because clang reports the implicit copy of a struct with a deprecated member. The SDK mirrors the table in `plugin.hpp`: `hf::Host::post(line)`, `hf::Host::submit(name, TaskBody)` where `TaskBody` is `std::function<hf::Status(hf::Host&, hf::Task&)>` and the move-only `hf::Task` (the running task's view) has `progress(fraction, message)` and `cancelled()`; `hf::Panel(host).add(tree)/.set(update)` and `hf::Overlay(host).publish(dataset)/.clear(name)` take `hf::Value` trees. (`submit` returns `hf::Result<void>`: the C function hands no handle back, so the `hf::Task` lives in the body.) `hf::Host` carries the plugin's prefix, so an exception escaping a task body becomes `<PREFIX>-EXCEPTION-001` and `HF_E_INTERNAL`.

**Hooks for SCRIPT, PANEL and OVERLAY (wired by integration).**
- `bridge::Services` (per-slot bound services, `hefesto/plugin/bridge/services.hpp`) has `ValueHook register_panel, panel_set, overlay_publish, overlay_clear`, with `using ValueHook = std::function<hf_status(abi::PluginSlot& slot, const hf_value* value)>`. The bridge implements the four `HF_FN` slots (`bridge/install.cpp`): the trampoline's state check, then the permission (`ui.panel` / `ui.overlay`, PLUGIN-SEC-001), then for `register_panel` the registration checks (`in_init`, declared kind `panel`, at most `kMaxPanelsPerPlugin` = 64; the hook counts the panel, see "As landed (R2): INTEGRATION") and for `overlay_publish` the declared kind `overlay` (PLUGIN-REG-001), then the hook; an empty hook answers `HF_E_UNSUPPORTED` with `CORE-NOTIMPL-014`. The value is borrowed for the call. The runtime's services are `Runtime::bridge_services()`; PANEL/OVERLAY set the hooks there before `start()`. (`has_fn` answers true for the four slots even while a hook is empty.)
- `registry::Services::script_factory` (`InstanceFactory`): the default factory sends manifest kind `script` (not built-in) to it; empty, the plugin fails with `PLUGIN-LOAD-018` (`<id> <version> is a script plugin; script plugins are not available on this host`). `LoadRequest::runtime` gives the factory the loading `Runtime` (its `bridge_services()`, `threads()`, `breadcrumb()`).
- Script callbacks reuse `bridge::invoke(slot, fault::CallbackKind::script, call)`; panel and overlay callbacks use `CallbackKind::panel` / `overlay`.

**THREAD (`plugin/thread/`, Q-PLUGIN-50, -51, -52).**
- `thread::Threads` (one per Runtime: `PostQueue` + `Tasks`), reached from host functions through `bridge::Services::threads`. `Runtime::Services::tasks` is the host's `platform::TaskExecutor` (hefesto-cli passes its session's thread pool); null, the runtime keeps a pool of 2.
- `post_command`: the line is checked at once like a `run_command` line (UTF-8, no NUL, 1 MiB: `PLUGIN-CMD-002`, `HF_E_LIMIT` past it); at most `kMaxPostedPerPlugin` = 10 000 lines wait per plugin (`PLUGIN-THR-002`). `Runtime::attach` adds a hook to the editor's post-command update (`ui::UiState::update_handlers`); after each command it calls `Runtime::drain()`, which on the command thread, outside any plugin callback, nested `run_command` and `cmd::ReplayedByOuterCommand` scope, first disables the plugins that faulted and then runs the lines that were waiting when it started (later posts wait for the next boundary). Each line runs through `bridge::run_posted`: one command, exact lookup, PERM's class check for the posting plugin (`bridge::class_check_for`), then `Dispatcher::execute` as a top-level command with `Origin::plugin` and `source` = `plugin:<id>@<version>`: its own undo step, written to the history. A refusal or failure is `PLUGIN-THR-001` through the plugin's emitter. `Threads::stop(slot)` drops the plugin's lines (`PLUGIN-THR-004`).
- `submit_task`: at most `kMaxTasksPerPlugin` = 64 queued or running (`PLUGIN-THR-003`); each runs exactly once through `bridge::invoke(..., CallbackKind::task, ...)` on the executor, also when it is cancelled before it starts (the plugin owns `user` until its function returns; skipping it leaked the C++ wrapper's task record); `hf_task` is valid only while the body runs (`PLUGIN-THR-005` otherwise; also a fraction outside [0, 1]); an error other than `HF_E_CANCELLED` is `PLUGIN-THR-006`. `NativeInstance::shutdown` calls `Threads::stop(slot)` first (tasks cancelled, then joined; new ones `HF_E_STATE`), a failing `init` calls it before marking the slot failed (so the tasks it submitted can still call `task_cancelled`), and `init` resumes them; `~Runtime` joins every task.
- Exporters (Q-PLUGIN-51): `io_cmd::IoServices::executor`; `export` takes the snapshot on the command thread (Q-PLUGIN-47), opens the exporter's callback and read-only scope (Q-PLUGIN-46), and runs the exporter with `bridge::Session::run_delegated` on a worker. While it waits, the command thread serves the worker's `run_command` calls (`Session::call_on_command_thread`), so the read-only scope and the budget hold; the worker may use its streams (`Session::acts_for_command_thread`); `snapshot_open` from it stays `HF_E_WRONG_THREAD`.
- `bridge::invoke` (`bridge/invoke.hpp`): around every callback (command handlers, importers, exporters, tasks, `init`, `shutdown`) it opens and closes the breadcrumb record, times the call with the monotonic clock when it runs on the command thread (`PLUGIN-PERF-001` past `Services::long_callback`, 2 s; `Services::clock` for tests), and feeds the fault counter.

**FAULT (`plugin/fault/`, Q-PLUGIN-20, -21, -53, -54).**
- `fault::Counter` in `abi::PluginSlot::faults`: `HF_E_INTERNAL` or a status outside the documented set increments, anything else resets; the call that reaches 5 emits `PLUGIN-FAULT-001` (in the callback's records, so the failing command's result carries it) and calls `Services::on_fault_limit`; the runtime then disables the plugin (and its dependents) between two commands with `disable_impl(id, store = false)`: nothing is written to `state.json`. `plugin enable` re-runs `init`, which resets the counter.
- `fault::Breadcrumb` over a `plugin::BreadcrumbStore` span of 4 KiB: a 256-byte header (`HFBC`, layout 1, `clean`) and 15 slots of 256 bytes (open, kind, id up to 128 bytes, version up to 64, sequence); each open callback claims a free slot (a callback that finds none writes no record) and the open record with the highest sequence names the crash. `Runtime` starts a session in the span when it is created and marks it clean when destroyed. `plugin::MemoryBreadcrumbStore` for iPadOS and tests.
- `fault::check_previous_session(store)` (call before creating the Runtime) returns the previous session's open record and keeps it for `plugin::last_breadcrumb()`, the seam the m13-operations crash reporter reads; `fault::previous_session_warning(record)` is `PLUGIN-FAULT-002`.
- `src/cli/plugin_breadcrumb_posix.{hpp,cpp}`: `cli::PosixBreadcrumbStore::open(path, error)` maps `<app state>/plugins/breadcrumb` (`ops::state_dir()`, so `HEFESTO_STATE_DIR` moves it) `MAP_SHARED`; `read(path)` copies it without mapping. hefesto-cli (`PluginSession`) reports an open record before plugins load (the session maps the file only when its first native plugin loads; see the CI fix under "Review fixes (R2, PR #198)") and still loads them unless `--no-plugins` (which only reads the file) or `--safe-mode`; a file that cannot be mapped is `PLUGIN-FAULT-003` and the session keeps the breadcrumb in memory. The desktop links the same file (open item for integration). Two processes of one user share the file; the last session to start owns it.
- Measured: breadcrumb open+close 11 ns per callback at -O2 on the development Mac (`bench/plugin/breadcrumb_write.cpp`, `hefesto-bench-plugin-breadcrumb --gate`, target 50 ns).

Decisions raised by this workstream (reported for recording; implemented with the recommended option, identical in both `magic-compat` modes): Q-PLUGIN-50 (caps: 10 000 waiting posted lines and 64 tasks per plugin), Q-PLUGIN-51 (exporters on a worker with the command thread serving their `run_command`), Q-PLUGIN-52 (posted commands: drained from the post-command update, class checked when run, failures as `PLUGIN-THR-001`, dropped when the plugin stops), Q-PLUGIN-53 (breadcrumb layout with 15 per-callback slots), Q-PLUGIN-54 (the fault counter counts `init`, `shutdown` and tasks too; the session-only disable happens between commands and takes dependents with it).

### As landed (R2): SCRIPT

- **Module.** `plugin/script/` (`hefesto::plugin::script`; inside `hefesto::plugin` this namespace hides `hefesto::script`, so the scripting core is written `hefesto::script::…` there). Public headers: `script/script_plugin.hpp` (`Host`, `make_instance`, `make_factory`, `as_script_plugin`, `ScriptPlugin`), `script/limits.hpp` (`LimitRule`, `limit_value`, `Limits`, `resolve_limits`), `script/policy.hpp` (`PolicyInputs`, `plugin_data_dir`, `make_policy`), `script/codes.hpp` (PLUGIN-SCR-001..008). `install.cpp` is the scaffold's no-op installer: script plugins add no host function.
- **Loader seam.** `diag::Outcome<std::unique_ptr<registry::Instance>> script::make_instance(const registry::LoadRequest&, const script::Host&)`; `registry::InstanceFactory script::make_factory(script::Host)`. `Host{files, app_data, developer_mode, bridge, editor, settings, user_picked}`: `files` is required; a null `bridge` is `registry::runtime_for(*request.commands)->bridge_services()`, a null `editor` that session's editor, null `settings` the editor's `SettingsStack`. A host without files, bridge or editor, a non-script manifest or an empty `entry` is refused with PLUGIN-SCR-006. The Runtime's script factory (RUNTIME, `registry::Services::script_factory`) is wired in `src/cli/plugin_mode.cpp` with one line (integration).
- **ScriptPlugin** (a `registry::Instance`, non-movable): one `abi::PluginSlot` for the plugin's life (identity, declared kinds, grants, emitter bound to the request's sink, `bridge::bind` to the session's services, `plugin_api.release` freeing the `bridge::ValueTree` results) and, per `init()`, a new interpreter from `hefesto::script::create_project_interpreter(editor, make_policy(grants, …))`. `init()` evaluates the entry script (read through `Host::files`, `info script` set to its path) with `slot.in_init`; `shutdown()` runs the `on_shutdown` hook, removes the plugin's commands and formats, releases its handles and host allocations and deletes the interpreter (state `disabled`); `init()` after it recreates everything. `reload()` (developer mode only, PLUGIN-SCR-007) is `shutdown()` then `init()` with the entry read again. Accessors: `slot()`, `limits()`, `interpreter()`, `memory_balance()`, `generation()`.
- **Registrations share the C path.** Every `hefesto::plugin::*` command calls `slot.host_api` (the trampolines: state, thread and permission checks, PLUGIN-SEC-001). `register_command` builds an `hf_command_desc` whose handler is a C function of this module (`user` = a stable `Binding`), so argument parsing, the undo group and rollback, result caps and the canonical log line are `bridge::make_command_handler`'s; importers and exporters go through `register_importer`/`register_exporter` the same way. A host refusal is a Tcl error `hefesto::plugin::<command>: <HF_E_*>: <code> <text>`.
- **Tcl namespace** (`tcl_api.cpp`; editor stubs `src/sdk/tcl/hefesto-plugin.tcl`; Q-PLUGIN-57, -58): `register_command name argspec body ?-help? ?-mutates?` (argspec items `{name type ?required|optional? ?-default v? ?-help h? ?-values list?}`, types int double string bool coord layer cell enum; the body runs as a procedure with one local variable per argument), `register_importer id extensions body ?-name? ?-kind?` (variable `in`), `register_exporter id extensions body ?-name? ?-kind?` (variables `snapshot cell out`), `on_shutdown body`, `run_command line`, `emit_diagnostic severity code text ?-cell -x -y?`, `snapshot_open`, `snapshot_tech`, `snapshot_cell_find`, `snapshot_cell_info`, `snapshot_children`, `snapshot_labels`, `snapshot_properties`, `snapshot_selection` (Tcl lists in the LIST layouts of `snapshot/install.cpp`), `snapshot_paint snapshot cell layer ?clip?` (≤ 1 000 000 rectangles), `istream_read in ?count?` (≤ 16 MiB), `istream_seek`, `istream_size`, `ostream_write`, `release`, `host_version`, `has_fn`. `post_command`, `register_check`, `register_panel`, `register_overlay`, `register_pdk_item`, `panel_set`, `overlay_publish` answer CORE-NOTIMPL-014 until their owners wire them. Handles are words (`snapshot1`, `istream2`); a callback's streams and an exporter's snapshot are borrowed for the callback. The interpreter has no `magic::` (Q-PLUGIN-8).
- **Sandbox policy** (`make_policy`): the install folder read-only; `files.read|write:plugin-data` → `<app data>/plugin-data/<id>/` read-only or writable (created when writable); `files.*:user-picked` → the files `Host::user_picked()` lists when the interpreter is created; `project.read` → the project folder read-only, `project.write` adds `<project>/plugins/<id>/` writable; no stdin, empty `env`, no source gate; `limits.time_limit` = the plugin's time limit.
- **Callbacks.** One callback is one top-level evaluation in the plugin's interpreter (`Origin::plugin`) with the plugin's allocation account current (suspended while `run_command` runs host commands). Outcomes: the account exceeded → PLUGIN-SCR-003 `plugin memory limit exceeded`, `HF_E_LIMIT`; the evaluation limit (SCRIPT-TCL-003, or `time limit exceeded` in a nested evaluation) → PLUGIN-SCR-002 `plugin time limit exceeded`, `HF_E_LIMIT`; another Tcl error → PLUGIN-SCR-001 located at the entry script and Tcl's line, `HF_E_INTERNAL`. SCRIPT-SANDBOX-* denials are re-emitted through the slot (origin `plugin:<id>@<version>`).
- **Limits** (Q-PLUGIN-55, -56): `plugins.script.timeLimitSeconds.<id>` (default 10, 1–600) and `plugins.script.memoryLimitMiB.<id>` (default 512, 16–16384), read from the editor's `SettingsStack` at load; out of range clamped, not a whole number ignored, each with a PLUGIN-SCR-004 warning to the sink. There is no central settings table: the keys and defaults are constants in `limits.hpp`.
- **Memory accounting** (Q-PLUGIN-27): `third_party/patches/tcl/0003-alloc-accounting.patch` (listed in `cmake/Tcl.cmake`) wraps `TclpAlloc`/`TclpRealloc`/`TclpFree` with a 16-byte size header and charges or credits the calling thread's `TclAllocAccount` (`TclSetAllocAccount`; `Tcl_Obj` storage of the per-thread cache counts `sizeof(Tcl_Obj)`); past the limit the allocation succeeds and, at the next command boundary (`TclAllocAccountPoll` next to the async checks of `TclExecuteByteCode` and `TEOV_Done`), `exceededProc` calls `Interpreter::request_interrupt()` (an unwinding cancel `catch` cannot absorb). C++ sees the account through `plugin/script/accounting.hpp` without `tcl.h`. A free is credited to whichever account is current, so the balance is what the plugin's callbacks hold. Once the plugin's outermost callback ends, the interpreter is deleted and recreated and the entry script evaluated again with registrations re-bound (an existing command keeps its schema and gets the new body; Q-PLUGIN-59); a second failure leaves the plugin answering `HF_E_STATE` with PLUGIN-SCR-008 until reload or re-enable.
- **Fuzz.** `tests/fuzz/fuzz_plugin_script_api.cpp` (seeds `tests/fuzz/corpus/fuzz_plugin_script_api/`): an input is a plugin's entry script (1 s, 16 MiB limits); `fz::go`, the `fz.data` importer and exporter run when registered; the filesystem audit aborts on any host path outside the plugin's folder. Its line in `tests/fuzz/CMakeLists.txt` is PANEL/OVERLAY's.
- **Open for other owners.** The `script_factory` wiring line in `src/cli/plugin_mode.cpp`; `post_command`, panels and overlays in the Tcl namespace (THREAD, PANEL, OVERLAY: replace the CORE-NOTIMPL-014 rows in `tcl_api.cpp` with calls to the new host functions); exporters must stay on the command thread for script plugins (an interpreter belongs to its thread); a `plugin reload <id>` command (LOADER) calling `ScriptPlugin::reload`; files picked mid-session reach a running interpreter only after reload (the sandbox policy is fixed at creation; TCL would need a root-adding hook); `THIRD_PARTY_NOTICES.md` line for patch 0003 (INTEGRATION).

### As landed (R2): PANEL and OVERLAY

Toolkit-free models of D18/D20 (tasks 14.1, 14.3 core part, 15.1); the desktop hosts (14.2, 15.2) are not started. Both modules behave the same with `magic-compat` ON and OFF.

- **Value layout.** A panel tree and a dataset are `hf_value` property lists, `[head key value ...]` (keys unique, unknown keys refused), read within each value's `struct_size` and with the first item's stride (`plugin/panel/value_reader.{hpp,cpp}`, internal, shared by both modules). The node and item layouts are the file comments of `hefesto/plugin/panel/tree.hpp` and `hefesto/plugin/overlay/dataset.hpp`. Image payloads (`rgba`, `png`) are STRING values read as raw bytes (Q-PLUGIN-61).
- **`panel::Tree`** (`tree.hpp`): pre-order `nodes()` (root first, `children` as indexes), `variables()` typed by their initial value (`Scalar` = int64, double, string, bool), `find_node(id)`, `find_variable(name)`, `accepts(index, value)` (choice membership), `expand_command(button, values)` (`$name` → one Tcl word, Q-PLUGIN-63); `read_tree(const hf_value*) -> Outcome<Tree>`. Caps: D20 (10 000 nodes, depth 32, 100 000 table cells per tree, 4096-pixel sides, 16 MiB PNG, 16 series of 1 000 000 points) plus Q-PLUGIN-60 (1024 variables, 256 columns, 256 choice values of 64 bytes, 16 000 000 plot points and 64 MiB of images per tree; strings: 4 KiB ids and titles, 64 KiB label text, 1 MiB commands and string variables). No PNG decoder exists in the core (the display export code only encodes): the PNG signature and IHDR size are checked with `mcp::image::png_size` and the bytes are kept for the desktop host to decode.
- **`panel::Registry`** (`registry.hpp`), one per session, thread-safe: `Registry(Options{headless, UiDispatcher*, EventSink})`; `add`, `replace` (values reset to the new tree's, Q-PLUGIN-64), `set_values` (all or nothing; Q-PLUGIN-64), `remove_plugin(id)` (disable, unload, failed init), `count`, `panel -> optional<PanelState{tree, values, revision}>`, `list`, `revision`; host side `press(plugin, panel, node)` and `change(plugin, panel, variable, value)` post one `Event{kind pressed|changed, plugin, panel, node, variable, value, command}` through `UiDispatcher::post`, so the sink runs on the UI thread; headless: both answer false and post nothing (14.3).
- **`overlay::Dataset`** (`dataset.hpp`): `id`, `name`, `unit`, `kind` (`region_scalars`, `markers`, `edges`, `net_scalars`), `min`/`max`, `colour_map` (one of `palette_names()`: the `view3d/overlay` maps `heat` and `diverging`), `cell`, `times`, `items` (`geometry`, `rect`, `label`, `values` one per time step); a non-finite value is no data. `read_dataset(const hf_value*) -> Outcome<Dataset>`. Caps (Q-PLUGIN-62): 2^22 geometry points per dataset (a net counts one), 4096 polygon vertices, 1024 time steps, 2^24 samples (items × steps), 4 KiB strings; 64 datasets per plugin (Q-PLUGIN-16 "64 overlays", `PLUGIN-REG-004`).
- **`overlay::Store`** (`store.hpp`), one per session, any thread: `publish(plugin, Dataset)` (same id replaces), `clear(plugin, id)`, `remove_plugin(id)`, `count`, `find -> shared_ptr<const Dataset>`, `datasets() -> vector<Published{plugin, dataset}>` sorted by (plugin, id), `revision()`, `headless()` (publication stays on; drawing is the host's). Nothing of a dataset reaches a cell: test "Overlay is not saved (core part)" saves `top` with and without a published dataset and compares the bytes.
- **Hooks for RUNTIME (`bridge::Services` register_panel / panel_set / overlay_publish / overlay_clear).** Each takes the calling slot and the plugin's value and answers an `hf_status`, after emitting its refusal through `slot.emitter` (text prefixed with the function name):
  - `hf_status panel::register_from_value(panel::Registry&, abi::PluginSlot&, const hf_value*)`: `bridge::begin_registration(slot, panel, 64, "register_panel")` (PLUGIN-REG-003/-001/-004), `read_tree`, `Registry::add`, then `++slot.registrations[panel]`.
  - `hf_status panel::set_from_value(panel::Registry&, abi::PluginSlot&, const hf_value*)`: `["panel" ...]` replaces the panel of that id; `["set" "panel" ID "values" [[NAME VALUE] ...]]` sets variables; any time, any thread.
  - `hf_status overlay::publish_from_value(overlay::Store&, abi::PluginSlot&, const hf_value*)`: `overlay` must be declared (PLUGIN-REG-001, `HF_E_UNDECLARED`); any time, any thread.
  - `hf_status overlay::clear_from_value(overlay::Store&, abi::PluginSlot&, const hf_value*)`: a STRING id clears that dataset (PLUGIN-OVL-003, `HF_E_NOT_FOUND`); a null value or NONE clears all of the plugin's.
  - Each also exists without the first argument, using the registry or store bound to the slot with `panel::bind(slot, Registry*)` / `overlay::bind(slot, Store*)` (`registry_of`, `store_of`; unbound: `HF_E_STATE`), the same pattern as `bridge::bind`. RUNTIME owns one `panel::Registry` and one `overlay::Store` per session, binds (or captures) them for every slot before `init`, unbinds in `~NativeInstance`, and calls `remove_plugin(id)` on both when it disables or unloads a plugin. Statuses: PLUGIN-PANEL-001 and PLUGIN-OVL-001 `HF_E_INVALID_ARG`, -002 `HF_E_LIMIT`, -003 `HF_E_NOT_FOUND`.
- **Codes.** `plugin/panel/codes.inc` (PLUGIN-PANEL-001..003) and `plugin/overlay/codes.inc` (PLUGIN-OVL-001..003), included from `plugin/codes.cpp` behind `__has_include` (two guarded lines each; RUNTIME's guarded lines replace them at integration).
- **Fuzz.** `fuzz_plugin_panel_tree` and `fuzz_plugin_overlay_dataset` read the text form of `tests/unit/plugin/panel/value_text.hpp` (included by relative path), register or publish, check every cap on what was accepted and the code on what was refused, then send the same value as an update or clear.

### As landed (R2): INTEGRATION

Branch `m13-plugins-round2` merges RUNTIME, SCRIPT, PANEL/OVERLAY and HARNESS/DESIGN/GOLDEN/DOCS (task 28.1). Conflicts: `plugin/codes.cpp` (RUNTIME's `__has_include` lines kept, the duplicates of SCRIPT and PANEL/OVERLAY dropped), `docs/diagnostics/codes/plugin.md` (all sections kept; the generated table re-sorted), and this file (all subsections kept).

- **Panel and overlay hooks.** `registry::Runtime` owns one `panel::Registry` and one `overlay::Store` (`panels()`, `overlays()`) and sets `bridge::Services::register_panel`, `panel_set`, `overlay_publish` and `overlay_clear` in its constructor to `panel::register_from_value` / `set_from_value` and `overlay::publish_from_value` / `clear_from_value` over them (captured, so no per-slot `bind` is needed). A plugin's panels and datasets are removed when it is disabled or its `init` fails (`Runtime::drop_ui`). `Services::panel_dispatcher` and `panel_events` feed `panel::Registry::Options`; a null dispatcher (hefesto-cli) makes the registry headless. The desktop passes its UI dispatcher with the panel host (14.2).
- **Panel count fix.** Both the bridge's `register_panel` and the hook incremented `slot.registrations[panel]`, so the 33rd panel was refused with PLUGIN-REG-004; the bridge no longer counts (the hook does, after `Registry::add`). Regression test `tests/unit/plugin/registry/ui_hooks_test.cpp` "Panels per plugin through the host table: 64 registered; the 65th refused" (both modes).
- **Script factory.** `src/cli/plugin_mode.cpp` sets `Services::script_factory = script::make_factory(Host{files, <app data>, developer_mode})`; the bridge, editor and settings come from the attached session.
- **Script exporters stay on the command thread** (Q-PLUGIN-51): a script plugin's interpreter belongs to the thread that created it, so `abi::PluginSlot::command_thread_only` (set by `script::ScriptPlugin`) makes `io::install` register its exporters with `FormatRegistry::Exporter::command_thread`, and `run_exporter` runs those inline. Regression test "A script exporter runs on the command thread when the session has an executor" (both modes; before the fix `snapshot_open` in the exporter answered `HF_E_WRONG_THREAD` on the worker and the export failed).
- **`hefesto::plugin::post_command`** in the Tcl namespace calls the host's `post_command` (Q-PLUGIN-52); test "A script plugin posts a command that runs between commands" (through `Services::script_factory`, both modes). `register_panel`, `panel_set`, `register_overlay`, `overlay_publish`, `register_check` and `register_pdk_item` still answer CORE-NOTIMPL-014 in Tcl: the Tcl form of a panel tree or a dataset (how a Tcl word maps to an `hf_value` kind) is decided with the `panel-demo` sample (10.5) next round.
- **Desktop.** `src/shell/desktop/CMakeLists.txt` links `src/cli/plugin_breadcrumb_posix.cpp` next to the loader. The desktop has no plugin Runtime yet; its start-up (map the breadcrumb file, `fault::check_previous_session` before creating the Runtime) comes with the desktop hosts (14.2/15.2).
- **Golden.** The R2 hand cases name their checks (`replayed_by`); only PLUGIN-LIFE-02 (panel part) and PLUGIN-UI-01 wait for the desktop panel host, and PLUGIN-OVL-01's Hefesto replay waits for `density-overlay` (10.6), all round 3. New end-to-end test "Nesting through run_command stops at 16 levels through the runtime (PLUGIN-THR-03)".
- **Q-PLUGIN-50..64** recorded and approved (decision of 2026-12-15) in `docs/decisions/open-questions/PLUGIN.md` and the decision table, with spec scenarios in `plugin-api` and `plugin-security-and-platforms`; Q-PLUGIN-58's `istream_read` cap gets test "Script istream_read: 16 MiB per call; one byte more refused".

- **Review fixes (R2, PR #198).** Each with a regression test, both modes unless a pure function:
  - *Exporter delegation* (Q-PLUGIN-51): `bridge::Session::run_delegated(work)` runs the exporter on a thread of its own (`IoServices::delegate_exporters`), never on the pool plugin tasks use: 64 tasks waiting for cancellation could fill it, and the command thread, the only one that could cancel them, waited forever. An exception from the work (or from a call the command thread serves for it) is rethrown to its caller. hefesto-cli no longer passes the session's shared pool (LVS, the 3D view) as `Services::tasks`; plugin tasks run on the runtime's own pool. Tests "An export completes while the plugin's tasks fill every worker", "A delegate's exception is rethrown on the command thread".
  - *Script lifecycle* (Q-PLUGIN-20, -52, -54): `ScriptPlugin::Impl::start` resets the fault counter and resumes the plugin's THREAD state; `init` and the shutdown hook go through `bridge::invoke` (the re-init after a memory reset does not: it runs inside the counted callback that passed the limit); `stop` calls `Threads::stop` first, so posted lines are dropped with PLUGIN-THR-004. A line taken for a drain whose plugin was disabled before it ran also gives PLUGIN-THR-004 (`thread::run_one`).
  - *Breadcrumb file* (Q-PLUGIN-53): `cli::PosixBreadcrumbStore::open` takes an exclusive `flock` and keeps the descriptor; a session that finds it held (`Opened::busy`) keeps its breadcrumbs in memory, without PLUGIN-FAULT-003 and without reporting the other session's open record; `read` (for `--no-plugins`) takes a shared lock and reads nothing while a session holds the file. `hefesto-plugin-test` points `HEFESTO_STATE_DIR` at a private folder for its run (`plugin_test::PrivateStateDir`). Tests "Two sessions at once: only the first writes the breadcrumb file", "Harness sessions use a private app state folder". *CI fix (golden UI-G-081):* holding the file from startup gave every hefesto-cli session one more descriptor than Magic, so `*files` printed an extra line. The file is now opened lazily: at startup the host opens it for a moment to report (and, outside `--no-plugins`, mark seen) the previous session's open record, then closes it; the Runtime starts in memory and calls `Services::breadcrumbs` (now a `std::function<BreadcrumbStore*()>`) once, just before the first native plugin (`manifest::Kind::native`, built-ins included) is loaded, and `fault::Breadcrumb::rebind` moves the writer to the file, which stays locked until the session ends. A session without native plugins (none installed, only script plugins, `--safe-mode`) holds no descriptor; PLUGIN-FAULT-003 is reported when that first load cannot map the file. With a native plugin loaded, `*files` lists the breadcrumb descriptor: Magic has no plugins, so no golden case covers that state, and listing every open descriptor is what `*files` is for. Tests "Rebind moves the breadcrumb writer to another span", "The breadcrumb file is opened with the first native plugin only", "A session without native plugins holds no breadcrumb descriptor".
  - *Panel words* (Q-PLUGIN-63): `panel::scalar_word` quotes vertical tab and form feed, which Tcl splits words at and `cmd::Value` list quoting leaves bare (that root cause is reported to the CMD owner).
  - *Paint cap* (Q-PLUGIN-58): `script/paint_cap.hpp` (`drain_paint`, `paint_rect_cap`): the 1 000 000 cap tested at and one past it, and the cap bounded by the memory limit at 512 bytes a rectangle.
  - *Smaller*: `overlay_clear` has its CORE-NOTIMPL-014 stub in Tcl and in `hefesto-plugin.tcl`; the harness refuses an indented golden diagnostics line; `plugin_test::parse_options` split under the complexity limit.
