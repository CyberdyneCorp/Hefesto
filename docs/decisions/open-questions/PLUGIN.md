# Open Questions — PLUGIN (plugin and extension API)

Capabilities: `plugin-api`, `plugin-packaging-and-distribution`, `plugin-security-and-platforms`, `plugin-sdk`. Product decision: `docs/decisions/product.md#P-20`.

These capabilities are `native`. Magic has no plugin API: it is extended through Tcl scripts and Tcl `load` of shared libraries, and Hefesto's sandbox forbids `load`. The "Magic behavior" field therefore records the nearest Magic mechanism, where there is one, and "Evidence" points at the Hefesto spec or the external rule involved.

### Q-PLUGIN-1: Stable C ABI versus a C++ API
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-plugins`)
- Magic behavior: none. Magic exposes Tcl commands only, and Tcl extensions use Tcl's own C stubs ABI.
- Evidence: openspec/specs/plugin-api/spec.md (Requirements "Stable C ABI", "Header-only C++20 wrapper")
- Options: (a) a stable C ABI plus a header-only C++20 wrapper (specified); (b) a C++20 API with an exported vtable ABI, which ties plugins to one compiler and standard library per platform; (c) out-of-process plugins speaking a message protocol (JSON-RPC or Cap'n Proto) over pipes.
- Recommendation: (a). C++ ABI stability across GCC/libstdc++, Clang/libc++ and Apple Clang releases cannot be guaranteed, and Hefesto would have to freeze its toolchain. A C ABI with `struct_size` versioning is the proven pattern (Vulkan, OpenFX, CLAP, Tcl stubs). Keep (c) in mind for Q-PLUGIN-2. Confirm with a prototype that the wrapper adds no measurable cost on the paint-iteration path (snapshot rectangle queries on 10⁷ tiles).
- Resolution: approved 2026-12-06 with (a): the stable C ABI `hefesto/plugin.h` with `struct_size` versioning plus the header-only C++20 wrapper `hefesto/plugin.hpp`, as specified. The wrapper-cost prototype is task 4.5 of `m13-plugins` (snapshot paint enumeration over 10^7 rectangles through the C ABI and through the wrapper, design D16), and the paint query shape is Q-PLUGIN-28.

### Q-PLUGIN-2: [platform] Crash isolation for native plugins
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-plugins`)
- Magic behavior: a crash in a Tcl extension loaded into Magic terminates Magic.
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Fault handling")
- Options: (a) in process, with breadcrumbs and safe mode (specified); (b) an optional out-of-process host for native plugins on desktop (a `hefesto-plugin-host` helper with shared-memory snapshots), selectable per plugin; (c) a WebAssembly runtime for "portable native" plugins, which would also run on iPadOS if App Review accepts it.
- Recommendation: (a) for 1.0. Prototype (b) for checks and importers, the extension points with the largest inputs and the highest crash risk. Evaluate (c) once the WASI component model and an embeddable runtime with a permissive license are stable.
- Resolution: approved 2026-12-06 with (a) for Desktop 1.0: native plugins run in process with breadcrumbs, crash attribution at the next launch and safe mode (`plugin-api` "Fault handling"; breadcrumb file Q-PLUGIN-21). The out-of-process host (b) for checks and importers is a non-shipping spike in round 4 of `m13-plugins` (task 19.4); WebAssembly (c) is re-evaluated after Desktop 1.0.

### Q-PLUGIN-3: [platform] macOS hardened runtime and library validation
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-plugins`)
- Magic behavior: none. Magic is not distributed as a notarized app.
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Native plugin hardening on desktop"); openspec/specs/hefesto-build-and-distribution/spec.md (signed and notarized macOS bundle)
- Options: (a) ship the notarized app with the `com.apple.security.cs.disable-library-validation` entitlement, and require plugin dylibs to be code-signed (any Developer ID) and notarized by their publisher; (b) keep library validation and load only plugins signed by Hefesto's team ID, which means Hefesto counter-signs registry plugins; (c) native plugins only in an out-of-process host (Q-PLUGIN-2 b) that carries the entitlement, while the main app keeps library validation.
- Recommendation: (a) for direct downloads, with the package signature (Ed25519) as Hefesto's own integrity check. If a Mac App Store build is ever planned, it must use (b) or (c), and that build is then likely limited to script plugins.
- Resolution: approved 2026-12-06 with (a): the notarized direct-download macOS app carries `com.apple.security.cs.disable-library-validation`; plugin dylibs must carry a valid code signature (any Developer ID), checked before mapping, and the Ed25519 package signature stays Hefesto's own integrity check. A Mac App Store build, if ever planned, uses (b) or (c) and is then limited to script plugins. The entitlement in the release build and the release signing with the Developer ID certificate are the user's (Apple account).

### Q-PLUGIN-4: [platform] User-installed script plugins on iPadOS and App Review
- Kind: platform
- Magic behavior: Magic runs arbitrary Tcl, including `exec`; there is no iPad Magic.
- Evidence: App Store Review Guidelines 2.5.2 (no downloading of executable code that changes features) and 4.7 (mini apps, plug-ins and similar software not embedded in the binary, with conditions); docs/decisions/cross-cutting.md#X-3 (the same risk for PDK scripts); openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Script plugins on iPadOS under App Review")
- Options: (a) allow user-installed sandboxed-Tcl script plugins (specified default), arguing that they are interpreted, sandboxed, cannot change the app's primary purpose, and that Hefesto offers a reporting channel as 4.7 asks; (b) curated mode only: built-in plugins plus script plugins bundled in the app or in curated PDK packs; (c) no third-party plugins on iPad.
- Recommendation: ask App Review together with the X-3 PDK-script question, before the iPad beta. Keep (b) ready as a build switch, as specified. Never ship native or JIT code on iPad.
- Resolution: platform — user-installed sandboxed-Tcl script plugins are allowed on iPadOS by default, with the curated-mode build switch as the fallback if App Review rejects them (P-20, X-3, 2026-11-07).

### Q-PLUGIN-5: Plugin licensing and GPL plugins
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/hefesto-licensing/spec.md (Apache-2.0, clean-room rule for GPL sources); openspec/specs/plugin-sdk/spec.md (Requirement "SDK contents and license")
- Options: (a) allow any license, including GPL-3.0 (compatible with Apache-2.0 in that direction), and never bundle GPL plugins with Hefesto; (b) allow only permissive licenses in the official catalog; (c) no restriction at all.
- Recommendation: (a). The official catalog requires an SPDX expression and displays it. Plugins bundled in the app, or as built-in iPad plugins, must be Apache-2.0-compatible and must not be GPL, because of App Store distribution. Get legal review on whether a GPL plugin that links the Apache-2.0 SDK headers creates obligations for Hefesto. It should not, because the headers flow into the plugin and not the reverse.
- Resolution: approved 2026-12-06 with (a): any license, including GPL-3.0, is allowed for third-party plugins; the official catalog requires and shows an SPDX expression; plugins bundled with Hefesto (built-in, iPad, samples) must be Apache-2.0-compatible and not GPL. The legal review of whether a GPL plugin linking the Apache-2.0 SDK headers creates obligations for Hefesto stays open as a user item (counsel), joined to the M13 counsel review; it does not block implementation.

### Q-PLUGIN-6: Expressiveness of declarative panels
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-plugins`)
- Magic behavior: Magic's Tk GUI lets scripts build arbitrary Tk widgets (capability `ui-gui-managers`).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Panels and views")
- Options: (a) the fixed node set (specified), extended in minor API versions; (b) add a `canvas` node with a host-defined 2D drawing list (lines, rectangles, text), so plugins can draw custom views without platform APIs; (c) allow native desktop widgets through Raven, which breaks iPad parity and the Raven confinement rule.
- Recommendation: (a) now, and (b) in API 1.1 if sample authors need it. Reject (c).
- Resolution: approved 2026-12-06 with (a): the fixed node set of `plugin-api` "Panels and views" for API 1.0; a `canvas` node (b) is considered for API 1.1 only if sample authors need it; (c) is rejected.

### Q-PLUGIN-7: Catalog governance and hosting
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-packaging-and-distribution/spec.md (Requirement "Plugin catalog")
- Options: (a) an official catalog run by the Hefesto project, with conformance-suite gating and manual review for native plugins; (b) a federated model in which anyone can host a signed catalog and users add catalogs by URL; (c) both.
- Recommendation: (c). The official catalog stays disabled until the user enables it, as P-20 says. Define key rotation and revocation (a signed revocation list inside `index.json`) before the first public catalog.
- Resolution: approved 2026-12-06 with (c): an official catalog (conformance-gated, manual review for native plugins) and user-added signed catalogs by URL. The official catalog stays disabled until the user enables it. Key rotation and the signed revocation list inside `index.json` are specified in `m13-plugins` round 4 (task 23.2) before any public catalog; generating and keeping the official catalog key is the user's.

### Q-PLUGIN-8: Access to the `magic::` Tcl namespace from script plugins
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; planned by `openspec/changes/m13-plugins`)
- Magic behavior: Magic Tcl scripts call `magic::<cmd>` directly.
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Script plugins"); openspec/specs/hefesto-scripting/spec.md
- Options: (a) script plugins reach Magic commands only through `hefesto::plugin::run_command` (specified), so that every call goes through the permission check; (b) expose `magic::` directly in the plugin interpreter, wrapped with permission checks per command.
- Recommendation: (a) for 1.0, because it gives one audited path. Revisit (b) if porting existing Magic Tcl utilities as plugins proves too cumbersome. Each `magic::` command would need a read-only or mutating classification.
- Resolution: approved 2026-12-06 with (a): script plugins reach Magic commands only through `hefesto::plugin::run_command`, so every call passes the permission check and the built-in command classes of Q-PLUGIN-18. (b) is revisited after Desktop 1.0 if porting Magic Tcl utilities proves too cumbersome.

### Q-PLUGIN-9: Plugin API version while Hefesto is before Desktop 1.0
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-api/spec.md (Requirements "API versioning", "Deprecation policy"); openspec/specs/plugin-sdk/spec.md (Requirement "Header guarantees": release CI compares each release's headers with the previous release of the same major)
- Question: The spec fixes the rules for a published API, but the ABI is built over four implementation rounds and will need layout changes before Desktop 1.0. What version does the header carry until then, and when does the ABI check start?
- Options:
  - (a) The header carries `HF_API_VERSION_MAJOR 1`, `HF_API_VERSION_MINOR 0` and `HF_API_PROVISIONAL 1` until the M13 exit. While provisional, struct layouts and tables may change between rounds; the host loads only plugins built against the same header (it compares `HF_API_BUILD_ID`, a hash of the header text that the plugin passes back in `hf_plugin_api`) and refuses others with `PLUGIN-LOAD-001` naming the provisional build. At the M13 exit `HF_API_PROVISIONAL` becomes 0, the build-id check is dropped, and the 1.0 headers become the ABI-check baseline.
  - (b) Publish 1.0 in round 1 and add later functions as minors 1.1, 1.2, ... during the rounds.
  - (c) Use major 0 during development and switch to 1 at the exit.
- Recommendation: (a). The 1.0 layout is the first one users see; minors during development would freeze early mistakes for 24 months, and a major 0 to 1 switch would change every sample's manifest at the exit.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Provisional API before Desktop 1.0" (ADDED); `m13-plugins` design D5, tasks 3.1 and 28.3.

### Q-PLUGIN-10: How native plugin libraries and their dependencies are loaded
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: Tcl `load` uses the platform loader with the process's search paths.
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Native plugin hardening on desktop": search paths restricted to `bin/<platform>/` and the system libraries; `LD_LIBRARY_PATH` and `DYLD_*` SHALL NOT affect loading); openspec/specs/hefesto-architecture/spec.md (Requirement "Platform-independent core": no process or loader headers in the core)
- Question: The core may not call `dlopen`, and on Linux the dynamic linker reads `LD_LIBRARY_PATH` once at process start, so unsetting it later does not stop it from resolving a plugin's `DT_NEEDED` entries. How is the rule met?
- Options:
  - (a) The core declares a `plugin::NativeLoader` interface; `hefesto-cli` and the desktop shell implement it (`src/cli/plugin_loader_posix.cpp`, shared with the desktop). Before mapping, a bounded reader in the core lists the library's dependencies (ELF `DT_NEEDED`, `DT_RPATH`/`DT_RUNPATH`; Mach-O `LC_LOAD_DYLIB`, `LC_RPATH`). Each dependency is either a file in the plugin's own `bin/<platform>/` (mapped first, by absolute path, depth-first) or a name on the host's system-library allow list (Linux: the glibc, libstdc++, libgcc_s and libm sonames; macOS: paths under `/usr/lib/` and `/System/Library/`). Anything else, any `RPATH`/`RUNPATH` entry other than `$ORIGIN`, and `@executable_path` are refused with `PLUGIN-LOAD-006`, naming the dependency. Mapping uses `RTLD_NOW | RTLD_LOCAL` with an absolute path. On macOS the hardened runtime also ignores `DYLD_*` variables.
  - (b) Re-execute the host with a cleaned environment when `LD_LIBRARY_PATH` or `DYLD_*` is set.
  - (c) Require plugins to be statically linked except for libc.
- Recommendation: (a). It enforces the rule exactly and keeps the core free of loader headers; (b) changes the environment of every tool Hefesto runs, and (c) is not possible with libstdc++ on every distribution.
- Resolution: approved 2026-12-06 with (a): `plugin-security-and-platforms` Requirement "Native library dependency resolution" (ADDED); `m13-plugins` design D7, tasks 6.4 and 6.5.

### Q-PLUGIN-11: Which thread is the command thread
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: Magic is single-threaded; Tcl commands run on the interpreter's thread.
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Threading rules"); openspec/specs/hefesto-architecture/spec.md (Requirement "Concurrency model": one writer at a time, which is the command thread)
- Question: Hefesto's dispatcher runs on the main thread in `hefesto-cli` and on the desktop's UI thread today. Is "the command thread" a separate thread, and what does `HF_E_WRONG_THREAD` compare against?
- Options:
  - (a) The command thread is the thread that owns the session's command dispatcher, whichever it is; the plugin bridge records its id when the session starts and every `command-thread` host function compares against it. On the desktop that is the UI thread today, so panel callbacks and command handlers run on the same thread; plugins may not rely on that.
  - (b) Introduce a dedicated command thread for plugins now.
- Recommendation: (a). It matches the architecture as built and keeps the spec's contract, which never promises that the two threads differ.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Command thread identity" (ADDED); `m13-plugins` design D9, task 8.1.

### Q-PLUGIN-12: Argument syntax of plugin commands
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: Magic commands parse their own positional arguments; there is no common option syntax.
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Plugin commands in the command API": an ordered schema of name, type, required flag and default; examples `viafix::stitch -pitch abc`, `hello::greet -name ada`)
- Question: How are arguments written on a command line, and how is each type parsed?
- Options:
  - (a) Named only: `-<name> <value>` pairs in any order. An unknown name, a repeated name, a missing value, a missing required argument and a value that does not parse are `PLUGIN-CMD-002`, naming the argument. Types: `int` is a decimal 64-bit integer; `double` a finite decimal or exponent number (no `inf` or `nan`); `string` any UTF-8 without NUL; `bool` a Tcl boolean (`1 0 true false yes no on off`); `coord` the coordinate syntax of the `box` command (internal units, or a value with a unit suffix such as `0.5um`), converted to internal units; `layer` must name a layer type of the current technology; `cell` must name a loaded cell; `enum` must equal one of its values. Defaults are applied before the call. A bare `-<name>` with no value is an error, also for `bool`.
  - (b) Positional in schema order, with optional `-name value` for the rest.
  - (c) Both positional and named.
- Recommendation: (a). One form is easier to validate, log and document; the command log writes every argument by name, so a logged line replays the same way after a plugin adds an argument.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Plugin command arguments and results" (ADDED); `m13-plugins` design D10, task 8.2.

### Q-PLUGIN-13: How plugin command results and log lines are written
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: Magic's Tcl commands set the interpreter result as a string or list.
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Plugin commands in the command API": result `none`, `int`, `double`, `string` or a list; recorded in the command log with its arguments)
- Question: How is a result shown to Tcl, the console and `hefesto-cli`, and what exact line goes into the command log?
- Options:
  - (a) Result: `none` is the empty string; `int` decimal; `double` the shortest text that reads back to the same value (`std::to_chars`), with `.0` appended to integral values; `string` as is; a list becomes a Tcl list of its elements with Tcl's quoting. Log line: `<prefix>::<name>` followed by every argument, the given ones and the defaulted ones, each as `-<name> <value>` in schema order, values in the result format above and Tcl-quoted when needed.
  - (b) JSON results everywhere.
- Recommendation: (a). It is what a Tcl caller expects, and logging defaulted arguments makes a logged line replay identically if a later plugin version changes a default.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Plugin command arguments and results" (ADDED); `m13-plugins` design D10, task 8.3.

### Q-PLUGIN-14: The `import` and `export` commands
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: Magic has no `import` or `export` command; each format has its own (`gds read`, `cif write`, `lef read`, ...).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Importers and exporters": reachable through `import -format <id> <file>` and `export -format <id> <file>`; an exporter receives a read-only snapshot)
- Question: Are `import` and `export` new top-level commands, do they also accept built-in formats, what does an exporter's snapshot contain, and how is the output file written?
- Options:
  - (a) Two new Hefesto-native top-level commands. `import -format <id> <file>` and `export -format <id> [-cell <name>] <file>` accept plugin format ids only; `import -list` and `export -list` print the plugin formats (id, name, extensions, data kind), one per line in id order. Built-in formats keep their own commands; the desktop's open, import and export dialogs list both kinds. `-cell` defaults to the edit cell; the exporter's snapshot is that cell and its hierarchy. Output goes to `<file>.hf-tmp` in the same directory and is renamed over `<file>` only when the exporter returns `HF_OK`; on failure the temporary file is removed and an existing `<file>` is unchanged. Files are opened through the platform file services (sandbox-scoped on iPadOS), so the plugin never sees a path.
  - (b) `import`/`export` also dispatch the built-in formats (`-format gds` and so on).
- Recommendation: (a). Duplicating every built-in format behind a second command adds aliases with their own option rules for no gain; the dialogs already unify the two for users.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Import and export commands" (ADDED); `m13-plugins` design D11, task 9.3.

### Q-PLUGIN-15: Host byte streams for importers and exporters
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Importers and exporters": input as a host byte stream; the importer bounds its allocations); openspec/specs/hefesto-security/spec.md (file readers bound their allocations)
- Question: What can a plugin do with a stream, and what bound does the host itself enforce?
- Options:
  - (a) Input streams offer `read(buf, cap, *n)`, `size()` (known for files) and `seek(offset)`; output streams offer `write(buf, n)` only. The host refuses an import whose input is larger than the setting `plugins.import.maxBytes` (default 4 GiB) with `PLUGIN-IO-003` before calling the plugin, and fails an export whose output passes `plugins.export.maxBytes` (default 16 GiB) with `PLUGIN-IO-004`. Commands run by an importer count against the per-call command budget of Q-PLUGIN-16.
  - (b) Hand the plugin the whole file as one memory buffer.
- Recommendation: (a). Streams keep memory flat for large inputs, and the host caps stop a runaway plugin even if it ignores its own bounds.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Import and export commands" (ADDED); `m13-plugins` design D11, task 9.1.

### Q-PLUGIN-16: Input limits for manifests, registrations and plugin-provided values
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; input-limit caps are pre-approved with the recommended value; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-packaging-and-distribution/spec.md (Requirement "Manifest format"); openspec/specs/plugin-api/spec.md (registrations, command results, diagnostics); openspec/specs/hefesto-security/spec.md (bounded readers)
- Question: The manifest and the values a plugin passes back across the ABI are untrusted input. Which caps apply, and what happens at a cap?
- Options:
  - (a) Manifest: file ≤ 1 MiB, JSON nesting ≤ 32, duplicate keys refused (`PLUGIN-MAN-002` naming the key), `provides` ≤ 7 unique entries, `permissions` ≤ 64, `dependencies` ≤ 64, `authors` ≤ 32 of ≤ 256 characters, `platforms` and `entry` keys from the platform list only. Registrations per plugin: ≤ 1024 commands, ≤ 64 importers, ≤ 64 exporters, ≤ 256 checks, ≤ 64 panels, ≤ 64 overlays, ≤ 256 PDK items; ≤ 32 arguments per command, ≤ 256 `enum` values of ≤ 64 bytes; descriptor strings ≤ 4 KiB (help text ≤ 64 KiB). Per call: a string argument ≤ 1 MiB; a result ≤ 1 000 000 list elements and ≤ 64 MiB of text; ≤ 10 000 diagnostics, after which one `PLUGIN-DIAG-002` gives the number dropped; ≤ 1 000 000 commands run through `run_command` by one plugin callback (`PLUGIN-CMD-005` past it). A registration past a count cap fails with `HF_E_LIMIT` and `PLUGIN-REG-004`; a result past a cap fails the call with `PLUGIN-CMD-004`. Every cap is identical in both `magic-compat` modes.
  - (b) No host caps; rely on the conformance suite.
- Recommendation: (a). Native plugins can still crash the process, but caps make script plugins and honest-but-buggy native plugins fail with a diagnostic instead of exhausting memory.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Plugin input limits" (ADDED); `m13-plugins` design D14, tasks 5.3, 8.4 and 9.5.

### Q-PLUGIN-17: Diagnostic codes that plugins emit
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Stable C ABI": details through `host->emit_diagnostic`; Requirement "Checks": codes `<PREFIX>-<CHECK>-<nnn>`); openspec/specs/hefesto-diagnostics/spec.md
- Question: Which codes may a plugin emit outside checks, and how is a diagnostic attributed?
- Options:
  - (a) Every plugin diagnostic code SHALL match `<PREFIX>-<WORD>-<nnn>`, with `<PREFIX>` the manifest prefix upper-cased, `<WORD>` matching `[A-Z][A-Z0-9]{0,15}` and three digits. A code that does not match is replaced by `PLUGIN-DIAG-001` with the same severity and the original code kept in the text. Every record carries the plugin id and version as its origin, and a severity outside `info`, `warning` and `error` is mapped to `error`.
  - (b) Free-form codes.
- Recommendation: (a). It stops a plugin from emitting `DRC-...` or `PLUGIN-SEC-...` codes that look like host findings, and keeps diagnostics filterable per plugin.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Diagnostics from plugins" (ADDED); `m13-plugins` design D12, task 3.4.

### Q-PLUGIN-18: Which built-in commands a plugin may run, and with which permission
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none; Magic scripts can run every command.
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Permissions": `layout.write` covers `run_command` and `post_command` with commands that change design data; `project.write` covers the project file)
- Question: The command registry does not record whether a built-in command changes design data, writes files or affects the session. How does `run_command` decide the permission?
- Options:
  - (a) A table owned by the plugin area classifies built-in commands: `read` (needs `layout.read`), `mutate` (needs `layout.write`), `file-write` (`save`, `writeall`, `gds write`, `cif write`, `lef write`, `def write`, `plot`, `ext2spice` and the other writers: needs `project.write`, and the target path must lie in the project folder), and `denied` (`quit`, `exit`, `shell`, `source`, `plugin`, `setting set` of security settings, `crash`, the `*`-prefixed test commands, `mcp`). A command not in the table is `mutate`. As a second guard, if a `read` command opened an undo step or modified a cell, the host rolls it back and fails with `HF_E_PERMISSION`, `PLUGIN-SEC-001` and an internal-error diagnostic naming the misclassified command. A test lists every registered command and fails when one is missing from the table, so new commands get classified.
  - (b) Classify only by observing undo events after the fact.
  - (c) Let `layout.write` allow every command.
- Recommendation: (a). File writes and session commands do not show up in the undo log, so observation alone (b) cannot enforce `project.write` or stop `quit`; (c) gives one permission far too much.
- Resolution: approved 2026-12-06 with (a): `plugin-security-and-platforms` Requirement "Built-in command classes for plugins" (ADDED); `m13-plugins` design D13, task 7.3.

### Q-PLUGIN-19: Where grants and enabled states are stored, and grants for development roots
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Consent UI": grants stored per plugin id, permission set and signing key id); openspec/specs/plugin-packaging-and-distribution/spec.md (Requirements "Uninstall and disable", "Command-line management": `--yes-permissions`); openspec/specs/hefesto-settings/spec.md (Requirement "Preference sync")
- Question: Where are grants and enabled states kept, are they synced, and what grants does a plugin loaded from an extra root (`--plugin-path`, developer mode) get?
- Options:
  - (a) One file `<app data>/plugins/state.json` (schema 1, ≤ 4 MiB, written atomically) holds per plugin id the enabled state, the pinned version if any, and the grants as (sorted permission set, key id or `unsigned`, kind, date). It is never synced (preference sync excludes it), because a grant is a local trust decision. A plugin from an extra root is loaded only with developer mode on (desktop) or `--developer-mode` (`hefesto-cli`). In `hefesto-cli` its grants are exactly the declared permissions that `--yes-permissions` lists, and a missing one fails the load with `PLUGIN-SEC-004`, as for installation; on the desktop the consent sheet is shown as for any plugin, marked `unsigned` when unsigned. The test harness grants the declared permissions.
  - (b) Store grants in the layered settings, with sync.
- Recommendation: (a). A grant follows the machine and the key, not the user's preferences.
- Resolution: approved 2026-12-06 with (a): `plugin-security-and-platforms` Requirement "Grant and state store" (ADDED); `m13-plugins` design D13, tasks 6.6 and 7.2.

### Q-PLUGIN-20: The consecutive-error rule
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Fault handling": 5 consecutive `HF_E_INTERNAL` returns disable the plugin for the session)
- Question: Are the 5 counted per callback or per plugin, what resets the count, and can the user enable the plugin again in the same session?
- Options:
  - (a) One counter per plugin across all its callbacks. Any callback that returns another status (including `HF_OK` or a non-internal error) resets it; a status outside the documented set counts as `HF_E_INTERNAL`. After `PLUGIN-FAULT-001` the plugin is `disabled` for the session; the user may enable it again (counter reset to 0), which re-runs `init`. The disabled state is not stored, so the next launch loads the plugin again.
  - (b) A counter per callback kind.
- Recommendation: (a). It matches "consecutive callbacks" literally and keeps one explainable rule.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Fault counter and breadcrumbs" (ADDED); `m13-plugins` design D15, task 12.3.

### Q-PLUGIN-21: The crash breadcrumb file
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Fault handling": a breadcrumb before each native callback; the next launch names the plugin; crash reports include the plugin id and version); openspec/specs/hefesto-product-operations/spec.md (Requirement "Opt-in crash reporting")
- Question: How is the breadcrumb recorded cheaply on every callback, and how does the crash reporter of the operations plan read it?
- Options:
  - (a) A 4 KiB file `<app state>/plugins/breadcrumb`, mapped once at startup (desktop and `hefesto-cli`; the iPadOS static-table build keeps it in memory only). Before each native callback the bridge writes plugin id, version, callback kind and a sequence number into the mapping and sets an `open` byte; after the callback it clears the byte. A clean exit writes `clean`. At launch, `open` without `clean` means the previous session ended inside that plugin: the host shows the prompt of "Fault handling" and hands the record to the crash reporter through `plugin::last_breadcrumb()`. The operations change calls only that function; it owns the crash report format.
  - (b) A write and fsync per callback.
  - (c) A signal handler that writes the plugin name at crash time.
- Recommendation: (a). A store into a shared mapping costs nanoseconds and survives a crash; (b) costs a system call per callback, and (c) is not async-signal-safe in general.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Fault counter and breadcrumbs" (ADDED); `m13-plugins` design D15, task 12.4.

### Q-PLUGIN-22: Plugin management inside the command language
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-packaging-and-distribution/spec.md (Requirement "Command-line management": `hefesto-cli plugin ...` subcommands)
- Question: Are the `plugin` subcommands only `hefesto-cli` argv modes, or also a command in the command language that scripts and the console can run?
- Options:
  - (a) Both. `hefesto-cli plugin <sub>` is an argv mode that runs without opening a session. A `plugin` command in the command language offers `list [-json]`, `info <id>`, `enable <id>`, `disable <id>` and `verify <id|file>`; `install`, `remove` and `update` are argv-mode and GUI only, because they need consent. The `plugin` command is `denied` to plugins (Q-PLUGIN-18) and refused from PDK and project scripts in the sandbox, so only the user's console, startup file and `-c` lines can enable a plugin.
  - (b) Argv mode only.
- Recommendation: (a). Users need to toggle plugins from the console and batch scripts, while installation stays behind consent.
- Resolution: approved 2026-12-06 with (a): `plugin-packaging-and-distribution` Requirement "Plugin command" (ADDED); `m13-plugins` design D8, tasks 6.7 and 20.6.

### Q-PLUGIN-23: The desktop plugin manager screen
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirements "Consent UI", "Developer mode"); openspec/specs/plugin-packaging-and-distribution/spec.md (Requirements "Installation", "Updates", "Uninstall and disable", "Plugin catalog"); openspec/specs/hefesto-design-system/spec.md (Requirement "Screen patterns follow the reference mockups")
- Question: What does the desktop offer for plugins, and where?
- Options:
  - (a) A Plugin Manager window from Options > Plugins… (and the macOS app menu): an installed list (name, version, kind, trust, state, "not available" reasons) with search; a details pane (manifest facts, provides, permissions in the consent wording, grants with Revoke, dependencies and dependents, diagnostics of the last load); Install from File…, Enable/Disable, Uninstall (with "remove data"), Check for Updates; a Catalogs tab (add by URL, enable the official catalog, browse, install); developer mode with extra roots and Reload for script plugins. Modal sheets: the consent sheet, the post-crash "start with this plugin disabled" prompt and the update-consent sheet. The developer-mode indicator is a status-bar segment. A toolkit-free view model in `plugin/view/`; the board `docs/design/mockups/Plugins.dc.html` is drawn in round 2 and signed off by delegation (user's rule of 2026-12-04); iPadOS screens are M14.
  - (b) A page inside a general Settings window.
- Recommendation: (a). Plugins have enough state (trust, grants, versions, catalogs) for their own window, and it follows the pattern of the PDK manager.
- Resolution: approved 2026-12-06 with (a): `m13-plugins` design D18, tasks 17.1 and 24.1-24.4; the `hefesto-design-system` bullet is added with the board (task 17.1).

### Q-PLUGIN-24: Reading and writing `.hfplugin` ZIP archives
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-packaging-and-distribution/spec.md (Requirement "Package format"); openspec/specs/plugin-sdk/spec.md (Requirement "Packaging tool": reproducible `pack`)
- Question: The core has tar and zlib but no ZIP code. Which ZIP features are read, which header wins, and how is `pack` made byte-identical?
- Options:
  - (a) A ZIP reader and writer in the plugin area over zlib. The central directory is authoritative; each local header must agree with it (name, method, sizes, CRC), otherwise `PLUGIN-PKG-003`. Accepted: methods 0 and 8, data descriptors, ZIP64 only when a size or offset needs it. Refused with `PLUGIN-PKG-001`: encryption, other methods, multi-disk archives, overlapping entries, a comment over 64 KiB, and data before the first local header. Names must be valid UTF-8 (flag bit 11, or pure ASCII). CRC-32 is checked on extraction. The writer sorts entries by byte-wise path, stores the DOS time 1980-01-01 00:00:00, writes no extra fields, uses deflate level 9 unless stored is smaller, and sets external attributes 0644 (0755 for `bin/` entries).
  - (b) Use a third-party ZIP library (minizip-ng or libzip).
- Recommendation: (a). The subset is small, the strict rules are what make it safe, and the reader must be fuzzed in the core anyway; a library brings features the spec forbids.
- Resolution: approved 2026-12-06 with (a): `plugin-packaging-and-distribution` Requirement "Package archive rules" (ADDED); `m13-plugins` design D17, tasks 20.1 and 21.1.

### Q-PLUGIN-25: Where SHA-256 and Ed25519 come from
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-packaging-and-distribution/spec.md (Requirement "Package signatures": CryptoKit on macOS and iPadOS, libsodium on Linux); docs/decisions/audit/DECISIONS.md#D-13; src/core/include/hefesto/pdk/sha256.hpp (the core's portable SHA-256, a recorded deviation); Q-TAPEOUT-154 (`m13-operations`: one shared Ed25519 and SHA-256 module for updates and plugins)
- Question: The core cannot link libsodium or CryptoKit, and CryptoKit is a Swift API. How is D-13 met for plugin signatures, given that Q-TAPEOUT-154 already decided a shared module for update verification?
- Options:
  - (a) Use the shared platform module of Q-TAPEOUT-154: `src/platform_crypto/` behind the core header `hefesto/platform/signature.hpp` (Ed25519 verify, one-shot and streaming SHA-256; a Swift file with `@_cdecl` exports for CryptoKit on Apple platforms, pinned libsodium on Linux), created by whichever of `m13-operations` and `m13-plugins` lands first and reused unchanged by the other. The plugin area calls it through a thin `plugin::Crypto` adapter so that unit tests can substitute a test service. Signing and key generation, which only the SDK tool `hefesto-plugin` needs, are a separate header `hefesto/platform/signing.hpp` in the same module, added by this change (append-only; the verify API is not touched). Without the module, verification fails with `PLUGIN-SIG-005`; there is no core fallback. The RFC 8032 vectors and PLUGIN-SIG-02 run on every platform.
  - (b) A plugin-only crypto service in the hosts (`src/cli/crypto_*`), separate from the update verifier.
  - (c) A portable Ed25519 in the core, like the PDK's SHA-256.
- Recommendation: (a). One audited implementation for both consumers, following D-13 and Q-TAPEOUT-154. If the Swift shim cannot be built in the macOS CI, the fallback (libsodium on macOS too) is a D-13 deviation for the user, decided once for both changes.
- Resolution: approved 2026-12-06 with (a): `plugin-packaging-and-distribution` Requirement "Signature and digest providers" (ADDED); `m13-plugins` design D17, task 20.2; aligned with Q-TAPEOUT-154 (`m13-operations` design D7).

### Q-PLUGIN-26: Built-in plugins in Hefesto's own builds
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "No runtime code loading on iPadOS": built-in plugins through a static table with renamed entry points); docs/decisions/product.md#P-20
- Question: Does Desktop 1.0 ship any built-in plugin, and how is the static table tested before the iPadOS app exists?
- Options:
  - (a) Desktop 1.0 ships no built-in plugin. The static table is generated by CMake from `HEFESTO_BUILTIN_PLUGINS` (empty by default) and exercised by a test host that links `hello-c` and `hello-cpp` with renamed entries (`hf_plugin_entry_hello`, `hf_plugin_entry_hellocpp`) on Linux and macOS (PLUGIN-PLAT-04). The iPadOS app (M14) uses the same mechanism.
  - (b) Ship the samples as built-ins in release builds.
- Recommendation: (a). Built-ins are app code and need a product reason; the mechanism is tested without shipping anything.
- Resolution: approved 2026-12-06 with (a): `plugin-security-and-platforms` Requirement "Built-in plugin table" (ADDED); `m13-plugins` design D7, task 6.8.

### Q-PLUGIN-27: Measuring a script plugin's memory
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none.
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Script plugin sandbox": 512 MiB per interpreter by default; on excess the call fails and the interpreter is reset); cmake/Tcl.cmake (Tcl is built in-tree with carried patches)
- Question: Tcl has no per-interpreter memory limit. How is the limit measured?
- Options:
  - (a) A carried patch to the in-tree Tcl build routes `Tcl_Alloc`, `Tcl_Realloc` and `Tcl_Free` through counting wrappers that charge a thread-local "current interpreter" account, which the plugin bridge sets around each script-plugin callback. Bytes are charged at allocation and credited at free (blocks carry their size). When an account passes its limit, the allocation still succeeds, the interpreter is asked to stop at the next command boundary (as the time limit does), and the call fails with `plugin memory limit exceeded`; the interpreter is then deleted and recreated, and the plugin's `init` re-run.
  - (b) Only a process-wide limit.
- Recommendation: (a). It meets the per-plugin rule with a small patch to code Hefesto already builds and patches.
- Resolution: approved 2026-12-06 with (a): `plugin-security-and-platforms` Requirement "Script plugin memory accounting" (ADDED); `m13-plugins` design D19, task 13.3.

### Q-PLUGIN-28: Shape of the snapshot paint query
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `openspec/changes/m13-plugins`)
- Magic behavior: none (Magic's `DBSrPaintArea` calls a C function per tile).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Layout access": paint per layer as rectangles, clipped to an optional area); Q-PLUGIN-1 (no measurable wrapper cost on 10^7 tiles)
- Question: Does the host call the plugin once per rectangle, or does the plugin pull rectangles in batches, and in which order?
- Options:
  - (a) Pull in batches: `hf_snapshot_paint_begin(snap, cell, layer, area, &iter)`, then `hf_paint_iter_next(iter, hf_rect* out, uint32_t cap, uint32_t* n)` until `*n` is 0, then `release(iter)`. Rectangles are the cell's own paint of that layer (not flattened) as the plane's tiles, in the plane's canonical tile enumeration order, which is deterministic for a given database. A flattened variant can come in a later minor.
  - (b) A callback per rectangle.
- Recommendation: (a). One ABI crossing per batch keeps the cost near the core's own iteration, and pulling avoids re-entering the plugin from inside a host lock.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Snapshot paint enumeration" (ADDED); `m13-plugins` design D16, task 9.4.

### Q-PLUGIN-29: Diagnostic code of an exception caught by the C++ wrapper
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1, SDK workstream)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Stable C ABI", scenario "Exception at the boundary": `HF_E_INTERNAL` "with the exception's `what()` text as a diagnostic"; Requirement "Diagnostics from plugins": codes `<PREFIX>-<WORD>-<nnn>`, others rewritten to `PLUGIN-DIAG-001` with the original code in the text)
- Question: Which code and text does `hefesto/plugin.hpp` give the diagnostic it emits when an exception escapes a plugin callback, and what for an exception that is not a `std::exception`?
- Options:
  - (a) Code `<PREFIX>-EXCEPTION-001` with the manifest prefix (the wrapper takes it in `hf::Plugin`'s constructor), severity `error`, text exactly `what()`, or `unknown exception` for any other thrown object. The code is valid under Q-PLUGIN-17, so the host keeps it.
  - (b) An empty code, which the host rewrites to `PLUGIN-DIAG-001`, so the text gets the original code prepended.
- Recommendation: (a). The text stays exactly `what()`, as the scenario reads, and the code names the plugin.
- Resolution: approved 2026-12-06 with (a): `plugin-api` Requirement "Stable C ABI", ADDED scenario "Exception that is not a std::exception"; `hefesto/plugin.hpp` (`hf::Plugin::guard`); test `tests/sdk/wrapper_test.cpp` "Exception at the boundary" (PLUGIN-ABI-04).

### Q-PLUGIN-30: `hf_str` layout and the struct-versioning rule
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Stable C ABI": rule 3 says every boundary struct starts with `struct_size`; rule 4 gives `hf_str {const char* data; uint64_t len;}`); src/sdk/include/hefesto/plugin.h
- Question: Rule 3 and rule 4 contradict each other for `hf_str`. Does `hf_str` carry `struct_size`?
- Options:
  - (a) `hf_str` is the one frozen exception: a two-field value type, never extended; rule 3 reads "except `hf_str`".
  - (b) Add `struct_size` to `hf_str`, enlarging every string field and making string literals awkward to write.
- Recommendation: (a). Strings are values, not extensible records, and every plugin builds them inline.
- Resolution: approved 2026-12-06 with (a): `plugin-api` "Stable C ABI" rule 3 amended, scenario "String value without struct_size"; `src/sdk/include/hefesto/plugin.h` (static LP64 asserts); raised by the CORE workstream.

### Q-PLUGIN-31: Units of logged `coord` arguments
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Plugin command arguments and results": `coord` converted to internal units; the log line uses the result format)
- Question: A `coord` argument is converted to internal units before the call. How does the log line write it so that it replays to the same value?
- Options:
  - (a) Internal units with the `i` suffix (`-x 20i`), which `cmd::parse_distance` reads back exactly whatever the session's units.
  - (b) The value as typed, which replays differently when the units setting changed in between.
- Recommendation: (a). A bare number replays in lambda and does not repeat the call; this was a real bug in round 1, fixed with a regression test.
- Resolution: approved 2026-12-06 with (a): `plugin-api` "Plugin command arguments and results", scenario "Logged coordinate replays exactly"; `bridge::canonical_log_line`; test "Logged coordinates replay under other units" (tests/unit/plugin/bridge/handler_test.cpp).

### Q-PLUGIN-32: Command table of plugin commands
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Plugin commands in the command API": commands are `<prefix>::<name>`); src/core/include/hefesto/cmd/registry.hpp (layout client table with unique-prefix abbreviation; exact-name script table)
- Question: Which command table holds plugin commands, and may they be abbreviated?
- Options:
  - (a) The exact-name table (`cmd::kScriptClient`): never abbreviated, no registry change, Tcl errors always raise; `help` does not list them yet.
  - (b) The layout client table, where unique prefixes resolve (`viafix::st`), and the class table would see abbreviated names.
- Recommendation: (a). Abbreviation of namespaced plugin commands would change meaning whenever another plugin command is added.
- Resolution: approved 2026-12-06 with (a): `bridge::register_plugin_command`; test "Abbreviated names never match plugin commands". Listing plugin commands in `help` is left to R2 (HARNESS).

### Q-PLUGIN-33: Undo group for commands declared `mutates: false`
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Plugin commands in the command API": a plugin command is one undo step, rolled back on failure)
- Question: Does a command that declares `mutates: false` also get the undo group and rollback?
- Options:
  - (a) Yes: every plugin command runs inside one undo group, rolled back on an error status, whatever it declares.
  - (b) No group for `mutates: false`; a misdeclared command could then leave half its edits.
- Recommendation: (a). The declaration is the plugin's claim; the host does not rely on it for rollback.
- Resolution: approved 2026-12-06 with (a): `bridge::make_command_handler`; tests "Plugin command is one undo step", "Failure rolls back".

### Q-PLUGIN-34: Status `run_command` returns for a failed command
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Threading rules"; Requirement "Stable C ABI" status list)
- Question: Which `hf_status` does `run_command` return when the built-in command fails, is unknown, or is refused by its class?
- Options:
  - (a) A failed command `HF_E_INVALID_ARG`, an unknown command `HF_E_NOT_FOUND`, a refused class `HF_E_PERMISSION`; the diagnostics travel with the result.
  - (b) One status (`HF_E_INTERNAL`) for every failure.
- Recommendation: (a). Plugins can tell a typo from a permission problem without parsing text.
- Resolution: approved 2026-12-06 with (a): `bridge/install.cpp` `run_status`; tests "run_command takes one known command", "run_command applies the command classes".

### Q-PLUGIN-35: Resolution of `layer` arguments
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Plugin command arguments and results": `layer` is the name of a layer type of the current technology)
- Question: Is a `layer` argument matched exactly, or like `paint` (unique prefix and aliases), and how is it logged?
- Options:
  - (a) Resolved like `paint` (unique prefix or alias), passed to the plugin and logged by its long name.
  - (b) Exact long names only.
- Recommendation: (a). It matches what users type everywhere else, and the log stays exact.
- Resolution: approved 2026-12-06 with (a): `bridge::parse_args`; test "Defaulted argument is logged" (`-layer m1` logged as `metal1`).

### Q-PLUGIN-36: Caps on format extensions and list nesting
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Plugin input limits"); user's standing rule on crafted-input limits
- Question: How many extensions may one format declare, and how deep may a list result nest?
- Options:
  - (a) 32 extensions per format (PLUGIN-IO-050 past it); list results nested at most 32 deep (PLUGIN-CMD-004 past it), each tested at and one past the cap in both magic-compat modes.
  - (b) No caps.
- Recommendation: (a). Pre-approved under the input-limit rule.
- Resolution: approved 2026-12-06 with (a): `io::read_format_desc`, `bridge::from_plugin_value`; cap tests in tests/unit/plugin/io and tests/unit/plugin/bridge.

### Q-PLUGIN-37: Name rules for commands, arguments, formats and extensions
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirements "Plugin commands in the command API", "Importers and exporters")
- Question: Which characters may command, argument and format names and file extensions use?
- Options:
  - (a) Command and argument names `[a-z][a-z0-9_]{0,47}`; format names `[a-z][a-z0-9_-]{0,47}` after the prefix; extensions a dot plus 1-16 of `[a-z0-9_-]`.
  - (b) Any UTF-8 text without whitespace.
- Recommendation: (a). Names stay valid Tcl words and file-dialog filters without quoting.
- Resolution: approved 2026-12-06 with (a): `bridge::read_command_desc`, `io::read_format_desc`; refusal tests in tests/unit/plugin/bridge and io.

### Q-PLUGIN-38: What a snapshot holds
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirements "Layout access", "Snapshot paint enumeration")
- Question: Does `snapshot_open` copy the whole library, and how are contacts and split tiles reported?
- Options:
  - (a) The edit cell's hierarchy plus the selection; contacts listed from their home plane only; a split (non-Manhattan) tile reported as its bounding rectangle once per side.
  - (b) Every loaded cell.
- Recommendation: (a). It bounds the copy to what a command works on and keeps paint enumeration exact once.
- Resolution: approved 2026-12-06 with (a): `snapshot::take`; tests "Snapshot isolation", "Batches cover the paint once".

### Q-PLUGIN-39: Output of `import -list` and `export -list`
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Import and export commands": `-list` lists the plugin formats)
- Question: In which form do `-list` results come?
- Options:
  - (a) One line per format, `<id>\t<name>\t<extensions>`, extensions space-separated, lines joined by newlines in the command result.
  - (b) A Tcl list of dicts.
- Recommendation: (a). Readable in the console and easy to split in scripts.
- Resolution: approved 2026-12-06 with (a): `io_cmd` list formatting; test "import -list and export -list" (tests/unit/plugin/cmd).

### Q-PLUGIN-40: How a plugin command's undo group is rolled back
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/changes/m13-plugins/design.md D4/D10 (named shared addition `UndoLog::abort_open_step`); src/core/src/editor (post_command closes each nested command's step); src/core/src/mcp/tools/undo_step.cpp
- Question: Nested commands a plugin runs close their own undo steps, so no step is open when the plugin returns. How is the group made and rolled back?
- Options:
  - (a) A step mark taken before the call; success merges the steps since the mark into one labelled step (`UndoLog::merge_since`), failure merges, undoes and discards the redo entry (`discard_redo`), as the MCP undo-step tool already does. `undo/` is unchanged.
  - (b) Add `UndoLog::abort_open_step` and stop `post_command` from closing steps of nested plugin commands (a change to the shared editor dispatch).
- Recommendation: (a). It reuses existing undo primitives and touches no shared file; the UNDO owner should still review it.
- Resolution: approved 2026-12-06 with (a): `bridge::roll_back_since`; tests "Plugin command is one undo step", "Failure rolls back" (both modes, no redo entry left). Design D4/D10 wording updated in the as-landed notes.

### Q-PLUGIN-41: Startup when the enabled set does not resolve
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Plugin lifecycle"); openspec/specs/plugin-packaging-and-distribution/spec.md (Requirement "Dependency and version compatibility")
- Question: When the whole enabled set has no solution at startup, what loads, and in which state are dependents of a plugin that did not become active?
- Options:
  - (a) The largest set that resolves, adding plugins in id order; one PLUGIN-DEP diagnostic per refused plugin. A dependent whose dependency is not active stays `verified` and gets PLUGIN-LOAD-004 naming it.
  - (b) Load nothing and report the conflict.
- Recommendation: (a). One bad plugin does not take every other plugin down, and the order is deterministic.
- Resolution: approved 2026-12-06 with (a): `registry::Runtime::start_set`; tests in tests/unit/plugin/registry (DEP-01/02, init failure leaves dependents verified).

### Q-PLUGIN-42: The `plugin` command in a user's own script files
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-packaging-and-distribution/spec.md (Requirement "Plugin command": refused from plugins and sandboxed scripts); src/core/src/cmd/host_access.cpp (origins that may reach the host)
- Question: `hefesto-cli file.tcl` runs the file with origin `script`, the same origin as PDK and project scripts. Is `plugin` refused there too?
- Options:
  - (a) Refused for every origin that may not reach the host (script, key, plugin, agent) with SCRIPT-SANDBOX-008; `-c` lines and typed lines may use it.
  - (b) Allow it in the top-level script named on the command line, which needs a new origin.
- Recommendation: (a). It needs no new origin, and the argv mode `hefesto-cli plugin ...` covers batch use.
- Resolution: approved 2026-12-06 with (a): `registry/plugin_command.cpp`; test PLUGIN-CLI-03.

### Q-PLUGIN-43: Project folder of plugin file writes in hefesto-cli, and the output path of `export`
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Built-in command classes for plugins": `file-write` targets must stay in the project folder); src/cli/app.cpp (`--project`, else the working directory, as block discovery does)
- Question: hefesto-cli has no open-project concept for the class check, and `export` puts its file after a variable number of options. What is the project folder, and how is `export`'s target found?
- Options:
  - (a) The `--project` folder, else the working directory; the class table gains a 'last argument' target (`kTargetLastArg`) used by `export`, and `import -list` / `export -list` are `read`.
  - (b) Refuse every plugin `file-write` in hefesto-cli, and list `export` as denied.
- Recommendation: (a). Plugins can write their own formats inside the project, and the rule matches block discovery.
- Resolution: approved 2026-12-06 with (a): `Runtime::attach`, `cli::Session::start_plugins`, `perm/command_class_table.inc`; test "Plugin export writes only inside the project".

### Q-PLUGIN-44: A struct_size that ends inside a field
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Stable C ABI", rule 3); the fuzz (nightly) run 47641934962 found a SEGV in `bridge::enum_values` when an `hf_arg_desc` `struct_size` cut through the `enum_values` pointer and `abi::read_struct` copied its low 4 bytes.
- Question: rule 3 says only fields lying entirely within `struct_size` are read, but the struct reader has no field table. What does the host do with a `struct_size` that ends inside a field?
- Options:
  - (a) Every boundary struct is 8-byte aligned (checked by a static assertion in the reader), so every real `struct_size` is a multiple of 8: the host copies `struct_size` rounded down to a multiple of 8, and a cut field reads as its default. `struct_size` itself is kept as written.
  - (b) Refuse a `struct_size` that is not a multiple of 8 with PLUGIN-REG-005.
- Recommendation: (a). It needs no new refusal, gives the same result as rule 3 for every size a compiler can produce, and keeps a malformed size from turning into a wild pointer.
- Resolution: approved 2026-12-06 with (a): `abi::readable_bytes` / `abi::read_struct` in `plugin/abi/struct_reader.hpp`; regression test "A struct_size that cuts through a field leaves the field at its default" and the seed `tests/fuzz/corpus/fuzz_plugin_abi_desc/regression_cut_pointer`.

### Q-PLUGIN-45: `undo` and `redo` run by a plugin inside its own command
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1 review)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Plugin commands in the command API": a failed plugin command leaves the layout unchanged; the command is one undo step); `undo`/`redo` are `mutate` in `perm/command_class_table.inc`; `UndoLog::merge_since` returns 0 once the position drops below the mark (review of PR #188)
- Question: A plugin with `layout.write` can run `undo` through `run_command` inside its command: the position drops below the command's mark, so a later failure cannot be rolled back and the user's previous step is gone. What does the host do?
- Options:
  - (a) `run_command` refuses `undo` and `redo` with `HF_E_PERMISSION` and PLUGIN-SEC-001 while a plugin callback is open or `run_command` is nested; a failure whose nested commands cleared the history (for example `load`) says that its edits could not be undone.
  - (b) Allow them and fail the plugin command with an internal error when the mark is no longer reachable.
- Recommendation: (a). The user's history cannot be moved by a plugin command, and the rollback guarantee holds for every command that leaves the history in place.
- Resolution: approved 2026-12-06 with (a): `bridge::run_command` (`scope_refusal`), `bridge::roll_back_since`; tests "A plugin command cannot undo a user step" and "A failure after a history clear says the edits stay" (both modes).

### Q-PLUGIN-46: What an exporter may run through `run_command`
- Kind: ambiguity
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1 review)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Importers and exporters": an exporter receives a read-only snapshot; Requirement "Plugin input limits": 1 000 000 commands per callback); `io_cmd::run_export` opened no callback, so the budget was not counted and mutations were not rolled back (review of PR #188)
- Question: An exporter can call `run_command`. Which commands may it run, and is its run a callback with its own command budget?
- Options:
  - (a) The exporter's run is a callback with its own budget of 1 000 000 commands and a read-only scope: only `read`-class commands are admitted (a misclassified read is rolled back with PLUGIN-SEC-005); every other command is refused with `HF_E_PERMISSION` and PLUGIN-SEC-001.
  - (b) Let exporters run any command their permissions allow, inside an undo group rolled back after the export.
- Recommendation: (a). It matches "read-only snapshot" and needs no rollback of an export.
- Resolution: approved 2026-12-06 with (a): `io_cmd::run_export` (`bridge::Session::Callback`, `bridge::Session::ReadOnly`), `bridge::scope_refusal`; tests "An exporter cannot change the design" and "Commands run by an exporter are capped" (both modes).

### Q-PLUGIN-47: Thread of `snapshot_open`
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1 review)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Threading rules": every host function is `any-thread` or `command-thread`); `snapshot_open` read `editor->edit_cell` before taking the database lock, and the dispatcher holds that lock exclusively for a whole command (review of PR #188)
- Question: `snapshot_open` was documented `any-thread`. From a worker it races on the edit cell, and a command that joins such a worker deadlocks on the database lock. What is its thread class?
- Options:
  - (a) `command-thread`: from another thread it returns `HF_E_WRONG_THREAD` with no side effect; the snapshot it returns, and every snapshot query, stays `any-thread`.
  - (b) `any-thread` with a try-lock: `HF_E_BUSY` while a command runs.
- Recommendation: (a). Exporters and checks receive their snapshot from the host, so no R1-R4 callback needs to open one from a worker, and the rule is simple to state and test.
- Resolution: approved 2026-12-06 with (a): `snapshot/install.cpp` (`open_impl`), `hefesto/plugin.h`; test "snapshot_open is command-thread" (both modes).

### Q-PLUGIN-48: Origin of plugin diagnostics before the core record has an origin field
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1 review)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Diagnostics from plugins": every diagnostic carries `plugin:<id>@<version>`); `diag::Diagnostic` has no origin field (open item for hefesto-diagnostics); the sink dropped `PluginDiagnostic::origin` (review of PR #188)
- Question: Until `diag::Diagnostic` gains an origin field, how does a plugin diagnostic name its plugin once it leaves the plugin area?
- Options:
  - (a) The text starts with `plugin:<id>@<version>: ` wherever a record leaves the plugin area (load-time sink, command and importer/exporter results), through one function `plugin::diag::with_origin`.
  - (b) Keep the requirement partial until the field exists.
- Recommendation: (a). The requirement holds now, and the later field replaces one function.
- Resolution: approved 2026-12-06 with (a): `plugin::diag::with_origin` (`diag/emitter.cpp`), used by `registry/native_instance.cpp`, `bridge/install.cpp`, `io/install.cpp`; tests "A plugin diagnostic names its plugin" (both modes).

### Q-PLUGIN-49: Row cap of the rect-csv-io sample
- Kind: platform
- Status: approved 2026-12-06 (user's standing rule of 2026-12-02: follow the recommendation; raised by `m13-plugins` round 1 review)
- Magic behavior: none (native capability).
- Evidence: plugins/samples/rect-csv-io (task 10.3): each row costs the importer two commands (`box`, `paint`), and the host runs at most 1 000 000 commands per callback (Q-PLUGIN-16); the reader accepted 1 000 000 rows (review of PR #188); user's standing rule on crafted-input limits
- Question: With 1 000 000 rows allowed, any file over 500 000 rows failed with the host's PLUGIN-CMD-005 instead of importing or naming the sample's own cap. What is the cap?
- Options:
  - (a) 500 000 rows on import and export (EXAMPLE-CSV-002 past it), tested at and one past the cap.
  - (b) Keep 1 000 000 and paint each row with one command.
- Recommendation: (a). Pre-approved under the input-limit rule; it needs no new command form, and an exported file always imports again.
- Resolution: approved 2026-12-06 with (a): `rectcsv::kMaxRows` in `plugins/samples/rect-csv-io/src/rect_csv.hpp`; tests "rect-csv-io: the row cap fits the host's per-callback command budget" and the reader and exporter bound tests in `tests/sdk/rect_csv_test.cpp`.

### Q-PLUGIN-50: Caps on posted commands and tasks
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; input limit, pre-approved; raised by `m13-plugins` round 2, RUNTIME)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Threading rules": `post_command` is `any-thread`, plugins use `submit_task`); Requirement "Plugin input limits" lists no cap for either; user's standing rule on crafted-input limits
- Question: A plugin can post lines and submit tasks from any thread without bound, so a loop on a worker fills memory. Which caps apply?
- Options:
  - (a) At most 10 000 posted lines waiting and 64 tasks queued or running per plugin; past a cap `HF_E_LIMIT` with `PLUGIN-THR-002` (lines) or `PLUGIN-THR-003` (tasks); a posted line also follows the `run_command` line rules (1 MiB, UTF-8 without NUL, `PLUGIN-CMD-002`); identical with `magic-compat` ON and OFF.
  - (b) No caps beyond the host's memory.
- Recommendation: (a). Pre-approved under the input-limit rule.
- Resolution: approved 2026-12-15 with (a): `thread::kMaxPostedPerPlugin`, `thread::kMaxTasksPerPlugin` (`src/core/include/hefesto/plugin/thread/`); tests "Posted commands waiting per plugin: 10000 accepted, the next refused", "Tasks per plugin: 64 accepted, the next refused", "A posted line follows the run_command line rules" (both modes). Spec: plugin-api "Plugin input limits" (rows and scenario "Too many posted commands").

### Q-PLUGIN-51: Where an exporter runs, and what it may run
- Kind: ambiguity
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, RUNTIME)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Threading rules": exporters on "a host background worker"; `run_command` is `command-thread`); Q-PLUGIN-46 (an exporter's read-only scope and budget), Q-PLUGIN-47 (`snapshot_open` is `command-thread`)
- Question: Moving exporters to a worker makes every `run_command` they make return `HF_E_WRONG_THREAD`, which breaks the read-only commands Q-PLUGIN-46 allows them.
- Options:
  - (a) The snapshot is taken on the command thread, the exporter runs on a worker, and the command thread waits and serves the worker's `run_command` calls, so the read-only scope and the budget of Q-PLUGIN-46 hold; `snapshot_open` from the worker stays `HF_E_WRONG_THREAD`.
  - (b) Keep exporters on the command thread.
- Recommendation: (a). It is the spec's thread with the R1 exporter contract kept.
- Resolution: approved 2026-12-15 with (a): `bridge::Session::run_delegated` and `call_on_command_thread`, `cmd/io_commands.cpp` `run_exporter`; tests "An exporter runs on a worker while the command thread serves its run_command calls", "A worker keeps reading its snapshot while the command thread edits". Integration (R2): a script plugin's exporter stays on the command thread, because its Tcl interpreter belongs to the thread that created it (`abi::PluginSlot::command_thread_only`, `FormatRegistry::Exporter::command_thread`); test "A script exporter runs on the command thread when the session has an executor" (both modes). Spec: plugin-api "Threading rules" (scenario "Exporter served by the command thread"). Review fix (R2): the exporter runs on a delegate thread of its own (`Session::run_delegated`), never on the pool plugin tasks use, which tasks waiting for cancellation could fill so the command thread waited forever; hefesto-cli no longer gives plugin tasks the session's shared pool; an exception from the exporter is rethrown on the command thread. Tests "An export completes while the plugin's tasks fill every worker", "A delegate's exception is rethrown on the command thread" (both modes); spec scenario "Export while the plugin's tasks fill the workers".

### Q-PLUGIN-52: When and how posted commands run
- Kind: ambiguity
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, RUNTIME)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Scenario "Posted command": "SHALL run later on the command thread as its own undo group, and SHALL be logged")
- Question: "Later" is not defined, nor what happens when the posted line is refused or fails, or when the plugin stops before it runs.
- Options:
  - (a) Posted lines are drained from the editor's post-command update, outside plugin callbacks, nested `run_command` and replay scope; each runs as a top-level command with origin `plugin:<id>@<version>` (own undo step, logged); the command class is checked against the posting plugin's grants when the line runs; a refusal or failure is `PLUGIN-THR-001` through the plugin's emitter; lines still waiting when the plugin stops are dropped with `PLUGIN-THR-004`.
  - (b) Run posted lines on a timer of the command thread, refusals silently dropped.
- Recommendation: (a). Deterministic between commands, and nothing a plugin posts is lost without a record.
- Resolution: approved 2026-12-15 with (a): `thread::PostQueue`, `Runtime::drain`, `bridge::run_posted`; tests "Posted command", "A posted command waits while a plugin callback is open", "A posted command is checked against the plugin's grants when it runs", "Stopping a plugin drops its posted commands" (both modes); script plugins post through `hefesto::plugin::post_command` (integration), test "A script plugin posts a command that runs between commands". Spec: plugin-api "Threading rules" (scenario "Posted command refused when it runs"). Review fix (R2): a script plugin's posted lines are dropped with PLUGIN-THR-004 when it is disabled (`ScriptPlugin::Impl::stop` calls `Threads::stop`), and a line taken for a drain whose plugin was disabled before it ran gives PLUGIN-THR-004 too. Tests "A script plugin's posted lines are dropped when it is disabled", "A posted line of a plugin disabled before it runs is dropped with PLUGIN-THR-004" (both modes); spec scenario "Script plugin's posted lines dropped when it is disabled".

### Q-PLUGIN-53: Layout of the breadcrumb file
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, RUNTIME)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Fault counter and breadcrumbs": a 4 KiB file, id, version, callback kind and sequence per callback); Q-PLUGIN-21; nested callbacks (`run_command` of another plugin's command, up to depth 16)
- Question: One record cannot name the right plugin when callbacks nest, and the file layout is not given.
- Options:
  - (a) A 256-byte header (`HFBC`, layout 1, `clean` flag) plus 15 slots of 256 bytes; each open callback claims a free slot (one that finds none writes no record), and the open record with the highest sequence names the crash.
  - (b) One record, overwritten by each callback.
- Recommendation: (a). The innermost callback is the one that crashed, and the layout fits the 4 KiB the spec fixes.
- Resolution: approved 2026-12-15 with (a): `fault::Breadcrumb` (`src/core/src/plugin/fault/`); tests "The latest open record names the crash", "Breadcrumb slots: 15 callbacks open at once, the 16th writes no record", "Crash attribution (PLUGIN-FLT-01)". Spec: plugin-api "Fault counter and breadcrumbs" (scenario "Nested callbacks name the innermost plugin").

### Q-PLUGIN-54: Which callbacks the fault counter counts, and how the disable happens
- Kind: ambiguity
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, RUNTIME)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Fault counter and breadcrumbs": "across all its callbacks", "disabled for the session", "SHALL NOT be stored"); Q-PLUGIN-20
- Question: Do `init`, `shutdown` and task callbacks count, when does the disable happen (a callback may be running), and what happens to plugins that depend on the faulted one?
- Options:
  - (a) Every callback counts, `init`, `shutdown` and tasks included; the call that reaches 5 emits `PLUGIN-FAULT-001` and the plugin is disabled between two commands, with its dependents; nothing is written to `state.json`.
  - (b) Count command handlers only and disable at once.
- Recommendation: (a). It follows "all its callbacks" and never unloads code a callback is still running.
- Resolution: approved 2026-12-15 with (a): `fault::Counter`, `bridge::invoke`, `Runtime::disable_faulted`; tests "PLUGIN-FLT-02: faulting tasks count like any callback", "Success resets the counter", PLUGIN-FLT-02/-03/-04 in `plugin_runtime_test_host`. Spec: plugin-api "Fault counter and breadcrumbs" (scenario "Faulted plugin disabled between commands"). Review fix (R2): script plugins follow it too: enabling resets the counter (it stayed at 5, so the plugin was never disabled again), and `init` and the shutdown hook run through `bridge::invoke` (the re-init after a memory reset runs inside the counted callback that passed the limit and is not counted again). Tests "A script plugin re-enabled after its fault limit is disabled again by five more faults", "A script plugin's init and shutdown are counted callbacks" (both modes).

### Q-PLUGIN-55: Script time-limit setting outside its range
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; input limit, pre-approved; raised by `m13-plugins` round 2, SCRIPT)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Script plugin sandbox": 10 s per callback by default, configurable)
- Question: What happens to `plugins.script.timeLimitSeconds.<id>` values outside 1-600 s or not whole numbers?
- Options:
  - (a) Clamp an out-of-range value to the nearest bound and ignore a value that is not a whole number (default 10 s), each with warning `PLUGIN-SCR-004` naming the key; identical in both `magic-compat` modes.
  - (b) Refuse the setting and use the default.
- Recommendation: (a).
- Resolution: approved 2026-12-15 with (a): `script::resolve_limits` (`src/core/src/plugin/script/limits.cpp`); tests "Time limit setting: 1-600 s, clamped at and one past each bound", "Out-of-range limit settings are clamped with a warning at load" (both modes). Spec: plugin-security-and-platforms "Script plugin sandbox" (scenario "Time limit outside its range").

### Q-PLUGIN-56: Script memory-limit setting range
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; input limit, pre-approved; raised by `m13-plugins` round 2, SCRIPT)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Script plugin memory accounting": 512 MiB by default, configurable); Q-PLUGIN-27
- Question: Which range and invalid-value rule apply to `plugins.script.memoryLimitMiB.<id>`?
- Options:
  - (a) 16-16384 MiB, clamped to the nearest bound, a value that is not a whole number ignored, each with `PLUGIN-SCR-004`.
  - (b) Any positive value.
- Recommendation: (a).
- Resolution: approved 2026-12-15 with (a): `script::resolve_limits`; test "Memory limit setting: 16-16384 MiB, clamped at and one past each bound" (both modes). Spec: plugin-security-and-platforms "Script plugin memory accounting" (scenario "Memory limit outside its range").

### Q-PLUGIN-57: Tcl form of script registrations and host errors
- Kind: ambiguity
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, SCRIPT)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-api/spec.md (Requirement "Script plugins": a namespace that "mirrors the C API one to one"; Scenario "Script command")
- Question: What are the Tcl signatures of the registrations, and how does a refused host call reach the script?
- Options:
  - (a) `register_command name argspec body ?-help h? ?-mutates?` with argspec items `{name type ?required|optional? ?-default v? ?-help h? ?-values list?}`, the body run as a procedure with one local per argument; `register_importer|register_exporter id extensions body ?-name n? ?-kind k?` with variables `in`, or `snapshot`, `cell` and `out`; `on_shutdown body`; a status other than `HF_OK` is a Tcl error `hefesto::plugin::<cmd>: <HF_E_*>: <code> <text>`.
  - (b) Mirror the C structs as dicts.
- Recommendation: (a).
- Resolution: approved 2026-12-15 with (a): `src/core/src/plugin/script/tcl_api.cpp`, `src/sdk/tcl/hefesto-plugin.tcl`; test "Registrations follow the C API's rules" (both modes). Spec: plugin-api "Script plugins" (scenario "Refused call is a Tcl error").

### Q-PLUGIN-58: Handles and large results in Tcl
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; input limit, pre-approved; raised by `m13-plugins` round 2, SCRIPT)
- Magic behavior: none (native capability).
- Evidence: Requirement "Plugin input limits"; Q-PLUGIN-16; a Tcl list of every rectangle of a large cell
- Question: How do snapshot and stream handles cross into Tcl, and which caps apply to the results a script receives?
- Options:
  - (a) Opaque words `snapshot<N>`, `istream<N>`, `ostream<N>`, cells as integer handles; `snapshot_paint` returns at most 1 000 000 rectangles per call and `istream_read` at most 16 MiB per call; past a cap `PLUGIN-SCR-005`; a callback's streams and an exporter's snapshot are borrowed for the callback.
  - (b) No caps beyond the C API's.
- Recommendation: (a). Pre-approved under the input-limit rule.
- Resolution: approved 2026-12-15 with (a): `tcl_api.cpp` (`kMaxPaintRects`, `kMaxReadBytes`); tests "Script istream_read: 16 MiB per call; one byte more refused" (integration, both modes) and the forged-handle seeds of `fuzz_plugin_script_api`. Review fix (R2): the 1 000 000-rectangle cap is tested at and one past it ("snapshot_paint cap: 1000000 rectangles at the cap, 1000001 refused", `script::drain_paint`), and the cap is also bounded by the plugin's memory limit at 512 bytes a rectangle (`script::paint_rect_cap`; 32 768 at the 16 MiB minimum), because the host builds the list outside Tcl's accounted allocator; tests "snapshot_paint cap follows the plugin's memory limit" and "snapshot_paint past the memory-limit cap fails with PLUGIN-SCR-005" (native, run once). Spec scenario "Script paint past its memory-limit cap". Spec: plugin-api "Plugin input limits" (row and scenario "Script read past its cap").

### Q-PLUGIN-59: Registrations when a script plugin's init runs again
- Kind: ambiguity
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, SCRIPT)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Script plugin memory accounting": the interpreter is reset past the limit); Q-PLUGIN-27
- Question: A memory reset re-runs the entry script while a command of the plugin may still be on the stack. What happens to its registrations?
- Options:
  - (a) A memory reset keeps the registrations and re-binds them (an existing command keeps its schema and gets the new body; new ones are registered); if the entry script fails again the plugin answers `HF_E_STATE` with `PLUGIN-SCR-008` until reload or re-enable. A developer reload is a full shutdown plus init.
  - (b) Remove and redo the registrations on a reset too (frees the running command's handler).
- Recommendation: (a). (b) is unsafe.
- Resolution: approved 2026-12-15 with (a): `ScriptPlugin` (`script_plugin.cpp`); tests "A memory reset re-runs init and keeps the plugin's commands", "A nested callback past the memory limit resets once the outer one ends" (both modes). Spec: plugin-security-and-platforms "Script plugin memory accounting" (scenario "Commands survive a reset").

### Q-PLUGIN-60: Secondary caps of a panel tree
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; input limit, pre-approved; raised by `m13-plugins` round 2, PANEL)
- Magic behavior: none (native capability).
- Evidence: design D20 (nodes, depth, table cells, image size, plot series and points); Q-PLUGIN-16 (string caps)
- Question: Which caps apply to the rest of a panel tree, and are D20's caps per table or per tree?
- Options:
  - (a) 1024 variables per panel, 256 table columns, 256 choice values of at most 64 bytes; table cells counted across the tree (100 000); at most 16 000 000 plot points and 64 MiB of image data per tree; strings with the Q-PLUGIN-16 caps (4 KiB ids, titles and cells; 64 KiB label text; 1 MiB commands and string variables); container spacing 0-4096; past a cap `PLUGIN-PANEL-002` and `HF_E_LIMIT`, identical in both modes.
  - (b) Only D20's caps, per node.
- Recommendation: (a).
- Resolution: approved 2026-12-15 with (a): `panel::` caps (`src/core/include/hefesto/plugin/panel/tree.hpp`); tests in `tests/unit/plugin/panel/limits_test.cpp` ("Panel limits of Q-PLUGIN-60: variables, columns, choice values", "Panel tables of 100000 cells; 100001 refused", "Panel images of 64 MiB in a tree; one byte more refused", "Panel plot of 16 series of 1000000 points; ...", "Panel strings: ..."), both modes. Spec: plugin-api "Plugin input limits" (row and scenario "Panel tree past a cap").

### Q-PLUGIN-61: Binary image payloads in hf_value
- Kind: ambiguity
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, PANEL)
- Magic behavior: none (native capability).
- Evidence: Requirement "Panels and views" (`image`: RGBA8 pixels or PNG bytes); `hf_value` has no bytes kind and rule 4 requires UTF-8 strings without NUL
- Question: How does a plugin pass RGBA pixels or PNG bytes for an image node?
- Options:
  - (a) STRING values under the image keys `rgba` and `png` only, read as raw bytes (no UTF-8 or NUL check), length-capped.
  - (b) A LIST of INTs, one per byte.
  - (c) A new `HF_VALUE_BYTES` kind (an ABI change).
- Recommendation: (a), identical in both modes.
- Resolution: approved 2026-12-15 with (a): `panel/value_reader.cpp`; test "Panel node image from RGBA pixels and from PNG bytes" (both modes). PNG images are checked by signature and IHDR size; decoding is the desktop panel host's (14.2). Spec: plugin-api "Panels and views" (scenario "Image from PNG bytes").

### Q-PLUGIN-62: Overlay dataset caps
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; input limit, pre-approved; raised by `m13-plugins` round 2, OVERLAY)
- Magic behavior: none (native capability).
- Evidence: Requirement "Overlays"; Q-PLUGIN-16 (64 overlays per plugin); view3d E3 (2^22 points)
- Question: Which caps apply to a plugin overlay dataset?
- Options:
  - (a) 64 datasets per plugin (`PLUGIN-REG-004`); 4 194 304 geometry points per dataset, a net counting one; 4096 polygon vertices; 1024 time steps; 16 777 216 samples (items times steps); 4 KiB strings; past a cap `PLUGIN-OVL-002` and `HF_E_LIMIT`, identical in both modes.
  - (b) No caps beyond the 64 datasets.
- Recommendation: (a).
- Resolution: approved 2026-12-15 with (a): `overlay::` caps (`src/core/include/hefesto/plugin/overlay/dataset.hpp`); tests in `tests/unit/plugin/overlay/limits_test.cpp` (one per cap, both modes). Spec: plugin-api "Plugin input limits" (row and scenario "Overlay dataset past a cap").

### Q-PLUGIN-63: How a panel button's command uses panel variables
- Kind: ambiguity
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, PANEL)
- Magic behavior: none (native capability).
- Evidence: Scenario "Same panel on both shells" (`viafix::stitch -pitch $pitch`)
- Question: Who substitutes `$pitch`, and how?
- Options:
  - (a) The host substitutes `$name` for a declared variable `[a-z][a-z0-9_]{0,47}` with its current value as one Tcl word: ints in decimal, doubles in shortest round-trip form keeping `.0`, bools `1`/`0`, strings brace-quoted when needed. A `$` not followed by a lower-case letter stays literal, and an undeclared `$name` is refused at registration (`PLUGIN-PANEL-001`).
  - (b) Pass the raw line and the variables to the plugin's callback.
- Recommendation: (a), identical in both modes.
- Resolution: approved 2026-12-15 with (a): `panel::Registry::press`; tests "Button command substitutes a string variable as one Tcl word (Q-PLUGIN-63)", "Same panel on both shells: the button issues the command with the field's value (core)" (both modes). Spec: plugin-api "Panels and views" (scenario "Button command with a string variable"). Review fix (R2): a string holding a vertical tab or a form feed, which Tcl splits words at but `cmd::Value` list quoting leaves bare, is brace-quoted or has them written `\v`/`\f` (`panel::scalar_word`); test "Button command keeps a value with a vertical tab or form feed as one Tcl word (Q-PLUGIN-63)" (both modes); spec scenario "Button command with a form feed in a variable". The root cause in `cmd/value.cpp` is reported to its owner.

### Q-PLUGIN-64: Panel updates: replace and set semantics
- Kind: ambiguity
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, PANEL)
- Magic behavior: none (native capability).
- Evidence: Requirement "Panels and views" ("A plugin updates its panel by replacing the tree or by setting variables")
- Question: What happens to variable values when a plugin replaces a panel, and how are several variables set at once?
- Options:
  - (a) Replacing the whole panel resets values to the new tree's initial values. `[set panel ID values [[NAME VALUE] ...]]` is all or nothing: an unknown panel or variable gives `PLUGIN-PANEL-003` and `HF_E_NOT_FOUND`; a mistyped value or one outside a choice gives `PLUGIN-PANEL-001`, and nothing changes. An INT is accepted for a DOUBLE variable. Plugin updates post no callback; only user edits do.
  - (b) Keep same-named, same-typed values on replace, and apply set pairs one by one.
- Recommendation: (a), identical in both modes.
- Resolution: approved 2026-12-15 with (a): `panel::Registry::replace`, `set_values`; tests "Panel set: variables updated all or nothing (Q-PLUGIN-64)", "Panel replaced whole: the new tree with its initial values (Q-PLUGIN-64)", "Panel choice variable holds only one of its values" (both modes). Spec: plugin-api "Panels and views" (scenario "Refused update changes nothing").

### Q-PLUGIN-65: How the test harness hosts a test file
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, HARNESS)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-sdk/spec.md (Requirement "Test harness": "a headless host built from the same core as `hefesto-cli`", "load one plugin, from a directory or a `.hfplugin`, plus its dependencies"); task 16.1
- Question: The spec names the assertion commands but not the session a test file runs in: one session for all files or one per file, which folder is the project, how the plugin's dependencies are found and which permissions are granted.
- Options:
  - (a) One `hefesto-cli` session per test file, run in process through `hefesto::cli::run`, in a fresh copy of the test file's folder (working directory and sandbox root; nothing is written next to the sources); the plugin is given in installed form (`<root>/<id>/<version>/`), its root and any `--plugin-path` roots are searched for dependencies, the enabled set is the plugin plus its dependencies (`--plugin <id>`), and the grants are the permissions the plugin and its dependencies declare unless `--yes-permissions` is given.
  - (b) One session for every test file of a run (faster, but a test leaks state into the next).
  - (c) A child `hefesto-cli` process per test file (isolation from crashes, but sanitizer runs and fuzzing then need the child built the same way).
- Recommendation: (a). Each test starts from a known state, the plugin runs exactly as in a user's headless run, and a sanitizer build of the harness covers host and plugin in one process.
- Resolution: approved 2026-12-15 with (a): `src/sdk/harness/runner.cpp`, `plugin_dir.cpp`; tests "The plugin under test must be in installed form" and `plugin.harness.junit` (two files in one process; it also guards the regression that a second session resolved relative Tcl paths against the first one's folder, fixed by the prelude's `cd`). Spec: plugin-sdk ADDED Requirement "Test harness sessions".

### Q-PLUGIN-66: What expect_layout_equal and expect_diagnostics compare
- Kind: ambiguity
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, HARNESS)
- Magic behavior: Magic writes `timestamp <seconds>` into every saved `.mag` (`DBWriteCell`); the golden cases mask that line (`mag-timestamp`).
- Evidence: openspec/specs/plugin-sdk/spec.md (Scenario "Golden layout test": "equals the golden file byte for byte"); tools/golden masks; `hefesto-cli --diagnostics=json`
- Question: A saved cell can never equal a golden file byte for byte while it carries its save time, and the format of `<golden.jsonl>` is not given.
- Options:
  - (a) The `.mag` is compared byte for byte except the `timestamp` line; the first differing line is printed as `line N: expected `...`, got `...``. A golden JSON Lines file lists the diagnostics emitted since the previous `expect_diagnostics` (or the start of the test file), in order: each golden object's members (any of severity, code, text, location, related) must equal the same members of the emitted diagnostic at that position, and the counts must be equal. `expect_error <code>` passes when the script raises a Tcl error naming the code or emits a diagnostic with the code (a failed Magic command reports and returns without a Tcl error).
  - (b) Compare whole files and whole diagnostic objects.
- Recommendation: (a). It is the golden pipeline's own mask, and golden diagnostics stay valid when a text that does not matter to the test changes.
- Resolution: approved 2026-12-15 with (a): `src/sdk/harness/compare.cpp`, `results.cpp`; tests "Golden layout test: the first differing line is reported", "Expected diagnostics compare the members the golden line names", "Assertion records are judged after the session", `plugin.harness.golden_layout`, `plugin.harness.first_difference`. Spec: plugin-sdk ADDED Requirement "Test harness sessions".

### Q-PLUGIN-67: The engine of --fuzz-importer
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, HARNESS)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-sdk/spec.md ("a libFuzzer entry point `--fuzz-importer <format-id>`"); Apple Clang ships no libFuzzer runtime; `tests/fuzz/fuzz_plugin_rect_csv` already fuzzes the sample's reader in process with libFuzzer
- Question: A libFuzzer entry point needs a libFuzzer build of the whole host, which the SDK's users on macOS cannot make, and which skips the host path (`import`, streams, undo) that a plugin author wants exercised.
- Options:
  - (a) A built-in, time-bounded mutation loop run through the harness's own session (`import -format <id> <file>`): seed corpus from `--corpus`, byte and token mutations, inputs with a new outcome kept, batches of at most 20 000 inputs or 30 s in fresh sessions, deterministic for a `--seed`; a failure is a crash, a sanitizer report, a hang past the watchdog or a batch that stops; refused inputs are counted, not failures. libFuzzer stays for in-tree fuzz targets.
  - (b) A real libFuzzer entry point, only in `-fsanitize=fuzzer` builds of the harness on Linux.
- Recommendation: (a). It runs everywhere the harness runs, under `--sanitize` too, and through the same code path as a user's import.
- Resolution: approved 2026-12-15 with (a): `src/sdk/harness/fuzz.cpp`, `tcl_scripts.cpp`; CTest `plugin.harness.fuzz_importer` (10 s smoke); PLUGIN-IO-03's 10-minute run is a CI dispatch. Spec: plugin-sdk ADDED Requirement "Test harness sessions".

### Q-PLUGIN-68: What --sanitize does in a build without sanitizers
- Kind: platform
- Status: approved 2026-12-15 (user's decision of 2026-12-15: approve with the recommended option; raised by `m13-plugins` round 2, HARNESS)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-sdk/spec.md ("run every test under AddressSanitizer and UndefinedBehaviorSanitizer builds of the harness when given `--sanitize`"); CI preset `linux-asan` (`HEFESTO_SANITIZERS=address,undefined`)
- Question: The sanitizers are a property of the build, not a run-time switch.
- Options:
  - (a) A sanitizer build of the harness runs the tests in place and says so; any other build re-executes `hefesto-plugin-test-sanitize` installed next to it, or exits 2 naming how to get a sanitizer build. CI runs the harness's own tests in the linux-asan job, where the positive case is checked.
  - (b) Ignore `--sanitize` outside sanitizer builds.
- Recommendation: (a). A test run that claims sanitizer coverage must have it.
- Resolution: approved 2026-12-15 with (a): `src/sdk/harness/sanitize.cpp`; CTest `plugin.harness.sanitize` (status 2 in plain builds, a sanitized run in the linux-asan job). Shipping a `hefesto-plugin-test-sanitize` in the SDK archive is DOCS 26.2. Spec: plugin-sdk ADDED Requirement "Test harness sessions".

### Q-PLUGIN-69: One command that allocates past a script plugin's memory limit
- Kind: platform
- Status: approved 2026-12-28 (user's standing rule of 2026-12-02: follow the recommendation; crafted-input limit, pre-approved at the recommended value; raised by the fix of the `fuzz_plugin_script_api` out-of-memory crash, CI run 52203832721)
- Magic behavior: none (native capability).
- Evidence: openspec/specs/plugin-security-and-platforms/spec.md (Requirement "Script plugin sandbox": on excess the call fails and the interpreter is reset; Requirement "Script plugin memory accounting": the interpreter is stopped at the next command boundary); Q-PLUGIN-27; the fuzz input `festo::plugin::regin [lrepeat 200000000 x]}`, whose one `lrepeat` allocated 1.6 GB under a 16 MiB limit
- Question: The account stops an evaluation only at the command boundary after the excess, and Tcl cannot fail an allocation without aborting the process. A command that sizes its result from a number in its words (`lrepeat 200000000 x`, `string repeat x 2000000000`, `format %2000000000s x`, `binary format x2000000000`) therefore allocates whatever the number asks for before any boundary. How is that bounded?
- Options:
  - (a) While a memory account with a limit is current, `lrepeat`, `string repeat`, `format` and `binary format` estimate their result from their words first (`lrepeat`: count x values x pointer size; `string repeat`: count x the string's bytes; `format`: the sum of each field's larger of width and precision; `binary format`: the counts of `a`, `A`, `x`, `@`, one byte per 8 bits of `b`/`B`, per 2 digits of `h`/`H`). When the estimate is more than the bytes left under the limit, the command allocates nothing, fails with a Tcl error, and the account is marked exceeded, so the call ends with `plugin memory limit exceeded` and the interpreter is reset as for any other excess; `catch` cannot keep the plugin running. The commands lose their compile procedures (a `format` of literal words is otherwise computed while a body is compiled), and safe child interpreters, with their own children, get the same commands. Interpreters without an account (console, schematic scripts) are unchanged.
  - (b) A fixed cap per command (for example 64 MiB), whatever the plugin's limit.
  - (c) Leave it to the process: the host is killed by the operating system or the allocator.
- Recommendation: (a). It enforces the limit the spec already gives, at the plugin's own setting, before the allocation instead of after it, and keeps one failure path (reset) for every excess.
- Resolution: approved 2026-12-28 with (a): `src/core/src/script/tcl/sandbox_sizes.cpp` (wrappers), `src/core/src/script/tcl/alloc_account.hpp`; tests "A command sized past the memory limit fails before it allocates", "An init sized past the memory limit fails the load" (both modes); fuzz seed `tests/fuzz/corpus/fuzz_plugin_script_api/oom_lrepeat.tcl`. Spec: plugin-security-and-platforms "Script plugin memory accounting" gets a sentence and scenario from the spec team (flagged in the PR). Commands whose result grows with the product of data sizes already held (`join`, `string map`, `regsub -all`, `split`) and constant folding in `expr` are not covered and are flagged with it.
