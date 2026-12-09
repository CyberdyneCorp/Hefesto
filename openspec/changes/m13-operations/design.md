# Design: M13 operations, onboarding and packaging

> Drafted 2026-12-06 against origin/main 5aca28ea. **Every decision this design cites was approved on 2026-12-06 with the recommended option** under the user's standing rule of 2026-12-02 (section "Decisions this design depends on"). Gate G0 passed at plan time.

## Context

See proposal.md for the motivation and the state of the code. The conventions of M0–M10 hold:
- SPDX headers.
- Catch2 tags `[cap:hefesto-product-operations]`, `[cap:hefesto-onboarding-and-help]` or `[cap:hefesto-build-and-distribution]` with `[req:<exact requirement heading>]`.
- Per-area diagnostic tables in `docs/diagnostics/codes/<area>.md`.
- Cognitive complexity of at most 15 per function in the core and 8–12 in the shell view models, measured with the cognitive-complexity skill. Irreducible functions are flagged in the pull request.
- No UI, GPU, Raven, process, signal or network headers in the core (`scripts/check_core_includes.py`); platform code lives in platform modules behind core interfaces.
- Golden expected outputs are captured only in CI (`golden-capture.yml`).
- Every requirement of both capabilities is `native`. The one Magic-visible behaviour is `help [pattern]` with `magic-compat` ON, which stays Magic's (Q-TAPEOUT-152).
- Crashes, undefined behaviour and hangs are fixed in both modes; every input limit applies in both modes (Q-TAPEOUT-148, -151, -153).

What is particular to this change:

1. **Privacy is a design property, not a filter.** Report and telemetry builders accept only typed fields; there is no path by which a cell, net, label, file or procedure name can reach them (D2).
2. **Nothing leaves the machine in tests or CI.** Endpoints are empty in every non-release build, and test builds refuse non-loopback hosts (D11).
3. **Signing belongs to the user.** Every signing step runs only with the user's secrets; without them the artifacts are produced and labelled unsigned. Nothing is faked (D17).
4. **Four parallel efforts share files with this one**, and the plugin change needs the same Ed25519 service (D3, D7).

## Goals / Non-Goals

**Goals:**
- Every desktop requirement of `hefesto-product-operations` (11 after the amendments) and `hefesto-onboarding-and-help` (8), and "Release packaging pipeline" of `hefesto-build-and-distribution`.
- Packages that install and start on Debian 11, Ubuntu 20.04–24.04, Fedora 40 and macOS 14+, built and smoke-tested in CI.
- A new user can create a project from a template for any of the three PDKs, open an example that is clean under the fabs' tools, and follow a tutorial.
- A command surface (`project new`, `crashreport`, `telemetry`, `update`, `help -full`, CLI flags) that scripts and CI can use, and desktop screens that issue the same commands.

**Non-Goals:** the items listed under "Non-goals" in proposal.md.

## Decisions

### D1. Rounds and gates

| Gate | Passes when | Unlocks |
|---|---|---|
| G0 decisions | Q-TAPEOUT-125..155 approved; specs amended; `openspec validate --all --strict`; `check_milestone_readiness.py --milestone M13` lists no entry for the two capabilities | every task (passed 2026-12-06) |
| G1 boards | the Operations and Onboarding boards drawn in both themes and signed off (by delegation) | the SHELL screens of each board |
| G2 crypto | `src/platform_crypto/` and `hefesto/platform/signature.hpp` on main with the RFC 8032 vectors passing on the three CI platforms (by this change or the plugin change) | update verification on real platforms; the plugin change's signature checks |
| G3 golden | OPS-TPL cases authored and captured (three identical runs) | template golden replays; OPS-EX and OPS-TUT cases follow the same rule in R3 |
| Exit | D22 | the capabilities |

| Round | Work | Waits for |
|---|---|---|
| R1 | SCAFFOLD (area, codes, platform modules, settings keys, command stubs); CRYPTO (Ed25519/SHA-256 service, test key); CONSENT (settings model, first-launch model, preview model); CRASH (handler writing local raw records, report builder, store, `crashreport list/show/delete`, the no-design-data test); UPDATE (manifest model and reader, signature verification against the test key, policy); PROJECT (template format and reader, `project new`, wizard view model, empty-layout and analog-block templates for the three PDKs); DESIGN (both boards); SHELL (first-launch sheet, Settings > Privacy & Updates with the preview, New Project wizard); PACKAGING (`package.yml` producing unsigned AppImage, `.deb` and macOS `.app` with MoltenVK); GOLDEN (OPS-TPL authoring and capture); FUZZ (manifest, signature line, template, raw record) | G0 |
| R2 | NET (POST, fake server, uploads); CRASH (next-launch prompt, sending); TELEMETRY (collection, queue, viewer, sending); UPDATE (feed check, download, macOS and AppImage install, `.deb` notice); SYSREQ (table, probes, messages, rendered page); PROJECT (std-cell and shuttle templates); HELP (metadata, registry attachment, coverage test); SHELL (crash prompt, telemetry viewer, update dialog, system message); PACKAGING (signing and notarization gated on secrets, smoke matrix, AppRun glibc check, zsync information); FUZZ (telemetry queue, requirements table, crash JSON) | R1; real-platform verification waits for G2 |
| R3 | EXAMPLES (nine designs, OPS-EX captures); TUTORIAL (engine, the eleven tutorials, OPS-TUT); HELP (`help -full`, `--help <command>`, help browser, OPS-HELP); SHELL (help browser, tutorial panel); PACKAGING (manual publish job, manifest signing); PERF; FUZZ (tutorial, help tables) | R2 |
| R4 | INTEGRATION: exit table D22, documentation, roadmap, CHANGELOG, notices | R3 |

### D2. Privacy boundary

- The crash record writer runs inside a signal handler and may read only: the signal number and code, the faulting address, `backtrace()` return addresses, the module table captured at startup and refreshed after each `dlopen` (base address, size, basename index into a fixed table of Hefesto and system module names), the diagnostic-code ring buffer (32 entries of `{code id, severity}` stored as integers), the uptime clock and the process kind. Nothing else is reachable from it.
- The report builder (next launch) adds the app version, commit, build type, OS and GPU strings, and symbol names through `dladdr` only for frames inside Hefesto's own modules (`hefesto`, `hefesto-cli`, `hefesto-simd`, `libhefesto_*`). A system-library frame keeps its module basename and offset only.
- Telemetry counts are keyed by integer ids: built-in command ids from the registry (a user procedure, macro or alias maps to `user-defined`) and dialog ids from a fixed enumeration. Names are resolved from those ids when the record is written, so no user string can enter.
- `tests/unit/ops/crash/no_design_data_test.cpp` and `tests/unit/ops/telemetry/no_design_data_test.cpp` plant `secret_adc`, `secret_net`, `secret_dir` and the user name and check every byte written (Q-TAPEOUT-132).

### D3. Layout of the code, workstreams and ownership

New core area `ops` (Q-TAPEOUT-125): `ops` appended to `HEFESTO_CORE_AREAS`; `src/core/src/ops/sources.cmake` including each subdirectory's `sources.cmake`; `ops/codes.cpp` assembling `<sub>/codes.inc`; a `CodeArea{"ops", "OPS", "docs/diagnostics/codes/ops.md", …}` row; codes `OPS-<SUB>-NNN` (`OPS-CONSENT`, `OPS-CRASH`, `OPS-TELEMETRY`, `OPS-UPDATE`, `OPS-SYSREQ`, `OPS-NET`, `OPS-PROJECT`, `OPS-TEMPLATE`, `OPS-TUTORIAL`, `OPS-HELP`). Unimplemented paths answer `OPS-NOTIMPL-001` until their workstream lands; none remains at exit.

| Module | Path | Owner |
|---|---|---|
| Settings keys, consent resolution, first-launch state | `ops/consent/` | CONSENT |
| Raw record format, report builder, report store | `ops/crash/` | CRASH |
| Counters, daily records, queue | `ops/telemetry/` | TELEMETRY |
| Manifest model and reader, signature line, policy, install plan | `ops/update/` | UPDATE |
| Requirements table, `check_system` | `ops/sysreq/` | SYSREQ |
| Endpoint policy, upload scheduler (ports only) | `ops/net/` | NET |
| `project new`, project writer, wizard model | `ops/project/` | PROJECT |
| Template model, reader, registry, instantiation | `ops/templates/` | PROJECT |
| Tutorial model, reader, step checks | `ops/tutorial/` | TUTORIAL |
| Help metadata tables, formatter, search index | `ops/help/` | HELP |
| `crashreport`, `telemetry`, `update`, `project` commands; CLI entry points | `ops/cmd/` | each workstream its own command |
| Ed25519 and SHA-256 service | `src/platform_crypto/`, `hefesto/platform/signature.hpp` | CRYPTO (Q-TAPEOUT-154) |
| Signal handler, module table, system probes, bundle swap helper | `src/platform_ops/` | CRASH, SYSREQ, UPDATE |
| POST client | `src/platform_net/src/http_poster.cpp`, `include/hefesto/platform_net/http_poster.hpp` (new files) | NET |
| Desktop screens | `src/shell/desktop/src/ops_*.cpp`, `onboarding_*.cpp` | SHELL |
| Packaging | `packaging/`, `.github/workflows/package.yml`, `tools/ops/` | PACKAGING |

| Workstream (tasks.md section) | Requirements | Owns (may edit) |
|---|---|---|
| DECIDE | — | this change's rows of `docs/decisions/open-questions/TAPEOUT.md` (Q-TAPEOUT-125..155), the ADDED requirements in the three specs |
| SCAFFOLD | — | the module skeletons above; the shared lines listed below |
| CRYPTO | — (D-13 rows of `hefesto-licensing`) | `src/platform_crypto/`, `hefesto/platform/signature.hpp`, `tests/unit/platform/crypto/`, the libsodium entry in `cmake/Dependencies.cmake` |
| CONSENT | "Operations settings and consent" | `ops/consent/` |
| CRASH | "Opt-in crash reporting", "Crash report storage and preview" | `ops/crash/`, `src/platform_ops/crash/`, `tests/unit/ops/crash/` |
| TELEMETRY | "Opt-in usage telemetry", "Telemetry record format and queue" | `ops/telemetry/` |
| NET | "Operations endpoints and offline operation" | `ops/net/`, the `HttpPoster` files, `tools/ops/fake_ops_server.py` |
| UPDATE | "Desktop update channels", "Update manifest and verification" | `ops/update/`, `src/platform_ops/update/`, `assets/ops/release-keys.json`, `tests/data/ops/keys/`, `tools/ops/sign_manifest.py` |
| SYSREQ | "Minimum system requirements" | `ops/sysreq/`, `src/platform_ops/sysreq/`, `assets/ops/system-requirements.json`, `tools/ops/render_requirements.py`, `docs/user/system-requirements.md` |
| PROJECT | "New-project wizard", "New-project command and atomic creation", "Template format and limits", "Templates and example designs" (templates) | `ops/project/`, `ops/templates/`, `assets/templates/` |
| EXAMPLES | "Templates and example designs" (examples) | `assets/examples/` |
| TUTORIAL | "Interactive tutorials", "Tutorial format" | `ops/tutorial/`, `assets/tutorials/` |
| HELP | "Command help", "Command help in magic-compat mode" | `ops/help/` (and `assets/help/` if data) |
| DESIGN | the screens of D16 (boards) | `docs/design/mockups/Operations.dc.html`, `Onboarding.dc.html`, `docs/design/m13-operations-ui-conformance.md`, this change's rows of `docs/design/mockups/README.md` and `canvas.json` |
| SHELL | the desktop parts of every requirement above | `src/shell/desktop/src/ops_*.cpp`, `onboarding_*.cpp`, `tests/unit/shell/ops_*`, `onboarding_*` |
| PACKAGING | "Packaging per platform", "Release packaging pipeline" | `packaging/`, `.github/workflows/package.yml`, `docs/contributing/releasing.md`; the packaging-only entries (OpenSSL static, MoltenVK, Vulkan-Loader) in `cmake/Dependencies.cmake` behind `HEFESTO_PACKAGING=ON` |
| GOLDEN | OPS cases | `tests/golden/OPS/`, `tools/golden/authoring/ops_cases.py`, the OPS manifest entry in `golden-capture.yml` |
| FUZZ | input limits | `tests/fuzz/fuzz_ops_*.cpp`, corpora, their lines in `tests/fuzz/CMakeLists.txt` |
| PERF | D21 | `bench/ops/`, the `ops-bench` job of `perf.yml`, the ADDED performance requirement |
| INTEGRATION | exit | `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md`, `THIRD_PARTY_NOTICES.md`, user guide pages |

**Parallel efforts and shared files.** Running at the same time on this Mac: M9 round 10 (`lvs/`, `sim/`, `src/simd/` internals), M11 MCP round 2 (`mcp/`, `src/cli/mcp_stdio.cpp`), M10 digital flow round 2 (`digital/`), M13 tapeout round 2 (`src/core/**/tapeout/**`), and the M13 plugins plan (`src/core/**/plugin/**`). This change edits none of their areas. Every edit to a shared file is additive (new lines, rows, words or jobs; no reordering or reformatting) and lands in its own commit; the second change to merge rebases and keeps both sides.

| Shared item | Other edits | This change's edit |
|---|---|---|
| `src/core/CMakeLists.txt` `HEFESTO_CORE_AREAS`, `tests/unit/CMakeLists.txt` area loop | plugins (`plugin`) | the word `ops` |
| `diag/codes.cpp`, `diag/area_codes.hpp` | plugins | the `ops` row and declaration |
| root `CMakeLists.txt` | plugins (possibly `platform_crypto`) | `add_subdirectory(src/platform_ops)`; `src/platform_crypto` only if not yet added (Q-TAPEOUT-154) |
| `cmake/Dependencies.cmake` | plugins (libsodium) | libsodium if absent; packaging-only entries in their own `if(HEFESTO_PACKAGING)` block |
| `cmd/all_commands.cpp` | tapeout round 2, plugins | `project`, `crashreport`, `telemetry`, `update` registration lines |
| `cmd/registry.hpp` | none expected | one optional field `const ops::help::CommandHelp* help_meta = nullptr;` on `CommandSpec` (forward-declared type) |
| `ui/session_commands.cpp` | none expected | the `-full` branch of `help` (R3) |
| `src/cli/options.cpp`, `src/cli/app.cpp` | tapeout round 2, MCP round 2 | `--new-project`, `--template`, `--pdk`, `--crash-reports`, `--telemetry`, `--check-system`, `--check-updates`, `--help <command>`; crash handler install |
| `src/simd/main.cpp` | M9 round 10 | one call that installs the crash handler (R2) |
| `src/shell/desktop/` `main.cpp`, `menu_bar_model.cpp`, `CMakeLists.txt` | tapeout round 2 (Tapeout menu), digital round 2 | handler install and first-launch hook; File > New Project…, Help > Command Reference, Tutorials, Check for Updates…; Settings panes; source lines |
| `golden-capture.yml`, `perf.yml`, `tools/golden/pins.toml` | every M13 change, M9, M10 | the OPS manifest entry; `ops-bench`; the KLayout deck pins if not present |
| `docs/decisions/open-questions/TAPEOUT.md` | tapeout round 2 | only Q-TAPEOUT-125..155 and later rows of this change |
| `tapeout/shuttle/profile/profile.hpp` | owned by `m13-tapeout-shuttle` | read only (shuttle templates) |
| `pdk/catalog.hpp`, `pdk/manager.hpp` | none | read only (wizard PDK step) |
| `THIRD_PARTY_NOTICES.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md` | all | one row or line each |
| macOS entitlements | plugins (Q-PLUGIN-3) | `packaging/macos/entitlements/hefesto.plist` is this change's; the plugin change asks INTEGRATION to add its entitlement when Q-PLUGIN-3 is resolved |

### D4. Ports and interfaces

**Crypto** (`hefesto/platform/signature.hpp`, Q-TAPEOUT-154):
- `bool verify_ed25519(std::span<const std::uint8_t, 32> public_key, std::span<const std::uint8_t> message, std::span<const std::uint8_t, 64> signature) noexcept;`
- `std::array<std::uint8_t, 32> sha256(std::span<const std::uint8_t>) noexcept;` and `class Sha256Stream { update(); finish(); }`.
- Implemented by CryptoKit (`src/platform_crypto/src/cryptokit_bridge.swift` with `@_cdecl` exports, CMake Swift language on Apple) and libsodium (`crypto_sign_verify_detached`, `crypto_hash_sha256`) on Linux. The core links only the header; test builds of the core link a portable reference implementation only in `tests/` (never shipped) for property tests that need signing.

**Operations ports** (`hefesto/ops/ports.hpp`):
- `CrashSink` (platform): `install(const CrashConfig&)`, `set_gpu(std::string_view device, std::string_view driver)`, `note_code(diag::CodeId, diag::Severity) noexcept` (lock-free ring).
- `Uploader`: `post(const Endpoint&, std::string_view content_type, std::span<const std::byte>, const CancelToken&) -> diag::Outcome<int /*status*/>`.
- `Downloader`: the existing `platform_net` fetcher with a byte cap (`max_bytes` = signed size).
- `SystemProbe`: `os_name()`, `os_version()`, `arch()`, `glibc_version()`, `physical_memory()`, `vulkan_api_version()` (optional; the desktop fills it).
- `BundleInstaller` (platform, macOS and AppImage): `stage(path, InstallPlan)`, `verify_code_signature(path, team_id)`, `schedule_swap_on_quit()`.
- Each port has a scripted test double in `tests/unit/ops/support/`.

**Core APIs** (area contracts at the end of this file): `ops::consent::resolve(const app::SettingsStack&) -> Consent`; `ops::crash::build_report(const RawRecord&, const BuildInfo&) -> diag::Outcome<std::string>`; `ops::crash::Store`; `ops::telemetry::Collector`, `Queue`; `ops::update::verify_and_read(std::span<const std::byte> manifest, std::string_view sig_line, const KeyRing&) -> diag::Outcome<Manifest>`, `ops::update::evaluate(const Manifest&, const InstalledState&) -> Offer`; `ops::sysreq::check_system(const SystemProbe&, const Table&) -> SystemReport`; `ops::templates::Registry`, `instantiate(...)`; `ops::project::create(const NewProjectRequest&) -> diag::Outcome<ProjectCreated>`; `ops::tutorial::Runner`; `ops::help::lookup(std::string_view) -> const CommandHelp*`, `format(const CommandHelp&) -> std::string`.

### D5. Consent and settings (CONSENT)

- Keys and defaults of Q-TAPEOUT-126, registered in the settings schema with `layers = {site_restrict, user}`. `resolve()` returns the effective value and the reason (`default`, `user`, `administrator`).
- First-launch state: `<app state>/ops/first-launch.json` (`{"answered": bool, "version": 1}`); until answered or closed, `Consent::network_allowed()` is false for every operation, including update checks (Q-TAPEOUT-127).
- The preview model renders what would be sent for each category (an example crash report from a synthetic record, the current telemetry queue, the update request URL and headers) so the Settings pane and the first-launch sheet show real bytes, not a description.

### D6. Crash capture and reports (CRASH)

- Raw record (`ops/crash/raw_record.hpp`): a fixed 16 KiB POD with magic, version, process kind, signal, code, fault address, up to 128 return addresses, up to 64 module entries `{base, size, name index}`, 32 code entries, uptime and peak RSS. Written with one `write()` to a file descriptor opened at startup in `CrashReports/pending/` (name `<uuid>.raw`, the uuid generated at startup; the file is unlinked on clean exit).
- Handler (`src/platform_ops/crash/`): alternate signal stack (64 KiB), `sigaction` with `SA_SIGINFO | SA_ONSTACK | SA_RESETHAND` for the six signals, a `std::set_terminate` hook that raises SIGABRT; previous handlers are saved and called; reentrancy guard; no allocation, locks, `printf` or `dladdr` inside the handler. macOS uses the same POSIX path (Mach exception ports are not needed for these signals in-process). `hefesto-simd` installs it too; the desktop already contains simd crashes, and the report says `hefesto-simd` (Q-TAPEOUT-129).
- Builder (next launch): validates size and magic (else discards, Q-TAPEOUT-153), symbolizes Hefesto frames, writes `<uuid>.json` (≤ 256 KiB), deletes the raw file.
- Store: list, show, delete, delete all, cap 20 (Q-TAPEOUT-130); `sent.log` of ids with dates, pruned at 90 days.
- Commands: `crashreport list|show <id>|send <id>|delete <id>|delete all` and `hefesto-cli --crash-reports …` (Q-TAPEOUT-131). `send` returns `OPS-NET` codes when the endpoint is empty or consent is missing.
- Tests: the handler is exercised in a forked child that dereferences null, aborts and throws; the parent checks the raw file and the built report; the no-design-data test (D2).

### D7. Crypto service (CRYPTO)

- Q-TAPEOUT-154. Before creating the module, fetch origin/main and the plugin change's branch: if `src/platform_crypto/` exists, reuse it; else create it and merge it to main early in R1 (gate G2) so the plugin change can reuse it.
- libsodium pinned (exact release, SHA-256 of the tarball) in `cmake/Dependencies.cmake`, built static with only the needed primitives; ISC notice.
- Tests: RFC 8032 section 7.1 vectors (1, 2, 3, 1024 and the SHA(abc) case), a flipped bit in each of key, message and signature, and cross-platform equality of digests on the three CI platforms.
- Test key: `tests/data/ops/keys/test-ed25519.{pub,key}` with a README that says TEST ONLY; `HEFESTO_OPS_TEST_KEYS=ON` (default ON for test presets, never in `package.yml`) embeds the public test key into the key ring; a `package.yml` step asserts the built binary does not contain the test public key bytes.

### D8. Telemetry (TELEMETRY)

- `Collector` holds atomic counters per command id and dialog id and fixed histograms per performance metric id; the dispatcher hook calls `note_command(id)` (one relaxed atomic increment) only when telemetry is on.
- At the UTC day boundary, or at quit, the day's counters become one record (Q-TAPEOUT-133) appended to `<app state>/ops/telemetry/queue.jsonl` (cap 64 records and 1 MiB; oldest dropped).
- Viewer, disable and delete per Q-TAPEOUT-134; `telemetry show|delete|status` and `hefesto-cli --telemetry …`.
- Sending: once a day, all queued records in one POST; on 2xx the queue is cleared; on failure kept with exponential back-off (max 7 days).

### D9. Updates (UPDATE)

- Manifest (`hefesto-update/1`) and signature line of Q-TAPEOUT-136; key ring of Q-TAPEOUT-137; policy of Q-TAPEOUT-138.
- `verify_and_read`: size cap, signature line parse (`<key_id> <base64>`, ≤ 512 bytes), key lookup, Ed25519 over the raw bytes, then JSON parse with depth and count limits, then schema checks (https URLs, SemVer, platform and kind enums, sizes > 0, 64-hex SHA-256).
- `evaluate`: platform and arch match, `minimum_os` met, version newer, `published` not older than `<app state>/ops/update-state.json`'s last accepted time; returns `Offer{version, notes_url, artifact}` or a reason.
- Install plan (R2, Q-TAPEOUT-139): macOS `.zip` staged and code-signature checked, swapped by `hefesto-updater` at quit; AppImage downloaded next to `$APPIMAGE`, verified, renamed on confirmation; `.deb` notice only. A tampered artifact (size or digest) is deleted and `OPS-UPDATE` error shown ("Tampered update" scenario).
- A project's PDK pin and its `magic-compat`/`netgen-compat` settings are never read or written by the updater (spec "Desktop update channels"); a unit test opens a project before and after an install plan and compares the file bytes.

### D10. System requirements (SYSREQ)

- Q-TAPEOUT-146. `assets/ops/system-requirements.json` holds the spec's table (Linux glibc 2.31, x86_64/aarch64, Vulkan 1.2, 8/16 GB; macOS 14, arm64, Metal through MoltenVK, 8/16 GB; iPadOS rows kept for M14).
- `check_system` returns per item `{item, required, recommended, found, status}`; the desktop calls it before creating the main window (Vulkan probed through the renderer's instance creation in a separate function that cannot crash the app); on a missing minimum it shows the message and offers Quit, never crashes; the headless CLI continues (scenario "No Vulkan driver").
- `tools/ops/render_requirements.py` writes `docs/user/system-requirements.md`; its `--check` runs in `ci.yml`'s lint job (one appended step) or in `package.yml`.

### D11. Network endpoints and the fake server (NET)

- Q-TAPEOUT-135. Endpoint settings and compiled defaults; empty means "do not send". The endpoint policy rejects non-https URLs, URLs over 2 048 bytes, userinfo in URLs, and in test builds any host that is not `127.0.0.1`, `::1` or `localhost` (refused before a socket is opened).
- `tools/ops/fake_ops_server.py` (stdlib only): binds 127.0.0.1 on a random port, serves `channels/*.json(.sig)` and artifacts from a folder, records every POST body to a folder, and can return delays, truncated bodies, oversized bodies and 5xx. Tests start it through a CTest fixture.
- The user provides production endpoints and the feed host (personal item); until then release builds can be produced with empty endpoints, which send nothing.

### D12. New project and templates (PROJECT)

- `project new` (Q-TAPEOUT-147): validates name and folder, resolves the template and the PDK version (`pdk::Manager` installed versions; a missing PDK returns `OPS-PROJECT` "PDK not installed" with the install command, and the wizard offers Install, which runs the PDK manager job), instantiates into `<parent>/.<name>.hefesto-new-<random>/`, writes `hefesto.project` through `app/project_file`, then renames into place. Output is deterministic (no timestamps beyond those the `.mag` writer already fixes from the project).
- Template reader with the limits of Q-TAPEOUT-148 (size checked before parsing; SAX depth limit), path rules checked on every `dest` after placeholder expansion, symbolic links refused with `lstat` on the source tree and the target path.
- Built-in set (Q-TAPEOUT-149), under `assets/templates/<pdk>/<id>/`:

| PDK | empty-layout | analog-block | std-cell | shuttle |
|---|---|---|---|---|
| sky130A | R1 | R1 | R2 (`sky130_fd_sc_hd` row 2.72 µm) | R2: `tinytapeout-sky130`, `chipfoundry-caravel` |
| gf180mcuD | R1 | R1 | R2 (`gf180mcu_fd_sc_mcu7t5v0` row 3.92 µm) | R2: `tinytapeout-gf180`, `wafer-space` |
| ihp-sg13g2 | R1 | R1 | R2 (`sg13g2_stdcell` row 3.78 µm) | R2: `tinytapeout-ihp`, `ihp-openmpw` |

  The row heights are read from each library's LEF `SITE` at the PDK pin when the template is authored and recorded in `template.json`; the numbers above are checked against them in task 10.5. Shuttle templates take their file list from the built-in profile's `package` entries (read-only), and their `info.yaml` from the profile's template data.
- Wizard view model (`onboarding_wizard_model.cpp`): steps, validation per step, Next disabled with an inline error, Review shows the file list and the `project new` line; every action issues commands.

### D13. Example designs (EXAMPLES)

- Q-TAPEOUT-150: inverter, current mirror, 5T OTA per PDK; each with `<design>.sch`, `<design>.sym`, `<design>.mag` (and subcells), `tb_<design>.sch`, and a `README.md` (what it shows, expected simulation result).
- Layouts are drawn with the PDK's device PCells through Hefesto, then checked: Hefesto DRC 0 and Hefesto LVS unique match in `ci.yml` (a ctest per example); Magic DRC (`drc(full)`), netgen LVS with the PDK setup file, and the KLayout deck for gf180mcuD and ihp-sg13g2 captured in CI as OPS-EX cases.
- When a PDK pin changes (`tools/golden/pins.toml` or `pdk/catalog.cpp`), the OPS-EX cases are re-captured in the same pull request.

### D14. Tutorials (TUTORIAL)

- Q-TAPEOUT-151. Engine: `Runner` loads a tutorial, exposes the current step, and after each dispatched command evaluates the step's check on `editor::EditorState`; a failure returns a structured difference (`expected`, `actual`, `hint`) that the panel renders.
- Check set and their difference messages; `paint_rect` compares the bounding box of the named layer's paint in the edit cell with tolerance in internal units; `drc_count` and `lvs_result` read the latest results of those engines.
- Series (eleven): basics, selection and cells, hierarchy, DRC, extraction, routing (scmos, from Magic's `tut1`–`tut11` and `doc/tutcells`, adapted, notice in `THIRD_PARTY_NOTICES.md`); schematics and simulation, LVS, 3D, tapeout, AI agent (sky130A; the agent tutorial uses the offline provider and skips when none is configured).
- Each tutorial ships a reference solution script; the tutorial test runs it through the dispatcher and checks every step passes, and a "wrong" script per tutorial checks that the right step fails with the expected message (scenario "Step verification").

### D15. Command help (HELP)

- Q-TAPEOUT-152. `CommandHelp { synopsis forms; options {name, value, default, text}; examples; related; since }` in `ops/help/`, data as C++ tables generated from `assets/help/*.toml` at build time (one file per area, so each area's owners can later add entries without touching ops code).
- Attachment: `Registry::add` looks the name up in `ops::help::lookup` and stores the pointer in `CommandSpec::help_meta`. The dispatcher's usage error prints `help_meta` synopsis when present (in `magic-compat` OFF only; ON keeps Magic's texts).
- `help -full <command>` (both modes), `help <exact name>` with `magic-compat` OFF, `hefesto-cli --help <command>`, completion hints, and the help browser (search over names, synopses and option names; ≤ 50 ms).
- Coverage test `tests/unit/ops/help/coverage_test.cpp`: every registered command (every client table) has an entry; every entry names a registered command; every example runs without a usage error in a scratch session.

### D16. Desktop screens and boards (DESIGN, SHELL)

Boards are drawn with the forge components (`hefesto-design-system`) in light and dark themes before the screens are built, and signed off by delegation (gate G1):

| Board | Screens and states | Round |
|---|---|---|
| `Operations.dc.html` | first-launch "Privacy and updates" sheet; Settings > Privacy (crash reports ask/always/never, telemetry on/off with "View pending data" and "Delete queued data", administrator-locked state, crash report list with Show and Delete); the preview sheet showing exact bytes; next-launch "Hefesto quit unexpectedly" dialog; Settings > Updates (channel, check on/off, last check, Check Now); update available, downloading, ready to restart, tampered-update error; system-requirement message (one and several missing items) | R1 draw; R1 SHELL builds the sheet and the Privacy pane; R2 the rest |
| `Onboarding.dc.html` | New Project wizard (Template cards per PDK, PDK step with Install, Location with errors, Settings, Review with the command line, creating, failure); Welcome window entries (New Project…, Open Example…, Tutorials); help browser (search, command page, related links); tutorial panel (step text, hint, failed-check explanation, completed) | R1 draw; R1 SHELL builds the wizard; R3 help browser and tutorial panel |

View models are core-free shell code tested headless; every action issues a command echoed in the console. Conformance table: `docs/design/m13-operations-ui-conformance.md`.

### D17. Packaging (PACKAGING)

`packaging/` layout:
- `packaging/common/stage.py`: copies built executables, assets (bundled technologies `minimum`, `scmos`, `gdsquery`; display styles; fonts; templates; examples; tutorials; help) and licences into a staging tree from `packaging/common/manifest.toml`; no `install()` rules are added to other targets' CMake files.
- `packaging/linux/`: `Containerfile.el8` (AlmaLinux 8 by digest, `gcc-toolset-13`, CMake, Ninja, Vulkan headers, X11/Wayland development packages, static OpenSSL 3.0 build), `AppRun` (glibc check, then exec), `hefesto.desktop`, icons, `appimage.sh` (linuxdeploy and appimagetool at pinned releases, zsync update information), `deb/` (`control.in`, `make_deb.sh` with `dpkg-deb`), `smoke.sh`.
- `packaging/macos/`: `Info.plist.in`, `entitlements/hefesto.plist`, `make_app.sh` (bundle layout of Q-TAPEOUT-143, `install_name_tool` to `@rpath`/`@executable_path/../Frameworks`), `sign_and_notarize.sh` (runs only with every secret), `fetch_moltenvk.sh` (pinned release tarball and SHA-256).
- `.github/workflows/package.yml` jobs: `linux-x86_64`, `linux-aarch64` (container build, AppImage, `.deb`), `linux-smoke` (matrix of distributions running `smoke.sh` on both artifacts), `macos-arm64` (`ci-macos-desktop` release build, `make_app.sh`, optional signing, `.zip` with `ditto -c -k --keepParent`, launch test `Hefesto.app/Contents/MacOS/hefesto-cli --version` and the desktop's Vulkan probe through the bundled MoltenVK), `publish` (manual, environment `release`, R3).
- Triggers and publishing per Q-TAPEOUT-145; secrets per Q-TAPEOUT-144; the artifact names carry `-unsigned` whenever signing did not run.

### D18. Resource caps

| Resource | Cap | Behaviour at the cap | Row |
|---|---|---|---|
| Crash raw record | exactly 16 KiB, magic and version | discarded with `OPS-CRASH` warning | Q-TAPEOUT-153 |
| Crash JSON | 256 KiB | not written; raw kept for one more launch | Q-TAPEOUT-153 |
| Pending reports | 20 | oldest deleted | Q-TAPEOUT-130 |
| Telemetry queue | 1 MiB, 64 records | oldest dropped | Q-TAPEOUT-133, -153 |
| Update manifest | 64 KiB, depth 8, 32 artifacts | refused, no offer | Q-TAPEOUT-153 |
| Signature line | 512 bytes | refused | Q-TAPEOUT-153 |
| Artifact body | the signed `size` | download aborted, file deleted | Q-TAPEOUT-153 |
| Requirements table | 64 KiB | built-in table used, error logged | Q-TAPEOUT-153 |
| Endpoint URL | 2 048 bytes, https | setting refused | Q-TAPEOUT-135, -153 |
| `sent.log` | 1 MiB | pruned to 90 days, then truncated | Q-TAPEOUT-153 |
| `template.json` | 64 KiB, depth 16 | template refused | Q-TAPEOUT-148 |
| Template files | 256 files, 16 MiB, path rules, no symbolic links | template refused | Q-TAPEOUT-148 |
| Tutorial file | 256 KiB, depth 16, 200 steps | tutorial refused | Q-TAPEOUT-151 |
| Help tables | checked at build time | build fails | — |
| Project name and folder | name pattern; folder absent or empty | command fails, nothing written | Q-TAPEOUT-147 |

### D19. Golden-case plan (GOLDEN)

Cases in `tests/golden/OPS/` (`CASES.md`), generated by `tools/golden/authoring/ops_cases.py`, captured only in CI by `golden-capture.yml`:

| ID | Input | Oracle (reference) | Captures | Round |
|---|---|---|---|---|
| OPS-TPL-01..06 | each R1 template instantiated by `project new` for the three PDKs | Magic 8.3.694 `load` of every `.mag` (no error) and `drc catchup; drc count` = 0; xschem 3.4.8RC netlist of every `.sch` (the M8 capture image) | Magic stdout, xschem netlists | R1 |
| OPS-TPL-07..09 | std-cell templates | Magic DRC count 0; Magic `lef write` of the template cell compared with the library's `SITE` height (hand) | DRC count, LEF | R2 |
| OPS-TPL-10..15 | shuttle templates | the program tools of `m13-tapeout-shuttle`'s capture stage (tt-support-tools loader on `info.yaml`; cf-precheck file-structure check; Open-Silicon-MPW tree), read only | verdicts | R2 |
| OPS-EX-01..09 | the nine examples | Magic DRC `drc(full)` count 0; netgen unique match with the PDK setup file; ngspice testbench `.op` values (informative) | DRC count, netgen summary, `.op` | R3 |
| OPS-EX-10..15 | gf180mcuD and ihp-sg13g2 examples | the PDK's KLayout DRC deck at the pin (P-18) | violation count 0 | R3 |
| OPS-HELP-01..03 | `help`, `help box`, `help wire` with `magic-compat` ON | Magic 8.3.694 (existing UI help cases are reused if they cover them) | stdout | R3 |
| OPS-HELP-04..06 | `help -full box`, `help -full paint`, `hefesto-cli --help box` | hand-derived from the metadata | stdout | R3 |
| OPS-TUT-01..06 | the reference solution script of each scmos tutorial | Magic 8.3.694 runs the same script on scmos; the final cells are compared with Hefesto's after `.mag` canonicalization | `.mag` | R3 |
| OPS-TUT-07..11 | sky130A tutorials | hand-derived final states | `.mag`, step trace | R3 |

Update, crash, telemetry and consent behaviour has no external reference; it is covered by unit tests with hand-derived oracles and the RFC 8032 vectors. Packaging is covered by the smoke jobs, not golden cases.

### D20. Fuzz targets and determinism

- Fuzz targets: `fuzz_ops_manifest` (manifest bytes plus signature line, verification with the test key ring), `fuzz_ops_signature_line`, `fuzz_ops_template` (`template.json` and paths), `fuzz_ops_crash_raw` (raw record bytes into the builder) in R1; `fuzz_ops_telemetry_queue`, `fuzz_ops_sysreq_table`, `fuzz_ops_crash_json` in R2; `fuzz_ops_tutorial` in R3. Each runs 10 minutes in the nightly job with no crash, leak or timeout. Seeds: the test manifests, every built-in template, a recorded raw record.
- Determinism: `project new` output is byte-identical across the three CI platforms (unit test compares a digest list); reports and records use injected clocks and random sources in tests.

### D21. Performance (PERF)

`hefesto-performance` gains "Operations and onboarding throughput" (ADDED in R3, append-only), measured by `bench/ops/` in an `ops-bench` job of `perf.yml`:

| Workload | Target |
|---|---|
| Crash handler install at startup | ≤ 1 ms |
| Report build from a raw record (symbolization included) | ≤ 100 ms |
| Telemetry overhead on the command-dispatch benchmark | ≤ 0.5 % (callgrind) with telemetry on; 0 with it off |
| Manifest verification and evaluation | ≤ 5 ms |
| Artifact SHA-256 | ≥ 300 MB/s on the M3 Pro |
| `project new` analog-block (PDK installed) | ≤ 500 ms |
| Template registry load (all built-in templates) | ≤ 20 ms |
| `check_system` without the Vulkan probe | ≤ 50 ms |
| Tutorial step check | ≤ 16 ms |
| Help lookup / browser search | ≤ 1 ms / ≤ 50 ms |
| AppImage cold start to first window, relative to the unpacked binary | ≤ 1.25× |
| Wizard step change (view model) | ≤ 100 ms |

Gates follow M7's rule: the recorded baseline + 2 % once recorded; the targets above until then. The M1 Mac numbers are recorded, not gated.

### D22. Exit table

| Criterion | Evidence |
|---|---|
| Requirement coverage | `check_requirement_coverage.py` for both capabilities: every desktop requirement has `[cap:][req:]` tests; iPadOS requirements listed as M14 (Q-TAPEOUT-155); "Release packaging pipeline" covered by `package.yml` runs |
| No design data | the D2 tests green on the three CI platforms |
| Nothing leaves CI | the endpoint-policy tests; empty compiled endpoints asserted in every CI build; the fake server is the only receiver in tests |
| Updates | tampered manifest, tampered artifact, rollback and freeze tests; a real macOS swap and an AppImage swap exercised against the fake server in `package.yml` |
| Golden | OPS-TPL, OPS-EX, OPS-HELP and OPS-TUT replay on the three CI platforms, or carry an approved deviation |
| Examples clean | OPS-EX: Magic DRC 0, netgen unique match, KLayout 0 (gf180mcuD, ihp-sg13g2); Hefesto DRC/LVS agree |
| Fuzz | the eight D20 targets green in the nightly job |
| Input limits | one unit test per row of D18, both modes |
| Performance | D21 gates met with run ids |
| Packages | `package.yml` green: AppImage and `.deb` (x86_64, aarch64) pass the smoke matrix; the macOS `.app` launches; signed and notarized only if the user's secrets were present, otherwise recorded as unsigned |
| Desktop | view-model tests; the conformance table signed off |
| Notices | `THIRD_PARTY_NOTICES.md` rows for libsodium, OpenSSL (static), MoltenVK, Vulkan-Loader, linuxdeploy/appimagetool (tools, not shipped), Magic tutorial material; `check_third_party_notices.py` |
| Specs and decisions | `openspec validate --all --strict`; `check_milestone_readiness.py --milestone M13` lists no entry for the two capabilities |
| Documentation | roadmap M13 status line, `CHANGELOG.md`, `docs/user/{system-requirements,privacy,getting-started}.md`, `docs/contributing/releasing.md` |
| Not-implemented | no `OPS-NOTIMPL-001` path left |

## Decisions this design depends on

All approved 2026-12-06 under the user's standing rule of 2026-12-02 (follow the recommendation), in `docs/decisions/open-questions/TAPEOUT.md`:

| Row | Approved option |
|---|---|
| Q-TAPEOUT-125 | (a) area `ops`, `platform_ops`, `ops_*`/`onboarding_*` screens, `packaging/` |
| Q-TAPEOUT-126 | (a) four settings keys, user layer, site may only restrict, never synced |
| Q-TAPEOUT-127 | (a) first-launch sheet; no request before it is answered or closed |
| Q-TAPEOUT-128 | (a) `hefesto-crash/1` JSON, allow-listed fields, codes without messages |
| Q-TAPEOUT-129 | (a) in-process async-signal-safe handler, chained, report built at next launch |
| Q-TAPEOUT-130 | (a) app state folder, 20 pending, ids kept 90 days |
| Q-TAPEOUT-131 | (a) next-launch dialog with Show Report; CLI subcommands, no prompt |
| Q-TAPEOUT-132 | (a) allow-list by construction plus planted-secret tests |
| Q-TAPEOUT-133 | (a) daily aggregate records, `user-defined` bucket, no install id |
| Q-TAPEOUT-134 | (a) exact-bytes viewer; disable offers delete |
| Q-TAPEOUT-135 | (a) endpoint settings, empty defaults outside release, loopback-only test builds, fake server |
| Q-TAPEOUT-136 | (a) `hefesto-update/1` manifest with detached Ed25519 signature line |
| Q-TAPEOUT-137 | (a) embedded key ring, test key only in test builds, rotation through an update |
| Q-TAPEOUT-138 | (a) daily check, rollback and freeze refusal, no download before confirmation |
| Q-TAPEOUT-139 | (a) macOS staged swap with code-signature check; AppImage full download and swap; `.deb` notice |
| Q-TAPEOUT-140 | (a) AlmaLinux 8 container, gcc-toolset-13, host Vulkan, smoke matrix |
| Q-TAPEOUT-141 | (a) `.deb` from the same tree |
| Q-TAPEOUT-142 | (a) static OpenSSL 3.0 in packages, host trust store |
| Q-TAPEOUT-143 | (a) bundle layout with pinned MoltenVK and Vulkan-Loader |
| Q-TAPEOUT-144 | (a) signing only with the user's secrets, else unsigned artifacts |
| Q-TAPEOUT-145 | (a) PR, dispatch and tag triggers; manual user-approved publish |
| Q-TAPEOUT-146 | (a) one requirements table, core check, rendered page |
| Q-TAPEOUT-147 | (a) five-step wizard, `project new`, atomic creation |
| Q-TAPEOUT-148 | (a) `hefesto-template/1` with limits |
| Q-TAPEOUT-149 | (a) four kinds × three PDKs, shuttle templates per built-in profile |
| Q-TAPEOUT-150 | (a) nine examples gated by Magic, netgen and KLayout in CI |
| Q-TAPEOUT-151 | (a) `hefesto-tutorial/1`, checks on editor state, scmos and sky130A |
| Q-TAPEOUT-152 | (a) `CommandHelp` attached at registration; Magic `help` unchanged in compat ON; `help -full` |
| Q-TAPEOUT-153 | (a) the operations input limits |
| Q-TAPEOUT-154 | (a) shared `platform_crypto` module |
| Q-TAPEOUT-155 | (a) iPadOS parts deferred to M14 |
| P-16, P-22, P-18, D-8, D-12, D-13, Q-SIM-20 | product decisions, app state folder, arm64-only macOS, crypto and network components, simd entitlement |

## As-landed notes (round 1, core workstream)

Where the round-1 code differs from the plan above:
- **Command names and table.** `crashreport`, `telemetry`, `project` and the update command are registered in the exact-name `*script` table, so Magic's abbreviation lookup is unchanged. The update command is `updates check|status|channel`, not `update`: in Magic `update` abbreviates `updatedisplay`, which keeps that meaning in both `magic-compat` modes (proposed Q-TAPEOUT-241). The five commands are also global Tcl commands in both modes (proposed Q-TAPEOUT-240 recommends `magic::` only with `magic-compat` ON).
- **Handler install in hefesto-cli** is in `src/cli/main.cpp` (`platform_ops::install_process_services`), not `app.cpp`: `cli::run` runs in-process in the unit tests, which must not install a crash handler. The same call builds the reports of earlier crashes and installs the crypto service and the system probe.
- **Settings registration.** The settings stack has no schema and no site layer. The keys and their values live in `ops/consent/keys.hpp`. The site (administrator) layer is the file `/Library/Application Support/Hefesto/site.json` on macOS and `/etc/hefesto/site.json` elsewhere. A malformed site file restricts every setting (fail closed, OPS-CONSENT-004). The site layer may also force `ask` for crash reports and `stable` for the channel. Values set in the project, PDK or session layers are ignored with the Hefesto-only OPS-CONSENT-001. All of this is proposed Q-TAPEOUT-242. The consent changes `preferences set`, `preferences firstlaunch done` and `updates channel <name>` run only from origin `gui` or `cli`; other origins get OPS-CONSENT-006 (proposed Q-TAPEOUT-239).
- **Raw record.** It stores a portable `CrashKind` (the six signals and `uncaught-exception`) rather than the native signal number, so the core needs no signal header. It also stores this build's version, and the next launch symbolizes only records of the same build. The module table has 64 entries: the executable first, then Hefesto modules, then the others in load order.
- **Crypto as a port.** The core reaches `hefesto/platform/signature.hpp` through `ops::CryptoPort` function pointers, which `platform_ops` installs. Without a service, every manifest is refused with OPS-UPDATE-012.
- **State folder override.** `HEFESTO_STATE_DIR` replaces the D-8 folder, for tests and portable installs, in every build (proposed Q-TAPEOUT-243).

## Area contracts

### CONSENT: `hefesto/ops/consent/`
`struct Consent { CrashMode crash; bool telemetry; bool update_checks; Channel channel; bool first_launch_answered; Source source_of(Key) const; bool network_allowed(Operation) const; }`; `resolve(const app::SettingsStack&, const FirstLaunchState&) -> Consent`; `Preview build_preview(const Consent&, const PreviewInputs&)`.

### CRASH: `hefesto/ops/crash/`
`struct RawRecord` (POD, 16 KiB); `validate_raw(std::span<const std::byte>) -> diag::Outcome<RawRecord>`; `build_report(const RawRecord&, const BuildInfo&, const Symbolizer&) -> diag::Outcome<std::string>`; `class Store { list(); show(id); remove(id); remove_all(); mark_sent(id); prune(now); }`; platform: `platform_ops::install_crash_handler(const CrashConfig&)`, `note_code()`.

### TELEMETRY: `hefesto/ops/telemetry/`
`class Collector { note_command(CommandId); note_dialog(DialogId); note_metric(MetricId, double); Record roll(Day); }`; `class Queue { append(Record); records(); bytes(); clear(); }`; `to_json(const Record&) -> std::string`.

### UPDATE: `hefesto/ops/update/`
`struct Manifest`, `struct Artifact`, `class KeyRing`; `verify_and_read(std::span<const std::byte>, std::string_view sig_line, const KeyRing&, const Limits&) -> diag::Outcome<Manifest>`; `evaluate(const Manifest&, const InstalledState&) -> diag::Outcome<Offer>`; `verify_artifact(const Artifact&, std::span<const std::byte>) -> diag::Outcome<void>`; `plan_install(const Offer&, PackageKind) -> InstallPlan`.

### SYSREQ: `hefesto/ops/sysreq/`
`read_table(std::string_view json) -> diag::Outcome<Table>`; `check_system(const SystemProbe&, const Table&) -> SystemReport`; `format(const SystemReport&) -> std::string`.

### PROJECT and TEMPLATES: `hefesto/ops/project/`, `hefesto/ops/templates/`
`read_template(const platform::Path&, const TemplateLimits&) -> diag::Outcome<Template>`; `class Registry { builtin(); user(dir); list(pdk); find(id); }`; `struct NewProjectRequest { template_id; pdk; pdk_version; folder; units; magic_compat; agent_provider; }`; `create(const NewProjectRequest&, const Registry&, pdk::Manager&, platform::FileSystem&) -> diag::Outcome<ProjectCreated>`; `register_project_command(cmd::Registry&)`.

### TUTORIAL: `hefesto/ops/tutorial/`
`read_tutorial(std::string_view, const TutorialLimits&) -> diag::Outcome<Tutorial>`; `class Runner { start(const Tutorial&); current(); after_command(const editor::EditorState&) -> StepResult; }`; `struct StepResult { bool passed; std::optional<Difference> difference; }`.

### HELP: `hefesto/ops/help/`
`struct CommandHelp`; `lookup(std::string_view name) -> const CommandHelp*`; `format_full(const CommandHelp&) -> std::string`; `search(std::string_view query) -> std::vector<const CommandHelp*>`.

### Crypto: `hefesto/platform/signature.hpp`
`verify_ed25519(...)`, `sha256(...)`, `Sha256Stream` (D4).
