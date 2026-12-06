# Proposal: M13 plugins (plugin-api, plugin-sdk, plugin-packaging-and-distribution, plugin-security-and-platforms)

> **Status: plan drafted 2026-12-06; decisions approved 2026-12-06; gate G0 passed 2026-12-06.** Every cited open question (Q-PLUGIN-1, -2, -3, -5, -6, -7, -8) and every row this plan raised (Q-PLUGIN-9 to -28) is approved with its recommended option under the user's standing rule of 2026-12-02, with a `Resolution:` line each. The 16 spec amendments are in the living specs and `skip_specs: true` is set. Sections 2 onward of `tasks.md` may start (design D1).

## Why

The roadmap's M13 lists "Plugins: a stable plugin C ABI with a C++20 SDK, plus signed packaging and distribution" as a Desktop 1.0 deliverable, and decision P-20 makes Hefesto extensible by third parties without patching the core. The user asked on 2026-12-06 to work on M13 tapeout, plugins and operations now, so that a design can go to a fab sooner; plugins let users and PDK vendors add the importers, checks, overlays and PDK data their flows need (for example a foundry's own rule checks, a CSV or vendor-format importer, or an EM rule adapter) without waiting for Hefesto releases.

What exists today (main at 5aca28ea):
- **Specs.** `plugin-api` (17 requirements before this change), `plugin-sdk` (8), `plugin-packaging-and-distribution` (12) and `plugin-security-and-platforms` (10), all `native`. `tests/golden/PLUGIN/CASES.md` lists 61 planned cases; none is authored.
- **Command API.** One command registry per window client (`cmd/registry.hpp`), the dispatcher and command log (`cmd/dispatcher.hpp`, `cmd/command_log.hpp`), and undo steps closed per user command (`undo/undo_log.hpp`). There is no way to roll back an open step without recording it, and no command records whether it mutates.
- **Scripting.** The X-3 Tcl sandbox (`script/tcl/sandbox.hpp`), with Tcl built in-tree and patched (`cmake/Tcl.cmake`); one interpreter per project.
- **Platform services.** File system, storage, task executor, process runner and worker host (`platform/`); there is no library loader. The crypto module `src/platform_crypto/` (`hefesto/platform/signature.hpp`) is planned by `m13-operations` (Q-TAPEOUT-154) for both changes and is not on main yet. SHA-256 exists in the core for the PDK manager (`pdk/sha256.hpp`, a recorded deviation from D-13); there is no Ed25519 and no ZIP code (tar only).
- **Readers to reuse.** nlohmann/json (`mcp/json/json.hpp` shows the bounded-reading pattern), zlib, the safe-unpacking rules of the PDK manager.
- **Hosts.** `hefesto-cli` (`src/cli/`) with the worker host in POSIX; the desktop shell on Raven (`src/shell/desktop/`); no plugin code anywhere.

## What Changes

- **Decisions first (DECIDE, done).** Q-PLUGIN-1..3 and -5..8 resolved; Q-PLUGIN-9..28 raised and approved; 16 ADDED requirements in the living specs.
- **ABI (R1).** `src/sdk/include/hefesto/plugin.h`: C11/C++20 header with status codes, handle types, `hf_str`, `struct_size` versioning, the host and plugin function tables, version negotiation, and a provisional build id until Desktop 1.0 (Q-PLUGIN-9). Host side in `src/core/.../plugin/abi/`.
- **SDK (R1, R2, R3).** `plugin.hpp` (RAII handles, `std::span`/`std::string_view`, `hf::Result<T>`, `noexcept` trampolines, `HF_PLUGIN`), the CMake package `HefestoPluginSDKConfig.cmake` with `hefesto_add_plugin`, pkg-config file (R1); the headless harness `hefesto-plugin-test` (R2); the conformance suite and the `hefesto-plugin` tool (`new`, `lint`, `pack`, `sign`, `keygen`, `verify`) (R3); docs, ABI check and the SDK archive (R4).
- **Manifest and loader (R1).** Bounded `plugin.json` reader and SemVer ranges; discovery of installed-form roots; dependency resolution and load order; the lifecycle with safe mode; native loading through a host `NativeLoader` with dependency pre-resolution (Q-PLUGIN-10); the static built-in table (Q-PLUGIN-26); `hefesto-cli --plugin`, `--no-plugins`, `--plugin-path`, `--developer-mode`, `--safe-mode`, `--yes-permissions`.
- **Permissions (R1).** The permission set, grants in `<app data>/plugins/state.json` (Q-PLUGIN-19), and the built-in command class table that gates `run_command` (Q-PLUGIN-18).
- **Commands, importers, exporters (R1).** Plugin commands with schema validation, one undo group with rollback on failure, nesting to depth 16, the log line format (Q-PLUGIN-12, -13); read-only snapshots with batched paint enumeration (Q-PLUGIN-28); importers and exporters over host streams, the `import`/`export` commands with atomic output (Q-PLUGIN-14, -15); plugin diagnostics (Q-PLUGIN-17); input limits (Q-PLUGIN-16).
- **Samples (R1–R3).** `plugins/samples/`: `hello-c`, `hello-cpp`, `rect-csv-io` (R1); `panel-demo`, `density-overlay`, `posted-mutation` (R2); `min-area-check`, `em-rules-adapter` (R3); plus test fixtures (`viafix`, faulty and hostile plugins) under `tests/unit/plugin/fixtures/`.
- **Threads, faults, script plugins, panels, overlays (R2).** `post_command`, `submit_task`, background workers, `PLUGIN-PERF-001`; the fault counter and breadcrumbs (Q-PLUGIN-20, -21); script plugins in their own sandboxed interpreters with time and memory limits (Q-PLUGIN-27); the declarative panel tree rendered by the desktop shell; overlays in the 2D and 3D views.
- **Checks and PDK adapters (R3).** Background checks with cancellation and deterministic, sorted diagnostics, optionally as sign-off checklist items; PDK adapters feeding the PDK store with `plugin:<id>@<version>` provenance.
- **Packages and distribution (R3, R4).** The ZIP reader and reproducible writer (Q-PLUGIN-24); `SIGNATURE` with canonical JSON, SHA-256 and Ed25519 through the platform crypto module shared with updates (Q-PLUGIN-25, Q-TAPEOUT-154); install, uninstall, verify, CLI management and the `plugin` command (Q-PLUGIN-22); macOS code-signature check (Q-PLUGIN-3); project plugin requirements and data preservation (R3); catalogs with key rotation and a signed revocation list, and updates with rollback (R4).
- **Desktop (R2 boards, R4 screens).** The Plugin Manager window, consent sheet, update-consent sheet, post-crash prompt and developer-mode indicator (Q-PLUGIN-23), boards first, signed off by delegation.
- **iPadOS rules (R4).** `PLUGIN-PLAT-001` refusal of native packages, the curated-mode build switch, script samples in the iPadOS simulator; the iPadOS screens are M14.
- **Exit (R4).** Performance targets, fuzz targets for every reader, the provisional flag dropped and the ABI baseline recorded, SDK documentation, notices, and the exit table.

### Non-goals

- Out-of-process native plugins and WebAssembly plugins (Q-PLUGIN-2): only a non-shipping spike in R4.
- A `canvas` panel node (Q-PLUGIN-6, API 1.1 at the earliest) and direct `magic::` access from script plugins (Q-PLUGIN-8).
- Running the official public catalog (hosting, review process, key custody): the client side is built and tested against local catalogs; operating the service is not part of this change.
- iPadOS screens (M14); the core rules and the simulator runs of script samples are in scope.
- Crash report formats and upload (the operations plan); this change only exposes the breadcrumb.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

This change implements the existing requirements of `plugin-api`, `plugin-sdk`, `plugin-packaging-and-distribution` and `plugin-security-and-platforms`. Like the other M13 changes, its spec amendments were made directly in the living specs at G0 (`skip_specs: true`); the list below records them. All are ADDED requirements; no existing text changed.
- `plugin-api`: "Provisional API before Desktop 1.0" (Q-PLUGIN-9), "Command thread identity" (-11), "Plugin command arguments and results" (-12, -13), "Import and export commands" (-14, -15), "Plugin input limits" (-16), "Diagnostics from plugins" (-17), "Fault counter and breadcrumbs" (-20, -21), "Snapshot paint enumeration" (-28).
- `plugin-security-and-platforms`: "Native library dependency resolution" (-10), "Built-in command classes for plugins" (-18), "Grant and state store" (-19), "Built-in plugin table" (-26), "Script plugin memory accounting" (-27).
- `plugin-packaging-and-distribution`: "Plugin command" (-22), "Package archive rules" (-24), "Signature and digest providers" (-25).
- `hefesto-design-system`: a "Plugins" bullet in "Screen patterns follow the reference mockups", added with the board in R2 (task 17.1).

## Impact

- **New code (core):** `src/core/{include/hefesto,src}/plugin/{abi,manifest,registry,loader,perm,bridge,cmd,io,snapshot,diag,fault,thread,script,panel,overlay,check,pdk,package,crypto,catalog,view}/`; `tests/unit/plugin/**`; `tests/fuzz/fuzz_plugin_*.cpp`.
- **New code (SDK and samples):** `src/sdk/` (headers, CMake package, pkg-config, `hefesto-plugin`, `hefesto-plugin-test`, Tcl stubs, docs sources); `plugins/samples/**`.
- **New code (hosts):** `src/cli/plugin_{loader_posix,cli,mode,breadcrumb_posix}.{hpp,cpp}`; `hefesto/platform/signing.hpp` in the shared `src/platform_crypto/` module (append-only; the module itself is created by whichever of `m13-operations` and this change lands first); `src/shell/desktop/src/plugin_{manager,consent,panel_host,overlay_host,crash_prompt}*.{hpp,cpp}`.
- **Shared, append-only:** `src/core/CMakeLists.txt` (`plugin` area, SDK include target), `diag/codes.cpp` (area row, one `CORE-NOTIMPL-0xx`), `cmd/all_commands.cpp` (`import`, `export`, `plugin`), `undo/undo_log.{hpp,cpp}` (`abort_open_step`, named exception, D4), `src/cli/{options,app}.cpp` (flags), the top-level `CMakeLists.txt` (`src/sdk`, `plugins/samples`), `tests/{unit,fuzz}/CMakeLists.txt`, `cmake/Tcl.cmake` (one patch entry, R2), `golden-capture.yml` (PLUGIN step), `menu_bar_model.cpp` (Options > Plugins…, R4), the 3D view's overlay hook (R2, through the 3D change's overlay interface), the sign-off checklist registry call (R3).
- **Data:** `tests/golden/PLUGIN/**`; `docs/design/mockups/Plugins.dc.html`.
- **Third-party:** libsodium on Linux and CryptoKit on Apple platforms through the shared crypto module (Q-TAPEOUT-154); no new library of this change's own.
- **Docs:** `docs/diagnostics/codes/plugin.md`, `docs/design/m13-plugins-ui-conformance.md`, `docs/contributing/plugins.md`, SDK guides under `src/sdk/docs/`, roadmap status, CHANGELOG.

## Dependencies

| Needs | From |
|---|---|
| Decisions approved, spec amended | DECIDE (section 1), gate G0 (passed) |
| Command registry, dispatcher, command log, undo | M1, M2 (exist); `abort_open_step` added in R1 (D4) |
| Tcl sandbox | M4 (exists); per-plugin interpreters in R2 |
| Platform file services, storage, task executor | M1–M9 (exist) |
| JSON, zlib | exist |
| 3D view overlay interface | `m10-3d-view` (exists); used in R2 |
| Sign-off checklist registry for optional items | `m13-tapeout-signoff` (round 2 in parallel); used in R3, with a stub until it is on main |
| PDK store validation and EM rule files | `hefesto-pdk-manager` (exists), `reliability-em-rules` (later M10 change); the adapter seam in R3 works against the PDK store, and PLUGIN-PDK-01 waits for `emcheck` |
| Crash reporter | the M13 operations plan; consumes `plugin::last_breadcrumb()` (R2) |
| Consumers | users, PDK vendors, the sign-off checklist (optional plugin items) |
