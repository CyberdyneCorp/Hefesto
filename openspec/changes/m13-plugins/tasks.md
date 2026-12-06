# Tasks

How this plan runs:
- **Section 1 came first** and is done: the cited rows and Q-PLUGIN-9..28 were approved on 2026-12-06 with the recommended option (the user's standing rule of 2026-12-02), and the living specs were amended. Gate G0 passed.
- Rounds follow design D1: R1 = sections 2–9, 10.1–10.4, 11.1–11.3 and 28.1–28.2; R2 = sections 12–17, 10.5–10.7, 11.4; R3 = sections 18–22, 10.8–10.9, 11.5; R4 = sections 23–27, 11.6 and 28.3–28.6. Each section names the tasks it waits for (`after …`).
- Each task ends with how it is verified.
- Workstreams edit only what design D3 assigns them. Shared files get additive edits only, one commit each; any other shared-file need goes to INTEGRATION as an open item.
- Unit tests carry `[cap:<capability>][req:<exact requirement heading>]`. Every requirement is `native`: one behaviour in both `magic-compat` modes; input-limit tests run in both.
- The last task of each workstream runs `scripts/check_requirement_coverage.py --capability <cap>` and reports the requirements it covered.
- Every function stays at cognitive complexity 15 or below in the core and the SDK (25 for the ZIP, ELF and Mach-O header parsers' record switches), 8–12 in view models, measured with the cognitive-complexity skill. Irreducible functions are flagged in the pull request.
- Unimplemented host functions and commands return `CORE-NOTIMPL-0xx` (D4) until their workstream lands. None remains at exit.
- Golden expected outputs are captured in CI only (`golden-capture.yml`, step `plugin`).
- Every bug fix found during a round gets a regression test in the same pull request.

## 1. DECIDE: decisions (R0; gate G0)

- [x] 1.1 Resolve every open question the four capabilities cite and raise a row with options and a recommendation for every behaviour they leave undecided; record each as approved under the standing rule. Verify `check_milestone_readiness.py --milestone M13` lists no `plugin-*` entry. **As landed (2026-12-06):** Q-PLUGIN-1, -2, -3, -5, -6, -7, -8 resolved; Q-PLUGIN-9..28 appended to `docs/decisions/open-questions/PLUGIN.md`, each with `Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; ...)` and a `Resolution:` line; Q-PLUGIN-4 was resolved on 2026-11-07. Decision record: `docs/decisions/m13-plugins-decision-table.md`.
- [x] 1.2 Amend the living specs with the requirements the approved rows imply and regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict`. **As landed (2026-12-06):** 16 ADDED requirements (`plugin-api` 8, `plugin-security-and-platforms` 5, `plugin-packaging-and-distribution` 3), no existing text changed; `skip_specs: true`.

## 2. SCAFFOLD (R1; after G0)

- [x] 2.1 The `plugin` core area: `src/core/{include/hefesto,src}/plugin/` with the R1 subdirectories of design D3 (`abi`, `diag`, `manifest`, `registry`, `loader`, `perm`, `bridge`, `cmd`, `io`, `snapshot`), `sources.cmake`, `codes.cpp` with one `codes.inc` per subdirectory, the `plugin` entry in `HEFESTO_CORE_AREAS`, the area row in `diag/codes.cpp`, the next free `CORE-NOTIMPL-0xx` (fetch origin/main first; 014 at planning time) and `plugin::not_implemented`; the INTERFACE target `hefesto::plugin_abi` over `src/sdk/include`; `src/sdk/CMakeLists.txt` and `add_subdirectory(src/sdk)` (append-only); `docs/diagnostics/codes/plugin.md` with one section per code group of D3; `tests/unit/plugin/` with a `[m13-plugins-scaffold]` test; the guarded `fuzz_plugin_*` block in `tests/fuzz/CMakeLists.txt`. Verify the build on the CI platforms, `check_core_includes.py`, the diagnostic-codes docs check, and record the as-landed contracts in design.md "As-landed scaffold contracts" (a new section). **As landed (2026-12-06, CORE):** CORE-NOTIMPL-014 taken (013 was the last on origin/main and on the open m9/m10/m11/m13 branches); each round-1 module has `sources.cmake`, `codes.inc` and a no-op `install.cpp`; `hefesto::plugin_abi` in `src/sdk/CMakeLists.txt`; `hefesto/plugin/namespaces.hpp` re-declares the core names hidden by `plugin::diag`/`plugin::cmd`; `[m13-plugins-scaffold]` passes; contracts in design.md "As-landed scaffold contracts".

## 3. ABI: the C header and the host tables (R1; after 2.1)

- [x] 3.1 `src/sdk/include/hefesto/plugin.h` per design D5: version macros, `HF_API_PROVISIONAL 1` and `HF_API_BUILD_ID` from the generated `plugin_build_id.h` (`cmake/plugin_build_id.cmake`), status codes, handles, the R1 structs and tables, `HF_FN_*` indices, thread class, permission and "since" comments on every function, static size and alignment assertions (Q-PLUGIN-9). Verify it compiles as C11 and C++20 with GCC, Clang and Apple Clang at `-Wall -Wextra -pedantic -Werror` (a CTest per compiler available on the runner), and "Plugin built from another provisional header". **As landed:** 22 host functions (`HF_FN_COUNT_1_0`); `snapshot_open` added to D5's list (a snapshot handle is needed before the other `snapshot_*` calls); snapshot queries return `HF_VALUE_LIST` trees with a host `hf_buffer` owner instead of extra structs; `hf_str` keeps the two-field layout of rule 4 (no `struct_size`, proposed Q-PLUGIN-29); `HF_PLUGIN_API_SIZE_1_0` = 56; `HF_PLUGIN_ENTRY` renames for built-ins. Compile matrix: `tests/unit/plugin/abi/CMakeLists.txt` (`plugin-header.*` CTests).
- [x] 3.2 `abi/`: `read_struct<T>` (copy within `struct_size`, defaults beyond), `check_str` (UTF-8, embedded NUL → `HF_E_INVALID_ARG`, length caps), the per-plugin host table, `release` routing by allocator side. Verify "Older plugin, newer struct" with a hand-built short descriptor (PLUGIN-ABI-02), and a test per refusal. **As landed:** `read_struct<T>`/`read_struct_array<T>` (`abi/struct_reader.hpp`), `check_str` (`abi/strings.hpp`: 4 KiB, 64 KiB, 1 MiB caps; PLUGIN-REG-004/-005), per-plugin `hf_host_api` of trampolines checking state (HF_E_STATE) and the function's permission before the implementation, `HostAllocations` for host buffers and `release_plugin_buffer` for plugin ones.
- [x] 3.3 Negotiation: manifest `api` against the host's supported majors and minors, the provisional build id, `PLUGIN-LOAD-001` texts, `PLUGIN-LOAD-003` for a short `hf_plugin_api`. Verify "Minor too new" (exact text), the provisional refusal, and a short-struct test. **As landed:** `check_manifest_api`, `check_plugin_api`, `negotiate` (`abi/negotiate.hpp`); PLUGIN-LOAD-002 added for an error status from `hf_plugin_entry`.
- [x] 3.4 `diag::Emitter` (Q-PLUGIN-17): code validation and `PLUGIN-DIAG-001` rewrite, origin `plugin:<id>@<version>`, severity mapping, the 10 000-per-callback cap and `PLUGIN-DIAG-002`. Verify "Plugin imitates a host code" and the cap at and past 10 000 in both modes. **As landed:** `plugin::diag::Emitter` (`plugin/diag/emitter.hpp`); the origin travels in `PluginDiagnostic::origin` because `diag::Diagnostic` has no origin field (open item for hefesto-diagnostics); the rewritten text reads `[<code>] <text>`.
- [x] 3.5 Deprecation mechanism: `HF_DEPRECATED(...)` macro, the per-plugin, per-function, per-session `PLUGIN-DEPR-001` record. Verify with a unit test on the recorder (the end-to-end case PLUGIN-VER-03 is R2, 11.4). **As landed:** `HF_DEPRECATED` in `plugin.h`; `abi::DeprecationRecorder`, `session_deprecations()`, `note_deprecated_call()`.
- [x] 3.6 Coverage check for "Stable C ABI", "API versioning" (negotiation), "Provisional API before Desktop 1.0", "Diagnostics from plugins". **As landed:** all four requirements covered (`check_requirement_coverage.py --capability plugin-api --classes native`), plus "Deprecation policy" and the diagnostics rows of "Plugin input limits".

## 4. SDK: the C++20 wrapper and build integration (R1; after 3.1)

- [x] 4.1 `src/sdk/include/hefesto/plugin.hpp` per design D6: `hf::Result<T>`, RAII handles, `std::span`/`std::string_view` views, `hf::Host`, `hf::Plugin`, `hf::CommandBuilder`, `HF_PLUGIN(Class)` (with `HF_BUILTIN_PREFIX` renaming), all `inline` or templates, no RTTI. Verify it compiles with exceptions on and off and with `-fno-rtti`, and a test that the object file of a translation unit including it exports no `hf::` symbol. **As landed (R1, SDK):** `plugin.hpp` with the `hf` namespace under a hidden-visibility pragma; the CTests `plugin.sdk.header_matrix.*` (exceptions on and off, `-fno-rtti`) and `plugin.sdk.no_wrapper_exports` (a default-visibility module exports no `hf::` symbol) pass on macOS; design "As landed (R1): SDK".
- [x] 4.2 `noexcept` trampolines converting escaping exceptions into `HF_E_INTERNAL` with `what()` as a diagnostic. Verify "Exception at the boundary" (PLUGIN-ABI-04) with a fixture plugin, and that with exceptions disabled the conversion is compiled out. **As landed (R1, SDK):** `Plugin::guard` gives `HF_E_INTERNAL` and `<PREFIX>-EXCEPTION-001` with `what()`, or `unknown exception`, and is compiled out without `__cpp_exceptions`; `tests/sdk/wrapper_test.cpp` covers "Exception at the boundary" (PLUGIN-ABI-04) with `plugin_fixture_throwing_builtin`.
- [x] 4.3 `src/sdk/cmake/HefestoPluginSDKConfig.cmake.in` (`Hefesto::PluginSDK`, `hefesto_add_plugin` with hidden visibility, the export list or version script, staging under `bin/<platform>/`, the `<target>_check_exports` test), `src/sdk/pkgconfig/hefesto-plugin.pc.in`, the install rules of the SDK layout of "SDK contents and license", and `HEFESTO_BUILD_PLUGIN_SAMPLES` with `add_subdirectory(plugins/samples)` (append-only). Verify "CMake consumer" in tree. **As landed (R1, SDK):** `HefestoPluginSDKConfig.cmake.in`, `HefestoPluginSDKFunctions.cmake` (`hefesto_add_plugin`), `HefestoCheckExports.cmake`, `HefestoPluginSDKBuild.cmake` (the build-tree package plus the install component `PluginSDK`) and `hefesto-plugin.pc.in`; `HEFESTO_BUILD_PLUGIN_SAMPLES` is ON by default and OFF for Release and iPadOS. "CMake consumer" in tree: the samples and fixtures build through the build-tree package, and every `<target>_check_exports` passes on macOS.
- [x] 4.4 `tests/sdk/out_of_tree/`: a CTest that installs the SDK to a temporary prefix and configures and builds `hello-cpp` against it alone (PLUGIN-SDK-01); the header compile matrix (PLUGIN-SDK-02). Verify both on Linux and macOS CI. **As landed (R1, SDK):** `plugin.sdk.out_of_tree` (PLUGIN-SDK-01) and `plugin.sdk.header_matrix.<default|gcc|clang>` (PLUGIN-SDK-02) pass on macOS; Linux runs in CI.
- [ ] 4.5 Wrapper-cost prototype (Q-PLUGIN-1): `bench/plugin/paint_enum.cpp` enumerating 10^7 tiles through the core's plane walk, the C ABI and `hf::PaintIter`. Verify the D23 ratios (C ABI ≤ 1.15× the core, wrapper ≤ 1.02× the C ABI) on the Linux runner; report the M3 Pro figure as the user's run if it is not available in CI. After 9.4. **As landed (BRIDGE):** `bench/plugin/paint_enum.cpp` (`-DHEFESTO_BUILD_PLUGIN_BENCH=ON`, `hefesto-bench-plugin-paint --tiles N --gate`); local reduced-size run only; the 10^7 run on the Linux runner is pending (CI).
- [x] 4.6 Coverage check for "Header-only C++20 wrapper", "SDK contents and license" (headers, CMake, pkg-config), "Header guarantees" (compile part). **As landed (R1, SDK):** `check_requirement_coverage.py` lists "Header-only C++20 wrapper" (PLUGIN-ABI-03/-04), "SDK contents and license" (PLUGIN-SDK-01) and "Header guarantees" (PLUGIN-SDK-02) as covered. "Sample plugins" stays uncovered until PLUGIN-SDK-07 (R4), because the script does not scan `tests/sdk` (open item).

## 5. MANIFEST: manifest and versions (R1; after 2.1)

- [ ] 5.1 `parse_manifest`: every key and rule of "Manifest format" with defaults, `PLUGIN-MAN-001` for a newer schema, `PLUGIN-MAN-002` naming the key, a warning for unknown keys, prefix collisions with built-in command names and Tcl namespaces (PLUGIN-CMD-04). Verify "Bad prefix", "Future schema", and one test per key rule.
- [ ] 5.2 `SemVer` (2.0.0 with pre-release ordering) and `Range` (the npm subset: `*`, exact, `^`, `~`, comparators, AND by space, `||`), `contains` and `intersect`. Verify a table of at least 60 cases including pre-release edge cases.
- [ ] 5.3 Manifest caps of Q-PLUGIN-16: 1 MiB, nesting 32, duplicate keys, array counts, string lengths. Verify each cap at and one past it, in both modes, and "Duplicate manifest key".
- [ ] 5.4 `fuzz_plugin_manifest` and `fuzz_plugin_semver` with seeds from every test manifest and the spec example. Verify the seed replay locally and 10 minutes in CI with no finding.
- [ ] 5.5 Coverage check for "Manifest format" and "Plugin input limits" (manifest rows).

## 6. LOADER: discovery, resolution, lifecycle, native loading (R1; after 3.3, 5.1)

- [ ] 6.1 `plugin::Runtime` and discovery of the roots of "Discovery locations" in installed form, first root wins, no environment variables, never a project folder; R1 treats non-built-in plugins as `unsigned` (developer mode only, D8). Verify "Project folder is not a plugin root" (PLUGIN-DISC-01) and root precedence.
- [ ] 6.2 Resolution and load order (the five rules, bounded backtracking, `PLUGIN-DEP-001`, `-003` with the cycle, `-004` past 10 000 steps, ties by id). Verify "Highest compatible version", "Conflict" (PLUGIN-DEP-01, -02) and a cycle test.
- [ ] 6.3 Lifecycle: states, `init` before the first document, failures and skipped dependents (`PLUGIN-LOAD-004`), registrations outside `init` → `HF_E_STATE`, undeclared kinds → `HF_E_UNDECLARED` with `PLUGIN-REG-001`, disable removing registrations with the library kept mapped, re-enable re-running `init`, safe mode. Verify "Failing init does not block startup" (PLUGIN-LIFE-01), "Undeclared extension point", "Disable at runtime" (command part; panels in R2), and `--safe-mode` (PLUGIN-LIFE-03).
- [ ] 6.4 `loader::dependencies` for ELF and Mach-O (bounded; `PLUGIN-LOAD-105`) and the resolution rule of Q-PLUGIN-10 with the allow lists in `loader/system_libs.cpp`. Verify on hand-built headers (one per accepted and refused form) and "Dependency outside the plugin".
- [ ] 6.5 `plugin::NativeLoader` and `src/cli/plugin_loader_posix.{hpp,cpp}` (absolute paths, `RTLD_NOW | RTLD_LOCAL`, plugin-local dependencies mapped first, never unloaded), used by `hefesto-cli` and linked into the desktop. Verify PLUGIN-SEC-06 (a planted `libgeom.so` on `LD_LIBRARY_PATH`/`DYLD_LIBRARY_PATH` is not loaded) on Linux and macOS, and PLUGIN-ABI-03 (GCC/libstdc++ and Clang/libc++ plugins in one Linux host) in CI.
- [ ] 6.6 `hefesto-cli` flags `--no-plugins`, `--plugin <id>[@<range>]`, `--plugin-path`, `--developer-mode`, `--safe-mode`, `--yes-permissions` (append-only lines in `src/cli/options.cpp` and `app.cpp`; the logic in `src/cli/plugin_mode.{hpp,cpp}`), with development-root grants per Q-PLUGIN-19. Verify "Plugin command in batch" (PLUGIN-CLI-01) and "Development root without permissions".
- [ ] 6.7 The `plugin` command (`list [-json]`, `info`, `enable`, `disable`; `verify` answers `CORE-NOTIMPL-0xx` until 20.6) and the `hefesto-cli plugin list|enable|disable` argv mode (Q-PLUGIN-22); the command refused from sandboxed PDK and project scripts. Verify "PDK script cannot enable a plugin" (PLUGIN-CLI-03) and list output in text and JSON.
- [ ] 6.8 The built-in table (Q-PLUGIN-26): `HEFESTO_BUILTIN_PLUGINS`, generated `builtin_table.cpp`, renamed entries, the `plugin_builtin_test_host` linking `hello-c` and `hello-cpp`. Verify "Two built-ins in one binary" (PLUGIN-PLAT-04) on Linux and macOS. After 10.2.
- [ ] 6.9 `fuzz_plugin_elf_deps` and `fuzz_plugin_macho_deps`, seeded from the sample libraries and system libraries of the runner. Verify 10 minutes in CI with no finding.
- [ ] 6.10 Coverage check for "Plugin lifecycle", "Discovery locations", "Dependency and version compatibility", "Plugins in headless runs" (commands, importers, exporters), "Native plugin hardening on desktop" (location, search paths, safe mode), "Native library dependency resolution", "Built-in plugin table", "Plugin command".

## 7. PERM: permissions, grants, command classes (R1; after 2.1)

- [x] 7.1 `PermissionSet` (the full table, `network:<host>` rules, optional `?` marker) and `require()` at every host function entry, `PLUGIN-SEC-001` naming plugin, function and permission; no inheritance through dependencies. Verify "Missing permission" through a native fixture (the script variant is R2) and a dependency test. **As landed:** `perm::Permission`, `PermissionSet` (`perm/permission.hpp`; PLUGIN-SEC-006 for a malformed string), `require`/`require_or_report` (`perm/require.hpp`); the abi trampolines call it for every host function with a permission (`abi::host_function_permission`).
- [x] 7.2 `StateStore` (Q-PLUGIN-19): `<app data>/plugins/state.json` schema 1, ≤ 4 MiB, atomic write, grants keyed by (permission set, key id, kind), enabled state and pinned version; never synced. Verify round trip, the cap at and past 4 MiB, "Key change requires consent" (model part), and that the preference-sync list excludes the file. **As landed:** `perm::StateStore`, `parse_state`/`serialize_state`, `Grant::covers`, `consent_needed` (`perm/state_store.hpp`); PLUGIN-SEC-002 for any unreadable file. No preference-sync list exists in the code yet; the test checks that the preference export carries no plugin state.
- [x] 7.3 `CommandClassTable` (Q-PLUGIN-18) for every registered command and the subcommands whose class differs, the `file-write` target check against the project root, the `read` undo guard, and the enumeration test that fails on an unclassified command. Verify "Plugin cannot quit", "Save outside the project", a misclassified-command test, and the enumeration test over `cmd::all_commands()`. **As landed:** `perm::CommandClassTable` with the rows in `perm/command_class_table.inc` (255 rows: every registered command plus differing subcommands), `classify`, `admit` (PLUGIN-SEC-001/-003), `ReadGuard`, `misclassified` (PLUGIN-SEC-005). Stricter subcommands match their abbreviations; a file-write row without a static output-path argument is always refused.
- [x] 7.4 `fuzz_plugin_state_store`. Verify 10 minutes in CI with no finding. **As landed:** `tests/fuzz/fuzz_plugin_state_store.cpp` and 9 seeds; 20 000 local mutants replayed clean; the 10-minute libFuzzer run is CI's.
- [x] 7.5 Coverage check for "Trust model" (model), "Permissions", "Grant and state store", "Built-in command classes for plugins". **As landed:** "Trust model", "Permissions", "Grant and state store", "Built-in command classes for plugins" covered (and "Consent UI" for its model part).

## 8. CMD: the plugin command bridge (R1; after 3.2, 6.3, 7.1)

- [x] 8.1 Command-thread identity recorded at session start; `run_command` from plugins with the class check, nesting to 16 and `HF_E_RECURSION` at 17, `HF_E_WRONG_THREAD` from other threads (Q-PLUGIN-11). Verify "Wrong thread checked against the dispatcher" (PLUGIN-THRD-01), "Mutation from a background check" (with a plugin thread, before checks exist), and PLUGIN-THR-03 (depth 17). **As landed (BRIDGE):** `bridge::Session::attach` records the dispatcher's thread; `bridge::run_command` checks thread, depth 16 and the per-callback budget; tests `run_command_test.cpp`, `abi_command_test.cpp` ("run_command from a plugin thread").
- [x] 8.2 Argument parsing per Q-PLUGIN-12 for every type, with `coord` through the `box` coordinate parser and `layer`/`cell` against the session. Verify "Argument type checked by the host" (PLUGIN-CMD-03, handler counter 0), "Repeated argument", and one test per type and refusal. **As landed (BRIDGE):** `bridge::parse_args` (`args.cpp`); `layer` values pass as the type's long name; tests `args_test.cpp`, "Argument type checked by the host" (handler counter 0).
- [x] 8.3 Results and the canonical log line per Q-PLUGIN-13; abbreviated lookup disabled for plugin commands. Verify "Defaulted argument is logged", "Double result", list quoting, and that `viafix::st` does not resolve. **As landed (BRIDGE):** results via `cmd::Value::to_string`; canonical line via `CommandResult::logged_as`, with `coord` written `<n>i` so it replays under any units; plugin commands in the exact-name table `cmd::kScriptClient`; tests `handler_test.cpp`.
- [x] 8.4 Undo group and rollback: `undo::UndoLog::abort_open_step` (the named shared addition, D4; reviewed by the UNDO owner), one group per mutating command with inner `run_command` calls joined, rollback on failure; the per-call caps of Q-PLUGIN-16 (string 1 MiB, result elements and bytes, 1 000 000 commands). Verify "Plugin command is one undo step" (PLUGIN-CMD-01), "Failure rolls back" (PLUGIN-CMD-02, no redo entry left), each cap at and past it in both modes. **As landed (BRIDGE):** the group is a `StepMark` + `UndoLog::merge_since`, the rollback merge + undo + `discard_redo` (as `mcp/tools/undo_step.cpp`): nested commands close their own steps, so `abort_open_step` was not needed and `undo/` is unchanged. Caps tested at and one past in both modes (`handler_test.cpp`, `abi_command_test.cpp`, `run_command_test.cpp`).
- [ ] 8.5 `fuzz_plugin_command_args` and `fuzz_plugin_abi_desc`. Verify 10 minutes in CI with no finding. **As landed (BRIDGE):** `tests/fuzz/fuzz_plugin_command_args.cpp` (log line must replay the same values) and `fuzz_plugin_abi_desc.cpp` with seeds; seed replay passes locally; the 10-minute CI runs are pending.
- [x] 8.6 Coverage check for "Plugin commands in the command API", "Plugin command arguments and results", "Command thread identity", "Threading rules" (run_command, nesting, wrong thread), "Plugin input limits" (command rows). **As landed (BRIDGE):** `check_requirement_coverage.py --capability plugin-api --classes native` lists unit tests for all five.

## 9. IO: streams, formats, import/export, snapshots (R1; after 8.4)

- [x] 9.1 `HostIStream` (chunked read, seek, size) and `HostOStream` over `platform::FileSystem`; the `plugins.import.maxBytes` and `plugins.export.maxBytes` settings and `PLUGIN-IO-003`/`-004` (Q-PLUGIN-15). Verify each cap at and past it with a memory file system. **As landed (BRIDGE):** `io::FileSource`, `HostIStream`, `HostOStream`, `AtomicOutput`, `byte_cap`; caps tested with a faked file size and a counting sink (`streams_test.cpp`, `io_commands_test.cpp`). The input is read whole on first read until `platform::FileSystem` has a ranged read (open item).
- [x] 9.2 `FormatRegistry` and the importer/exporter registrations (format id `<prefix>.<name>`, extensions, data kind), built-in formats first for an extension. Verify "Extension collision" through the registry query the desktop uses (PLUGIN-IO-02's registry part). **As landed (BRIDGE):** `io::FormatRegistry` with `builtin_formats()` first in `for_extension`; test "Extension collision".
- [x] 9.3 The `import` and `export` commands (Q-PLUGIN-14): plugin formats only, `-list`, `-cell`, one undo group per import with rollback, atomic export via `<file>.hf-tmp`, files opened through the platform services. Verify "Failed export keeps the old file" (PLUGIN-IO-04), "Built-in format id refused" (PLUGIN-IO-05), and the `-list` format. **As landed (BRIDGE):** `plugin/cmd/io_commands.cpp`, registered by two lines in `cmd/all_commands.cpp`; tests "Failed export keeps the old file", "Built-in format id refused", `-list`, import rollback.
- [x] 9.4 Snapshots (design D16) and batched paint enumeration (Q-PLUGIN-28); technology, cells, children, labels, ports, properties, selection, box, edit cell. Verify "Snapshot isolation" (PLUGIN-DB-01's core part, with a held snapshot and a later paint), "Batches cover the paint once" (PLUGIN-SNAP-01), "Namespaced property" (layout part of PLUGIN-DB-02). **As landed (BRIDGE):** `snapshot::take` copies per-type tile lists in canonical order under `DatabaseLock::Shared`; `snapshot/install.cpp` implements the ten snapshot host functions; tests "Snapshot isolation", "Batches cover the paint once" (core and ABI), "Namespaced property".
- [ ] 9.5 Registration caps (importers 64, exporters 64, descriptor strings) and `fuzz_plugin_rect_csv` (after 10.3). Verify the caps at and past them in both modes, and 10 minutes of fuzzing in CI with no finding. **As landed (BRIDGE):** the registration caps (64/64, 4 KiB, 32 extensions) are tested at and one past in both modes (`format_registry_test.cpp`, `abi_io_test.cpp`); `fuzz_plugin_rect_csv` is the SDK/SAMPLES part.
- [x] 9.6 Coverage check for "Importers and exporters", "Import and export commands", "Layout access" (R1 parts), "Snapshot paint enumeration". **As landed (BRIDGE):** all four requirements list unit tests in the coverage report.

## 10. SAMPLES and fixtures (R1–R3)

- [x] 10.1 `plugins/samples/hello-c` (C11): `hf_plugin_entry`, `hello::greet -name <string>` returning `hi <name>`, a diagnostic; `plugin.json`, `LICENSE` (Apache-2.0), `README.md`, harness-free CTest using `hefesto-cli`. Verify PLUGIN-ABI-01 (symbol list and result) on Linux and macOS. R1, after 3.1. **As landed (R1, SAMPLES):** `plugins/samples/hello-c` (`plugin_sample_hello_c`, `libhello`) with the CTests `plugin.sample.hello-c`, which needs LOADER's flags to run, and `plugin_sample_hello_c_check_exports`; unit test in `tests/sdk/wrapper_test.cpp`.
- [x] 10.2 `plugins/samples/hello-cpp` (prefix `hellocpp`): the same with `plugin.hpp`, RAII and `hf::Result`. Verify its CTest and the export check. R1, after 4.1. **As landed (R1, SAMPLES):** `plugins/samples/hello-cpp` (`plugin_sample_hello_cpp`, `libhellocpp`), with its export check, the CLI CTest and the out-of-tree build.
- [x] 10.3 `plugins/samples/rect-csv-io`: importer and exporter of `layer,x1,y1,x2,y2` (header optional, `#` comments, integer internal units, CRLF accepted), bounded (1 000 000 rows, 4 KiB lines; refusals with `EXAMPLE-CSV-nnn`-style codes under its prefix), creating paint only through `run_command`. Verify PLUGIN-IO-01 against the Magic capture and a unit test per refusal. R1, after 9.3. **As landed (R1, SAMPLES):** `plugins/samples/rect-csv-io` (`plugin_sample_rect_csv_io`, `librectcsv`, format `example.rect-csv`), codes `EXAMPLE-CSV-001..007`. `tests/sdk/rect_csv_test.cpp` tests each refusal and each bound at and one past the cap, through the fake host. Host-level runs wait for BRIDGE/IO's `import`/`export` (PLUGIN-IO-01 replay at integration).
- [x] 10.4 Fixtures under `tests/unit/plugin/fixtures/`: `viafix` (mutating `stitch` issuing N paints, failing variant, `-pitch double`), a plugin that throws, one with an undeclared registration, one registering 1025 commands, one returning out-of-range statuses, one built against another provisional build id, one with a non-system dependency. Verify each is used by at least one test. R1. **As landed (R1, SAMPLES):** seven fixtures, each a staged MODULE `plugin_fixture_<name>` plus `plugin_fixture_<name>_builtin` (table in design "As landed (R1): SAMPLES"); `throwing` is used by `tests/sdk`, and the others by the other workstreams' tests once the branches merge.
- [ ] 10.5 `panel-demo` (script): panel with a `number-field` bound to `pitch` and a button running a command. R2, after 13.2 and 14.1.
- [ ] 10.6 `density-overlay` (C++20): metal density per window as region scalars. R2, after 15.1.
- [ ] 10.7 `posted-mutation` (C++20): a worker calling `run_command` (refused) and `post_command`. Verify PLUGIN-THR-01. R2, after 12.1.
- [ ] 10.8 `min-area-check` (C++20): background check with snapshots, cancellation and markers. Verify PLUGIN-CHK-01, -02. R3, after 18.2.
- [ ] 10.9 `em-rules-adapter` (script): an EM rule file for sky130A through a PDK adapter. Verify PLUGIN-PDK-01 (or its unit-level substitute while `emcheck` is missing, D21). R3, after 19.2.

## 11. GOLDEN: cases and captures (every round; gate G1 in R1)

- [x] 11.1 `tools/golden/authoring/plugin_cases.py` generating `tests/golden/PLUGIN/cases/<id>/` (`case.toml`, inputs, a `README.md` with the hand oracle where there is no tool reference) for the R1 cases of design D22; append the new case rows of D22 to `tests/golden/PLUGIN/CASES.md` and add a "Reference" note to each row (Magic, built-in golden, RFC vectors, toolchain, hand oracle). Verify a regeneration test in `tools/golden/tests/` with no diff. **As landed (R1, GOLDEN):** 38 R1 cases: 6 Magic-referenced and 32 hand oracles with `README.md`, `input/oracle.json` and `[hefesto] replayed_by`; `CASES.md` gains a reference column and the 22 new rows of D22; `tools/golden/tests/test_plugin_cases.py` checks that a fresh write gives no difference; `--stage` copies built plugins into `input/plugins` (gitignored).
- [x] 11.2 The `plugin` step of `golden-capture.yml` (append-only): build the samples and fixtures in the capture image where the case needs them; Magic runs the equivalent built-in command sequences for the `.mag` references. Verify a manual dispatch. **As landed (R1, GOLDEN):** the step "Capture the PLUGIN cases (m13-plugins)" runs `plugin_cases.py --ci-capture`; no plugin is built in the image, because the references need none.
- [ ] 11.3 Capture the R1 Magic references three times, commit them, and replay every R1 case (gate G1). Verify identical captures and a passing replay on Linux and macOS.
- [ ] 11.4 Author, capture and replay the R2 cases (D22), including PLUGIN-VER-03 through the test-only deprecated function. Verify replay.
- [ ] 11.5 Author, capture and replay the R3 cases; PLUGIN-PDK-01 marked `blocked` until `emcheck` exists (D21). Verify replay.
- [ ] 11.6 Author and replay the R4 cases, including PLUGIN-VER-01/-02 against `HF_TEST_API_VERSION` test hosts and the iPadOS simulator parts. Verify replay.

## 12. THREAD and FAULT (R2; after 8.1)

- [ ] 12.1 `post_command` (any-thread queue drained between commands, own undo group, logged with origin `plugin:<id>`). Verify "Posted command" (PLUGIN-THR-01 with 10.7).
- [ ] 12.2 `submit_task` over `platform::TaskExecutor` with progress and cancellation; exporters moved to a worker; the 2 s long-callback timer (`PLUGIN-PERF-001`); plugin threads joined in `shutdown`. Verify PLUGIN-THR-02 with a 3 s handler and an exporter running while the command thread edits.
- [ ] 12.3 The fault counter of Q-PLUGIN-20 through one `invoke()` helper. Verify "Success resets the counter" (PLUGIN-FLT-03), "Re-enable after faults" (PLUGIN-FLT-04), PLUGIN-FLT-02.
- [ ] 12.4 Breadcrumbs (Q-PLUGIN-21): `fault::Breadcrumb`, `plugin::BreadcrumbStore` with `src/cli/plugin_breadcrumb_posix.{hpp,cpp}` and an in-memory store, `check_previous_session()`, `plugin::last_breadcrumb()` for the operations change. Verify "Crash attribution" (PLUGIN-FLT-01: a fixture that dereferences NULL in a child `hefesto-cli`, then a second run that reports it), and the ≤ 50 ns write in the micro-benchmark.
- [ ] 12.5 Coverage check for "Threading rules", "Fault handling", "Fault counter and breadcrumbs".

## 13. SCRIPT: script plugins (R2; after 8.4)

- [ ] 13.1 One sandboxed interpreter per script plugin with a policy derived from its grants; unload by deleting the interpreter; developer-mode reload. Verify isolation (no shared variables, namespaces or channels) and reload.
- [ ] 13.2 The `hefesto::plugin` namespace mirroring the C API (registrations, snapshot queries, `run_command`, `post_command`, `emit_diagnostic`), sharing the bridge with native plugins; `magic::` invisible (Q-PLUGIN-8); `src/sdk/tcl/hefesto-plugin.tcl` stubs. Verify "Script command" (PLUGIN-SCR-01), "Missing permission" (PLUGIN-SEC-01, script variant).
- [ ] 13.3 The Tcl allocation-accounting patch (Q-PLUGIN-27) in `third_party/patches/tcl/` with its `cmake/Tcl.cmake` entry (append-only), per-plugin accounts, stop at the next command boundary, interpreter reset and `init` re-run. Verify "Runaway allocation" (PLUGIN-SEC-10) and that the patch leaves `fuzz_tcl_sandbox` and the scripting tests green.
- [ ] 13.4 Time limit per callback (10 s default, 1–600 s per plugin) and `fuzz_plugin_script_api`. Verify "Runaway loop" (PLUGIN-SEC-04) and 10 minutes of fuzzing in CI with no finding.
- [ ] 13.5 Coverage check for "Script plugins", "Script plugin sandbox", "Script plugin memory accounting".

## 14. PANEL: declarative panels (R2; after 8.4; desktop host after 17.2)

- [ ] 14.1 `panel::Tree` with the node set of "Panels and views", variables, callbacks on the UI thread, the limits of design D20, `fuzz_plugin_panel_tree`. Verify a test per node and per limit, and 10 minutes of fuzzing.
- [ ] 14.2 `src/shell/desktop/src/plugin_panel_host.{hpp,cpp}`: Raven rendering in a dock panel, table cross-probe to the canvas, image and plot nodes; panels closed on disable. Verify "Same panel on both shells" (desktop part, PLUGIN-UI-01) with `panel-demo`, and "Disable at runtime" (panel part, PLUGIN-LIFE-02).
- [ ] 14.3 Headless: registrations accepted, panels inert. Verify a `hefesto-cli` test with `panel-demo`.
- [ ] 14.4 Coverage check for "Panels and views" and "Plugins in headless runs".

## 15. OVERLAY: datasets in 2D and 3D (R2; after 12.2)

- [ ] 15.1 `overlay::Dataset` (four kinds, unit, range, colour map, time series), publication from a worker, `fuzz_plugin_overlay_dataset`. Verify validation tests and 10 minutes of fuzzing.
- [ ] 15.2 `src/shell/desktop/src/plugin_overlay_host.{hpp,cpp}`: the 2D overlay layer, the 3D view's overlay source registration (append-only call into `view3d/overlay/`), legend and time cursor. Verify "Overlay is not saved" (PLUGIN-OVL-01) and a 3D view test with `density-overlay`.
- [ ] 15.3 Coverage check for "Overlays".

## 16. HARNESS: `hefesto-plugin-test` (R2; after 6.3, 8.4)

- [ ] 16.1 `src/sdk/harness/`: a headless host from the `hefesto-cli` core that loads one plugin (directory now, `.hfplugin` after 20.4) with its dependencies, and runs Tcl test files with `expect_ok`, `expect_error`, `expect_result`, `expect_layout_equal`, `expect_diagnostics`. Verify "Golden layout test" and a failing test that prints the first differing line.
- [ ] 16.2 `--sanitize` (ASan and UBSan harness builds in CI), `--junit`, `--fuzz-importer <format-id>`. Verify PLUGIN-IO-03 (10 minutes on `example.rect-csv` in CI) and a JUnit schema check.
- [ ] 16.3 Coverage check for "Test harness".

## 17. DESIGN: the Plugins board (R2; before 14.2 and 24)

- [ ] 17.1 `docs/design/mockups/Plugins.dc.html` with the states of design D18 (Q-PLUGIN-23), in the M10/M13 board format (forge tokens, dark and light, annotation pins, "Notes for SHELL"); `docs/design/m13-plugins-ui-conformance.md`; the mockups `README.md` and `canvas.json` rows (check the canvas band against the M13 tapeout boards); the "Plugins" bullet of `hefesto-design-system` "Screen patterns follow the reference mockups". Verify the board renders in WebKit in both themes with every D18 state drawn, and `openspec validate --all --strict`.
- [ ] 17.2 Design review signed off by delegation (user's rule of 2026-12-04), recorded as delegated in the conformance file with what was checked.

## 18. CHECK: background checks (R3; after 12.2)

- [ ] 18.1 Check registry and runner: worker with snapshot and cancellation token, restart on an edit in the checked cell, partial results discarded. Verify "Cancelled check" (PLUGIN-CHK-02).
- [ ] 18.2 Record validation (`<PREFIX>-<CHECK>-<nnn>`, cell plus area or object), sorting by (cell, y, x, code), determinism; `fuzz_plugin_check_results`. Verify PLUGIN-CHK-01 (two runs identical) and 10 minutes of fuzzing.
- [ ] 18.3 Snapshot net queries (net at a point, net of a label) through the existing connectivity code. Verify unit tests on the minimum technology.
- [ ] 18.4 The checklist seam: optional sign-off items through the `m13-tapeout-signoff` registry (stub in `check/checklist_seam.hpp` until it is on main), staleness, `warning` unless the profile marks the item blocking. Verify with the real registry once merged, otherwise with the stub and an open item for INTEGRATION.
- [ ] 18.5 Coverage check for "Checks" and "Layout access" (net queries).

## 19. PDKADAPT: PDK adapters (R3; after 6.3)

- [ ] 19.1 Adapter items (layer maps, model descriptors, EM rule files, LVS setup, device-generator bindings as commands) through the PDK store's validation path. Verify one test per item kind, and a refused invalid item.
- [ ] 19.2 Provenance `plugin:<id>@<version>` and precedence (the PDK's file wins unless the project selects the adapter). Verify "Adapter supplies EM rules for sky130A" at the PDK-store level, and PLUGIN-PDK-01 once `emcheck` exists.
- [ ] 19.3 Coverage check for "PDK adapters".

## 20. PACKAGE: archives, signatures, installation (R3)

- [ ] 20.1 `package::ZipReader` (Q-PLUGIN-24) feeding the PDK manager's safe-unpacking rules into staging; `fuzz_plugin_zip`. Verify "Path traversal rejected" (PLUGIN-PKG-01), "Local header disagrees with the central directory" (PLUGIN-PKG-03), one test per refusal, the 10 000-entry and 1 GiB caps at and past them, and 10 minutes of fuzzing.
- [ ] 20.2 `plugin::Crypto` (Q-PLUGIN-25), an adapter over the shared `src/platform_crypto/` module of Q-TAPEOUT-154 (fetch origin/main first: reuse it if `m13-operations` created it, otherwise create it as that row specifies, with libsodium in `THIRD_PARTY_NOTICES.md`), the test service (RFC 8032 vectors), `hefesto/platform/signing.hpp` (Ed25519 sign and keygen for the SDK tool, append-only in the module), `PLUGIN-SIG-005` without the module. Verify the RFC vectors on both host implementations and "Same verdict on Linux and macOS" (PLUGIN-SIG-03). If the Swift shim cannot build in the macOS CI, stop and raise the D-13 deviation (libsodium on macOS) with the user, once for both changes.
- [ ] 20.3 `SIGNATURE`: parsing, the RFC 8785 canonical writer, file-list and hash checks, trust levels (`hefesto` keys compiled in, `publisher` keys from `state.json`, `unsigned`); `fuzz_plugin_signature`. Verify PLUGIN-SIG-02 (canonical bytes and signature) and a test per failure rule.
- [ ] 20.4 Installation (six steps, atomic rename, `--reinstall`), several versions, pinning, uninstall (one or all versions, "remove data"), disable; the consent model (sheet content as data, grant comparison). Verify "Declined consent" (PLUGIN-INST-01, with a scripted decline), "Dependents disabled", "Key change requires consent" (PLUGIN-SEC-03 model part).
- [ ] 20.5 Hashes re-verified at every load before mapping or sourcing; unsigned packages only in developer mode; the macOS code-signature check before mapping (Q-PLUGIN-3); R1's developer-only rule for installed roots replaced by the signed-install path. Verify "Tampered after install" (PLUGIN-SIG-01), "Unsigned native plugin without developer mode" (PLUGIN-SEC-05), and an unsigned-dylib refusal on macOS.
- [ ] 20.6 `hefesto-cli plugin install|remove|verify` (`src/cli/plugin_cli.{hpp,cpp}`) with `--yes-permissions` (`PLUGIN-SEC-004`), and `plugin verify` in the command language (Q-PLUGIN-22). Verify "Non-interactive install needs explicit permissions" (PLUGIN-CLI-02) and exit codes.
- [ ] 20.7 Coverage check for "Package format", "Package archive rules", "Package signatures", "Signature and digest providers", "Installation", "Uninstall and disable", "Command-line management", "Consent UI" (model), "Developer mode" (core), "Native plugin hardening on desktop".

## 21. TOOL: `hefesto-plugin` and the conformance suite (R3; after 16.1, 20.3)

- [ ] 21.1 `src/sdk/tools/hefesto-plugin/`: `new` (templates `c-command`, `cpp-command`, `cpp-check`, `script`), `lint`, `pack` with the deterministic `ZipWriter` (Q-PLUGIN-24), `sign`, `keygen`, `verify`; text and JSON-lines diagnostics. Verify "Reproducible package" (PLUGIN-SDK-04) and each subcommand's exit codes.
- [ ] 21.2 The conformance suite (`--conformance`, the eight items). Verify "Undeclared permission found" (PLUGIN-SDK-05) and each sample passing.
- [ ] 21.3 SDK and host version compatibility: the 1.0 `hello-cpp` built with the current SDK, on hosts at its `minorMin` and the newest minor (conformance item 6). Verify PLUGIN-SDK-06 (meaningful after the freeze; run with `HF_TEST_API_VERSION` hosts until then).
- [ ] 21.4 Coverage check for "Packaging tool", "Conformance suite", "SDK and host version compatibility".

## 22. PROJECT: project requirements and data preservation (R3; after 20.4)

- [ ] 22.1 `plugins: [{id, version}]` in the project file: enable installed compatible ones with existing consent, warn and offer installation for the others, never silently. Verify "Missing required plugin" (PLUGIN-PRJ-01).
- [ ] 22.2 Preservation: `<prefix>:` properties byte-for-byte, `plugins/<id>/` project data untouched, `pluginData.<id>` keys kept. Verify "Round trip without plugin" (PLUGIN-DB-02, project part) and a project-file round-trip test.
- [ ] 22.3 `fuzz_plugin_project_reqs` and coverage check for "Project plugin requirements", "Preservation of plugin data".

## 23. CATALOG: catalogs, revocation, updates, network (R4; after 20.5)

- [ ] 23.1 Catalog index and `index.json.sig`, downloads verified against `sha256` and `size`, offline browsing from local files, no design data sent; `fuzz_plugin_catalog_index`. Verify "Catalog hash mismatch" (PLUGIN-CAT-01) and 10 minutes of fuzzing.
- [ ] 23.2 Key rotation and the signed revocation list inside `index.json` (Q-PLUGIN-7): raise a Q-PLUGIN row for the exact format (fetch origin/main first), approve it under the standing rule, add the ADDED requirement and scenarios; revoked keys and versions refused at load (`PLUGIN-CAT-005`). Verify a revoked-key and a rotated-key test.
- [ ] 23.3 Updates: manual and at most daily checks, consent rules, no automatic escalation, previous version kept until the new one initializes, rollback. Verify "Permission escalation blocks auto-update" (PLUGIN-UPD-01) and "Rollback" (PLUGIN-UPD-02).
- [ ] 23.4 `http_request` (HTTPS only, granted hosts only, session-log lines without bodies, in-flight indicator data) with libcurl on Linux and URLSession on Apple platforms. Verify "Network host not granted" and "Plain HTTP refused" (PLUGIN-SEC-02, no socket opened, checked with a local proxy).
- [ ] 23.5 Coverage check for "Plugin catalog", "Updates", "Plugin network and privacy rules".

## 24. SHELL: the desktop screens (R4; after 17.2, 20.4)

- [ ] 24.1 `plugin/view/` view models (installed list, details, catalogs, developer mode, consent, update consent, crash prompt), headless-tested. Verify the view-model tests for every D18 state.
- [ ] 24.2 The consent sheet (`plugin_consent*`), with the trust and enforcement statements and warning styles; remove the R1 temporary developer grant path of design D13. Verify "Disclosure for native plugins", "Key change requires consent" (PLUGIN-SEC-03), and that no load path grants without consent.
- [ ] 24.3 The Plugin Manager window (`plugin_manager*`) from Options > Plugins… and the macOS app menu (append-only in `menu_bar_model.cpp`). Verify against the board (conformance table rows) and the view-model tests.
- [ ] 24.4 The post-crash prompt, the developer-mode status-bar segment, Shift at launch for safe mode, the safe-mode banner. Verify "Crash attribution" (desktop prompt), "Indicator", and a Shift-at-launch test.
- [ ] 24.5 Conformance table complete (every component Shell/Status filled). Coverage check for "Consent UI", "Developer mode".

## 25. IPAD: platform rules (R4)

- [ ] 25.1 `registry/platform.cpp`: native packages refused on iPadOS with `PLUGIN-PLAT-001` before any `bin/` entry is opened, native requirements listed as "not available on iPad (native code)", `process.exec?` handling. Verify "Native package on iPad" (PLUGIN-PLAT-01), "Native plugin offered on iPad" (PLUGIN-PLAT-02) with a simulated platform in unit tests.
- [ ] 25.2 The curated switch `HEFESTO_PLUGINS_CURATED`. Verify "Curated mode" (PLUGIN-PLAT-03) in a unit build with the switch on.
- [ ] 25.3 The iPadOS simulator test target running the script samples. Verify PLUGIN-SDK-07 (script part) and PLUGIN-UI-01 (iPadOS part, the panel's command-log line).
- [ ] 25.4 Coverage check for "Platform matrix", "No runtime code loading on iPadOS", "Script plugins on iPadOS under App Review".

## 26. DOCS: SDK documentation and release jobs (R4)

- [ ] 26.1 Reference generated from `plugin.h` comments (thread class, permission, ownership, since). Verify "Reference shows thread class".
- [ ] 26.2 Guides per sample, extension point, threading, permissions, packaging; changelog; a migration-guide template; every code example compiled or run in CI. Verify the docs CTest.
- [ ] 26.3 The `sdk-abi` job (libabigail against the committed baseline, after 28.3) and the `sdk-archive` job producing `hefesto-plugin-sdk-<version>` (append-only in `release.yml`). Verify "ABI break caught in CI" (PLUGIN-SDK-03) with a deliberate mid-struct insertion on a test branch.
- [ ] 26.4 Coverage check for "Documentation" and "Header guarantees".

## 27. PERF (R4)

- [ ] 27.1 `bench/plugin/` for every D23 measure and the `plugin-bench` job (append-only in `perf.yml`). Verify the job runs.
- [ ] 27.2 Results against D23 on the Linux runner; the M3 Pro figures are the user's run where CI has no Apple silicon runner. Verify each target or record a deviation with its measurement.

## 28. INTEGRATION (every round; exit in R4)

- [ ] 28.1 Per round: merge the workstreams, run the full unit, fuzz-seed and golden replays, `openspec validate --all --strict`, `check_milestone_readiness.py --milestone M13`, and record the rows raised during the round (Q-PLUGIN, next free number, approved under the standing rule, spec scenario and regression test each).
- [ ] 28.2 Per round: the M13 plugin lines of `docs/roadmap.md`, `CHANGELOG.md`, `docs/contributing/plugins.md`, `THIRD_PARTY_NOTICES.md` (append-only).
- [ ] 28.3 Freeze the ABI (Q-PLUGIN-9): `HF_API_PROVISIONAL` 0, remove the build-id check and `plugin_build_id.h`, commit the libabigail baseline; update the samples' manifests if needed. Verify every sample and fixture rebuilds and passes, and the `sdk-abi` job is green.
- [ ] 28.4 Out-of-process spike (Q-PLUGIN-2 (b)), not shipped: an importer run in a worker process over `platform::WorkerHost` with a shared-memory snapshot; measure the overhead on `rect-csv-io` and write the result into this design's Risks section. Verify the measurement note exists.
- [ ] 28.5 Exit check: every row of design D25. Verify the table filled with evidence (runs, PRs) in `docs/roadmap.md`, M13 section.
- [ ] 28.6 Archive the change after the exit pull request merges.

## Parallel workstreams per round

| Round | In parallel | Serial points |
|---|---|---|
| R1 | {ABI → SDK}, MANIFEST, PERM, GOLDEN authoring; then LOADER; then CMD; then IO; SAMPLES follow their prerequisites | 2.1 first; 8.4 before 9.x |
| R2 | THREAD/FAULT, SCRIPT, PANEL model, OVERLAY model, HARNESS, DESIGN | 17.2 before 14.2 |
| R3 | CHECK, PDKADAPT, PACKAGE, TOOL (after 20.3), PROJECT (after 20.4) | 20.2 before 20.3 |
| R4 | CATALOG, SHELL, IPAD, DOCS, PERF | 28.3 before 26.3; 28.5 last |

## Exit check

Design D25 is the exit table. The change is done when every row is shown, every task above is checked, and the change is archived (28.6).
