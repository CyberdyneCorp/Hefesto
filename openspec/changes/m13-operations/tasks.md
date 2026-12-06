# Tasks

How this plan runs:
- **Section 1 is done.** Every decision it cites was approved on 2026-12-06 under the user's standing rule of 2026-12-02. G0 passed at plan time.
- Rounds and gates follow design D1: R1, R2, R3 and R4 are named on each task. Each task names what it waits for (`after …`) and ends with how it is verified.
- Workstreams edit only what design D3 assigns them. Shared files get append-only edits in their own commits; anything else goes to INTEGRATION as an open item.
- Unit tests carry `[cap:<capability>][req:<exact requirement heading>]`. The last task of each workstream runs `scripts/check_requirement_coverage.py` for its requirements.
- Every function stays at cognitive complexity 15 or below in the core and 8–12 in shell view models, measured with the cognitive-complexity skill; irreducible functions are flagged in the pull request.
- Unimplemented paths return `OPS-NOTIMPL-001` until their workstream lands. No such path remains at exit.
- Golden expected outputs are captured only in CI (`golden-capture.yml`). No test or CI job sends data off the machine (design D11).
- Signing, notarization and manifest signing run only with the user's secrets; nothing is ever presented as signed without them (Q-TAPEOUT-144).

## 1. DECIDE: decisions and specs (R0; gate G0)

- [x] 1.1 Read both specs, P-16, P-22, P-18, D-8, D-12, D-13, Q-SIM-20, Q-PLUGIN-3, the roadmap M13 section and the code this builds on. Verify: proposal "What exists today". **Done 2026-12-06.**
- [x] 1.2 Add Q-TAPEOUT-125..155 with options and a recommendation, each approved under the standing rule with a `Resolution:` line; decision table `docs/decisions/m13-operations-decision-table.md`. Verify `check_milestone_readiness.py --milestone M13` lists no entry for the two capabilities. **Done 2026-12-06.**
- [x] 1.3 Amend the three specs (proposal "Modified Capabilities"), set `skip_specs: true`, regenerate `docs/specs-index.md`. Verify `openspec validate --all --strict`. **Done 2026-12-06.**

## 2. SCAFFOLD (R1; after G0)

- [ ] 2.1 Create the `ops` area (design D3): `ops` appended to `HEFESTO_CORE_AREAS` and to the unit-test area loop; `src/core/src/ops/sources.cmake` including each subdirectory `if(EXISTS)`; `ops/codes.cpp` assembling `<sub>/codes.inc`; the `ops` `CodeArea` row and `area_codes.hpp` declaration; `docs/diagnostics/codes/ops.md` with one section per sub-area; `OPS-NOTIMPL-001`. Verify the build on the three CI platforms and the codes documentation check.
- [ ] 2.2 Module skeletons and area-contract headers of design D3/D4 under `ops/` (`consent`, `crash`, `telemetry`, `update`, `sysreq`, `net`, `project`, `templates`, `tutorial`, `help`, `cmd`) and `hefesto/ops/ports.hpp` with scripted test doubles in `tests/unit/ops/support/`. Verify `scripts/check_core_includes.py` and an `[m13-ops-scaffold]` test that compiles every header alone.
- [ ] 2.3 `src/platform_ops/` module (CMake target `hefesto::platform_ops`, linked by `hefesto`, `hefesto-cli` and later `hefesto-simd`), added by one root `add_subdirectory` line. Verify it builds on Linux and macOS and is absent from the core's link line.
- [ ] 2.4 Register the settings keys of Q-TAPEOUT-126 and the endpoint keys of Q-TAPEOUT-135 in the settings schema with their layer rules; register the `project`, `crashreport`, `telemetry` and `update` commands (one line each in `cmd/all_commands.cpp`) answering `OPS-NOTIMPL-001`; parse `--new-project`, `--template`, `--pdk`, `--crash-reports`, `--telemetry`, `--check-system`, `--check-updates` in `src/cli/options.cpp` (append-only). Verify a CLI test that each flag exits 2 with the not-implemented code, and a settings test that a project file setting `privacy.telemetry` is ignored with a warning.
- [ ] 2.5 CMake options `HEFESTO_OPS_TEST` and `HEFESTO_OPS_TEST_KEYS` (ON in test presets, OFF in packaging), and cache variables `HEFESTO_OPS_CRASH_URL`, `HEFESTO_OPS_TELEMETRY_URL`, `HEFESTO_UPDATE_FEED_URL` (empty by default) compiled into `ops/net/endpoints.cpp`. Verify a test that every CI build has empty compiled endpoints.

## 3. CRYPTO: Ed25519 and SHA-256 service (R1; after 2.1; gate G2)

- [x] 3.1 Fetch origin/main and the plugin change's branch. If `src/platform_crypto/` exists, reuse it unchanged and skip to 3.4. Otherwise create `hefesto/platform/signature.hpp` (design D4) and `src/platform_crypto/`: the CryptoKit bridge (`cryptokit_bridge.swift` with `@_cdecl` exports, CMake Swift language on Apple) and libsodium on Linux. Verify the build on the three CI platforms and that the macOS binary links no libsodium (`otool -L`). **As landed (R1, branch m13-operations-round1-platform):** no `src/platform_crypto/` existed on main or on any remote branch (m13-plugins-round1-sdk checked), so it was created: `hefesto/platform/signature.hpp`, targets `hefesto::platform_crypto` and `hefesto::platform_crypto_headers` (header only, for the core); CryptoKit bridge `cryptokit_bridge.swift` on macOS (Swift enabled on Apple in the root CMakeLists, `CMAKE_Swift_LINKER_PREFERENCE_PROPAGATES 0` so executables keep the C++ linker), libsodium on Linux. `otool -L` of the macOS test binary: CryptoKit, Foundation, libswiftCore, no libsodium; minos 14.0. Crypto commits e823a156c..088eac55c.
- [x] 3.2 Pin libsodium (exact release and tarball SHA-256) in `cmake/Dependencies.cmake`, static, Linux only; `THIRD_PARTY_NOTICES.md` open item for INTEGRATION. Verify a configure from an empty dependency cache. **As landed:** libsodium 1.0.22 (release tarball SHA-256 `adbdd8f16149e81ac6078a03aca6fc03b592b89ef7b5ed83841c086191be3349`), fetched at configure time and built static by its configure script through ExternalProject (`hefesto::sodium`, Linux only). The `THIRD_PARTY_NOTICES.md` row is left to INTEGRATION; the lint job's notices check fails until it lands.
- [x] 3.3 Tests `tests/unit/platform/crypto/`: RFC 8032 section 7.1 vectors, a flipped bit in key, message and signature, streaming and one-shot SHA-256 equality, and the same digests on the three CI platforms. Merge to main early in R1 (G2) and tell the plugin change. Verify the tests on every CI leg. **As landed:** `tests/unit/platform/crypto/signature_test.cpp` (5 cases, 232 assertions; RFC 8032 7.1 vectors extracted from the RFC text and cross-checked with PyNaCl). Passes on macOS (CryptoKit) locally and against a local libsodium 1.0.22 build; ci.yml dispatch 47626057051 runs it on the Linux and macOS legs.
- [ ] 3.4 Test key pair `tests/data/ops/keys/test-ed25519.{pub,key}` with a TEST ONLY README; `tools/ops/sign_manifest.py` (signs a manifest with a key file given on the command line, prints the signature line); `assets/ops/release-keys.json` with no release key yet (the user provides it) and the key-ring loader that adds the test key only with `HEFESTO_OPS_TEST_KEYS=ON`. Verify a unit test that a manifest signed by the script verifies, and that a build with `HEFESTO_OPS_TEST_KEYS=OFF` refuses it.

## 4. CONSENT (R1; after 2.4)

- [ ] 4.1 `ops::consent::resolve` with sources (default, user, administrator), site-layer restriction only, first-launch state file, `network_allowed(Operation)` false until the sheet is answered or closed (Q-TAPEOUT-126, -127). Verify the scenarios "No request before the first-launch sheet", "Administrator restricts telemetry", "Site layer cannot enable sending" as unit tests.
- [ ] 4.2 Preview model: an example crash report from a synthetic raw record, the current telemetry queue (empty in R1), and the update request line and headers, each as the exact bytes. Verify a test that the preview of a synthetic record equals the builder's output for it.
- [ ] 4.3 Coverage run for "Operations settings and consent". Verify `check_requirement_coverage.py --capability hefesto-product-operations` lists the requirement as covered.

## 5. CRASH (R1: 5.1–5.6; R2: 5.7–5.8)

- [ ] 5.1 `RawRecord` POD (16 KiB, magic, version) and `validate_raw` with the size and magic checks (Q-TAPEOUT-153). Verify unit tests for each wrong size, magic and version.
- [ ] 5.2 Signal handler in `src/platform_ops/crash/` (design D6): alternate stack, six signals, terminate hook, previous handlers chained and re-raised, module table refreshed after `dlopen`, lock-free code ring fed by a `diag` sink adapter (`note_code`). Install it in `hefesto` and `hefesto-cli` (append-only lines in `src/shell/desktop/src/main.cpp` and `src/cli/app.cpp`). Verify forked-child tests (null dereference, `abort`, uncaught exception) on Linux and macOS: the raw file exists and validates, the child still dies with the original signal, and the cell crash backup of a modified cell is written.
- [ ] 5.3 `build_report` (`hefesto-crash/1`, schema `assets/ops/schemas/crash-report-1.json`): symbols only for Hefesto modules, basenames only, codes without messages (Q-TAPEOUT-128). Verify a schema-validation test and a test that a system frame carries no symbol.
- [ ] 5.4 `Store` (Q-TAPEOUT-130): pending list, cap 20, delete, delete all, `sent.log` with 90-day pruning and its 1 MiB cap. Verify scenario "Pending reports are capped" and the prune test with an injected clock.
- [ ] 5.5 `crashreport list|show|delete` and `hefesto-cli --crash-reports list|show|delete` (send answers `OPS-NOTIMPL-001` until 5.7). Verify CLI tests on a temporary state folder.
- [ ] 5.6 `tests/unit/ops/crash/no_design_data_test.cpp` (Q-TAPEOUT-132): a child process loads a design with `secret_adc`, `secret_net` and a project under `secret_dir`, runs commands that raise diagnostics naming them, then crashes; the raw record and the JSON contain none of those strings nor the user name. Verify on Linux and macOS (scenario "No design data in crash reports").
- [ ] 5.7 (R2, after 7.2) Next-launch flow: `ask` offers Show Report / Send Once / Always Send / Don't Send through a view model; `always` sends in the background; `never` keeps it; `crashreport send` and `--crash-reports send` post to the fake server. Verify scenario "Preview equals what is sent" against the fake server's recorded body, and "Report kept locally when sending is off".
- [ ] 5.8 (R2) Install the handler in `hefesto-simd` (one line in `src/simd/main.cpp`) and report a contained worker crash as a `hefesto-simd` report. Verify a test that kills a worker with SIGSEGV and finds the report; coverage run for "Opt-in crash reporting" and "Crash report storage and preview".

## 6. TELEMETRY (R2; after 7.1)

- [ ] 6.1 `Collector` with atomic counters per command id and dialog id and fixed histograms per `hefesto-performance` metric id; the dispatcher hook (a pointer set only when telemetry is on); user procedures, macros and aliases counted as `user-defined` (Q-TAPEOUT-133). Verify scenario "User procedures are not named" and the planted-secret test `tests/unit/ops/telemetry/no_design_data_test.cpp`.
- [ ] 6.2 Daily roll-over into one record, `Queue` with the 64-record and 1 MiB caps, `telemetry show|delete|status`, `hefesto-cli --telemetry`. Verify scenario "Inspect before sending" (the viewer shows the exact queued bytes) and "Disable and delete".
- [ ] 6.3 Daily sending through `Uploader` with back-off; nothing sent when the endpoint is empty. Verify scenario "Consent without an endpoint" and a fake-server test that one POST carries all queued records; coverage run for both telemetry requirements.

## 7. NET (R2: 7.1–7.3; after 2.5)

- [ ] 7.1 Endpoint policy (Q-TAPEOUT-135): https only, 2 048 bytes, no userinfo, loopback only in test builds (refused before a socket is opened). Verify scenario "Test build refuses a remote host" with a transport double that fails the test if `connect` is reached.
- [ ] 7.2 `HttpPoster` in `src/platform_net` (new files only; URLSession on macOS, libcurl on Linux, system trust store) and the `Uploader` adapter. Verify a fake-server round trip on both platforms.
- [ ] 7.3 `tools/ops/fake_ops_server.py` and its CTest fixture: random loopback port, static feed folder, recorded POST bodies, scripted delays, truncation, oversize bodies and 5xx. Verify the fixture's self-test and that the CI logs show only 127.0.0.1 connections for ops tests.

## 8. UPDATE (R1: 8.1–8.4; R2: 8.5–8.8)

- [ ] 8.1 `Manifest` model and `verify_and_read` (Q-TAPEOUT-136, -153): size cap before reading on, signature line parse, key lookup, Ed25519 over the raw bytes before any JSON parse, then depth- and count-limited parse and schema checks. Verify scenario "Manifest altered after signing" and one test per limit and schema rule.
- [ ] 8.2 `evaluate` with platform, architecture, `minimum_os`, version (SemVer 2.0 with `-beta.N`) and freshness against `update-state.json` (Q-TAPEOUT-138); channel switching from beta to stable. Verify scenario "Rollback refused", a freeze test (older `published`), and the beta-to-stable cases.
- [ ] 8.3 `verify_artifact` (size and SHA-256 equal the signed values) and `plan_install` per package kind (Q-TAPEOUT-139), without downloading or installing yet. Verify scenario "Tampered update" (digest mismatch discards the artifact and returns an `OPS-UPDATE` error) on bytes in memory.
- [ ] 8.4 `update check|status|channel` commands and `hefesto-cli --check-updates` reading a manifest from a local file or the fake server (R2), never downloading. Verify CLI tests on test-signed manifests in `tests/data/ops/manifests/`.
- [ ] 8.5 (R2, after 7.2) Daily and on-demand feed check through the fetcher with the 64 KiB cap, gated by `network_allowed`. Verify scenario "Oversized manifest" with the fake server.
- [ ] 8.6 (R2) Download after confirmation with the signed-size cap, then the macOS install (`src/platform_ops/update/`: staging, `SecStaticCodeCheckValidity` against the team requirement, `hefesto-updater` helper swapping at quit) and the AppImage install (download next to `$APPIMAGE`, verify, rename on confirmation); the `.deb` notice. Verify scenario "No download without confirmation" and the install plans against the fake server in unit tests; the real swaps run in `package.yml` (task 16.6).
- [ ] 8.7 (R2) A project's pinned PDK version and `magic-compat`/`netgen-compat` are never touched by any update path. Verify a test comparing the `hefesto.project` bytes before and after an install plan.
- [ ] 8.8 (R2) Coverage run for "Desktop update channels" and "Update manifest and verification".

## 9. SYSREQ (R2; after 2.3)

- [ ] 9.1 `assets/ops/system-requirements.json`, `read_table` (64 KiB cap) and `check_system` (Q-TAPEOUT-146). Verify unit tests with probe doubles for each item below minimum and below recommendation.
- [ ] 9.2 Probes in `src/platform_ops/sysreq/` (OS version, arch, `gnu_get_libc_version`, physical memory) and the desktop's Vulkan 1.2 probe before the main window, with the message model; the CLI warns and continues; `hefesto-cli --check-system`. Verify scenario "No Vulkan driver" on the lavapipe CI job with the ICD hidden (`VK_ICD_FILENAMES` set to an empty file): the desktop startup check, run headless in the test, reports the message, the CLI still runs a DRC.
- [ ] 9.3 `tools/ops/render_requirements.py` writing `docs/user/system-requirements.md`, with `--check` in CI. Verify the check fails when the table and the page differ; coverage run for "Minimum system requirements".

## 10. PROJECT: new project and templates (R1: 10.1–10.4; R2: 10.5–10.7)

- [ ] 10.1 Template model and `read_template` with the limits and path rules of Q-TAPEOUT-148 (size before parse, SAX depth, `lstat` on every source and target component). Verify scenario "Path traversal in a user template" and one test per limit, both `magic-compat` modes.
- [ ] 10.2 Template registry (built-in embedded list plus user folder; refused templates reported and not offered) and instantiation with `{name}`, `{pdk}`, `{pdk_version}` substitution. Verify unit tests on a temporary tree.
- [ ] 10.3 `project new` and `hefesto-cli --new-project` (Q-TAPEOUT-147): name and folder rules, PDK resolution through `pdk::Manager` (missing PDK returns the install command), atomic creation through a temporary sibling folder, `hefesto.project` written by `app/project_file`. Verify scenarios "Folder not empty" and "Same result from the wizard and the CLI", an interrupted creation (no partial folder), and byte-identical output on the three CI platforms.
- [ ] 10.4 Built-in empty-layout and analog-block templates for sky130A, gf180mcuD and ihp-sg13g2 (`assets/templates/`, Q-TAPEOUT-149): top cell; top schematic and symbol with PDK symbols; top layout cell with matching ports; testbench with the PDK corner include and an `.op`/`.tran` block. Verify unit tests that each instantiates, loads in Hefesto, netlists through `schematic netlist`, and is DRC-clean in Hefesto; golden replay of OPS-TPL-01..06 after G3.
- [ ] 10.5 (R2) Standard-cell templates: row height, rails, well and taps from each PDK library's LEF `SITE` at the pin (recorded in `template.json`). Verify the recorded heights against the library LEF in a unit test; OPS-TPL-07..09.
- [ ] 10.6 (R2) Shuttle templates, one per built-in shuttle profile of each PDK, file list from the profile's `package` entries read through `tapeout/shuttle/profile` (read only). Verify unit tests that every file the profile requires exists after instantiation; OPS-TPL-10..15.
- [ ] 10.7 (R2) Coverage run for "New-project wizard", "New-project command and atomic creation", "Template format and limits" and the template half of "Templates and example designs" (the iPad scenario "First project on iPad" listed as M14, Q-TAPEOUT-155).

## 11. EXAMPLES (R3; after 10.4)

- [ ] 11.1 Draw the inverter, current mirror and 5T OTA for sky130A, gf180mcuD and ihp-sg13g2 with the PDK device PCells (`assets/examples/<pdk>/<design>/`: schematic, symbol, layout, testbench, README). Verify Hefesto DRC 0 and Hefesto LVS unique match per example as ctests in `ci.yml`.
- [ ] 11.2 Golden OPS-EX-01..15 (Q-TAPEOUT-150): Magic `drc(full)` count, netgen summary with the PDK setup file, ngspice `.op` (informative), and the KLayout deck counts for gf180mcuD and ihp-sg13g2. Verify three identical capture runs and replay on the three CI platforms (scenario "Examples stay clean").
- [ ] 11.3 "Open Example…" (File menu and Welcome window) copying an example into a new project through `project new -template example:<pdk>/<design>`. Verify a CLI test and a view-model test.

## 12. TUTORIAL (R3; after 2.2)

- [ ] 12.1 Tutorial model, reader with the limits of Q-TAPEOUT-151, `Runner` and the check set with difference messages. Verify scenario "Step verification" (2 × 3 µm painted, 2 × 2 µm asked: explained, not advanced) and "Same check for typed and drawn input".
- [ ] 12.2 The six scmos tutorials adapted from Magic's series and `doc/tutcells`, with reference and wrong solution scripts; `THIRD_PARTY_NOTICES.md` open item for the Magic material. Verify each reference script passes every step; each wrong script fails the intended step; OPS-TUT-01..06 replay (Magic runs the same scripts).
- [ ] 12.3 The five sky130A tutorials (schematics and simulation, LVS, 3D, tapeout, AI agent with the offline provider, skipped when none is configured). Verify reference and wrong scripts; OPS-TUT-07..11.
- [ ] 12.4 Coverage run for "Interactive tutorials" and "Tutorial format".

## 13. HELP (R2: 13.1–13.2; R3: 13.3–13.5)

- [ ] 13.1 (R2) `CommandHelp` model, `assets/help/*.toml` compiled to tables at build time, `lookup`, `format_full`, `search`; the optional `CommandSpec::help_meta` field (append-only) filled at registration. Verify unit tests and that the build fails on a malformed table.
- [ ] 13.2 (R2) Entries for every registered command (all client tables) and the coverage test (Q-TAPEOUT-152): missing entry, unknown name and a failing example each fail it. Verify the test passes on main and fails on each injected fault.
- [ ] 13.3 (R3) `help -full <command>` (both modes) and `help <exact name>` with `magic-compat` OFF (append-only branch in `ui/session_commands.cpp`); usage errors and completion hints read `help_meta` with `magic-compat` OFF. Verify scenarios "Magic help unchanged", "Structured help in both modes" and "Help matches behavior" (an option added to `box`'s entry appears in `help -full box` and the browser).
- [ ] 13.4 (R3) `hefesto-cli --help <command>`. Verify it prints the same text as `help -full`; OPS-HELP-01..06.
- [ ] 13.5 (R3) Coverage run for "Command help" and "Command help in magic-compat mode".

## 14. DESIGN: boards (R1; gate G1)

- [ ] 14.1 Draw `docs/design/mockups/Operations.dc.html` with the forge components, both themes, every state of design D16. Verify both themes render in WebKit with every state drawn; add the rows to `docs/design/mockups/README.md` and `canvas.json`.
- [ ] 14.2 Draw `docs/design/mockups/Onboarding.dc.html` (wizard, Welcome entries, help browser, tutorial panel). Verify as 14.1.
- [ ] 14.3 Conformance table `docs/design/m13-operations-ui-conformance.md`; delegated sign-off of both boards recorded there (the user's delegated rule), before SHELL starts each screen.

## 15. SHELL: desktop screens (R1: 15.1–15.3; R2: 15.4–15.6; R3: 15.7–15.8)

- [ ] 15.1 First-launch "Privacy and updates" sheet (view model and view, `ops_first_launch_*.cpp`), shown before any network operation. Verify view-model tests and a headless desktop test that no request is made while the sheet is open.
- [ ] 15.2 Settings > Privacy & Updates panes with the preview sheet (exact bytes), administrator-locked state and the crash report list (`ops_settings_*.cpp`). Verify view-model tests against the CONSENT and CRASH models.
- [ ] 15.3 New Project wizard (`onboarding_wizard_*.cpp`), File > New Project… (append-only line in `menu_bar_model.cpp`), issuing `project new`. Verify view-model tests for each step's validation and that Create issues the same command as Review shows.
- [ ] 15.4 (R2) "Hefesto quit unexpectedly" dialog and the telemetry viewer. Verify view-model tests with the fake server.
- [ ] 15.5 (R2) Update screens (Help > Check for Updates…, available, downloading, ready to restart, tampered-update error). Verify view-model tests over scripted manifests.
- [ ] 15.6 (R2) System-requirement message before the main window. Verify the 9.2 startup-check test.
- [ ] 15.7 (R3) Help browser (Help > Command Reference) and completion hints from `help_meta`. Verify view-model tests and the ≤ 50 ms search.
- [ ] 15.8 (R3) Tutorial panel (Help > Tutorials, Welcome window). Verify view-model tests driving a tutorial with typed and canvas input.

## 16. PACKAGING (R1: 16.1–16.4; R2: 16.5–16.8; R3: 16.9)

- [x] 16.1 `packaging/common/stage.py` and `manifest.toml`: the staging tree of executables, bundled technologies (`minimum`, `scmos`, `gdsquery`), display styles, fonts, templates and licences. Verify a unit test (`tools/ops/tests/`) that a staged tree lists every manifest entry and nothing from the build tree outside it. **As landed:** `packaging/common/manifest.toml` (schema `hefesto-stage/1`; `minimum` is compiled in; `scmos` and `gdsquery` are optional entries with no source in the repository yet), `stage.py` (writes `stage-manifest.json` with sizes and SHA-256) and `assert_no_test_key.py`; 16 unit tests in `tools/ops/tests/`, run by the `stage-tests` job of package.yml.
- [ ] 16.2 Linux: `packaging/linux/Containerfile.el8` (AlmaLinux 8 by digest, `gcc-toolset-13`, static OpenSSL 3.0 LTS pinned, Q-TAPEOUT-140, -142), `AppRun`, `hefesto.desktop`, icons, `appimage.sh` (linuxdeploy and appimagetool pinned), `deb/make_deb.sh` (Q-TAPEOUT-141). Verify locally in the container that the AppImage and `.deb` are produced and that `objdump -T` shows no glibc symbol newer than 2.28. **R1 status (not ticked):** `Containerfile.el8` (almalinux:8@sha256:768bedc30fe0a536adb0a65d2eddb7caad364e514fbddd0ae9e026975f590342, gcc-toolset-13, OpenSSL 3.0.22 static, SHA-256 `67ebca7e50d17383028045486653492195b83db95f8558709701bb47b5c1ef81`, openssldir /etc/ssl), `build.sh`, `check_binaries.sh`, `AppRun`, `hefesto.desktop`, icon, `appimage.sh` (linuxdeploy 1-alpha-20251107-1, appimagetool 1.9.1, type2-runtime 20251108, SHA-256 pinned per architecture), `deb/`. Blocked on main: `posix_spawn_file_actions_addchdir_np` (glibc 2.29) in `src/platform_posix/src/process_runner.cpp` and `src/cli/worker_host_posix.cpp` does not compile against the EL8 glibc 2.28 headers (run 47627199120). With a weak declaration of it (verification-only branch m13-operations-round1-platform-verify, run 47628412983) both architectures produce the AppImage and the .deb, the newest GLIBC symbol is 2.28 (GLIBCXX 3.4.22), no libssl/libcrypto is NEEDED, and `hefesto-cli --version` runs from both packages.
- [x] 16.3 macOS: `packaging/macos/Info.plist.in` (`LSMinimumSystemVersion` 14.0, arm64), `fetch_moltenvk.sh` (pinned release and SHA-256), Vulkan-Loader built from pinned sources under `HEFESTO_PACKAGING`, `make_app.sh` (bundle layout of Q-TAPEOUT-143, install names rewritten), `entitlements/hefesto.plist`. Verify `otool -L` of every Mach-O in the bundle shows no path outside the bundle or `/System`/`/usr/lib`, and, on the macOS runner with Homebrew's Vulkan packages removed, `hefesto-cli --version` runs from the bundle and the desktop's Vulkan probe (task 9.2, or a minimal instance creation in R1) succeeds through the bundled MoltenVK. **As landed:** `Info.plist.in`, `entitlements/hefesto.plist`, `fetch_moltenvk.sh` (MoltenVK v1.4.2, `MoltenVK-macos.tar` SHA-256 `f95765a6229cb7b915990a2890ce12ebe36a730b021545d3d52ae69ce4c4024e`, arm64 slice), Vulkan-Headers and Vulkan-Loader vulkan-sdk-1.4.350.1 (tarball SHA-256 `6d1bb65e…7e83` and `602984a7…a468`) built under `HEFESTO_PACKAGING`, `make_app.sh`, `check_bundle.sh`, `vk_probe.c`. package.yml run 47627199120 macos-arm64: otool check clean, `hefesto-cli --version` from the bundle and a Vulkan instance through the bundled MoltenVK (1 physical device) with Homebrew's Vulkan packages removed; artifact `hefesto-macos-arm64-unsigned`. hefesto-simd keeps `src/simd/hefesto-simd.entitlements`; files changed by install_name_tool get an ad-hoc signature only.
- [ ] 16.4 `.github/workflows/package.yml` (Q-TAPEOUT-145): `linux-x86_64`, `linux-aarch64`, `macos-arm64` jobs producing artifacts named `…-unsigned`, triggered by pull requests touching `packaging/` or the workflow, manual dispatch and `v*` tags; a step asserting the test public key is absent from every binary. Verify a green run on the round-1 pull request with the three artifacts uploaded. **R1 status (not ticked):** `.github/workflows/package.yml` with `stage-tests`, `linux-x86_64`, `linux-aarch64` and `macos-arm64`; triggers per Q-TAPEOUT-145; artifacts `hefesto-linux-<arch>-unsigned` and `hefesto-macos-arm64-unsigned` with the unsigned notice; the test-key check skips with a notice until `tests/data/ops/keys/test-ed25519.pub` exists (task 3.4). macOS and stage-tests green (run 47627199120); the Linux jobs wait on the glibc 2.28 fix of 16.2. The green run on the round-1 pull request is still to come.
- [ ] 16.5 (R2) `sign_and_notarize.sh` and the signing steps gated on every secret of Q-TAPEOUT-144 (Developer ID, hardened runtime, timestamp, per-executable entitlements with `src/simd/hefesto-simd.entitlements` for the worker, `notarytool submit --wait`, `stapler staple`, `spctl -a -vv`, `stapler validate`); without the secrets a notice and the unsigned names. Verify a run without secrets passes with the notice (scenario "No signing secrets"); the signed path runs once the user adds the secrets (personal item).
- [ ] 16.6 (R2) `linux-smoke` matrix (`debian:11`, `ubuntu:20.04`, `ubuntu:22.04`, `ubuntu:24.04`, `fedora:40`): AppImage `--appimage-extract-and-run hefesto-cli --version` and a headless DRC; `.deb` installed with `apt-get install ./…` on the Debian and Ubuntu images; the AppRun glibc message on an image below 2.31 (`debian:10`). The macOS and AppImage update swaps against the fake server. Verify scenario "AppImage on the oldest supported glibc" and a green matrix.
- [ ] 16.7 (R2) zsync update information embedded in the AppImage and the `.zsync` file produced. Verify that the AppImage's `--appimage-updateinformation` prints the zsync string.
- [ ] 16.8 (R2) `docs/contributing/releasing.md`: secrets, environment `release`, key rotation (Q-TAPEOUT-137), how to run the jobs. Verify the doc links each secret name used by the workflow.
- [ ] 16.9 (R3) Manual `publish` job behind environment `release`: GitHub Release with the artifacts, channel manifests signed with `HEFESTO_UPDATE_SIGNING_KEY` (skipped with a notice when absent). Verify a dry run with the test key on a fork-local tag that publishes nothing.

## 17. GOLDEN (R1: 17.1–17.2; R2: 17.3; R3: 17.4)

- [ ] 17.1 `tools/golden/authoring/ops_cases.py` and `tests/golden/OPS/CASES.md` with OPS-TPL-01..06 (design D19); the OPS manifest entry in `golden-capture.yml` (append-only). Verify the script regenerates the case directories with no diff.
- [ ] 17.2 Capture OPS-TPL-01..06 (Magic load and DRC count; xschem netlists) in CI, three identical runs (gate G3). Verify the run ids in the task note and the replay on the three CI platforms.
- [ ] 17.3 (R2) Author and capture OPS-TPL-07..15 (the shuttle cases through the program-tool stage of `m13-tapeout-shuttle`, read only). Verify three identical runs.
- [ ] 17.4 (R3) Author and capture OPS-EX-01..15, OPS-HELP-01..06 and OPS-TUT-01..11 (with tasks 11.2, 13.4, 12.2–12.3). Verify three identical runs each.

## 18. FUZZ (R1: 18.1; R2: 18.2; R3: 18.3)

- [ ] 18.1 `fuzz_ops_manifest`, `fuzz_ops_signature_line`, `fuzz_ops_template`, `fuzz_ops_crash_raw` with seeds (test manifests, built-in templates, a recorded raw record). Verify each runs 10 minutes in the nightly job with no crash, leak or timeout.
- [ ] 18.2 (R2) `fuzz_ops_telemetry_queue`, `fuzz_ops_sysreq_table`, `fuzz_ops_crash_json`. Verify as 18.1.
- [ ] 18.3 (R3) `fuzz_ops_tutorial`. Verify as 18.1.

## 19. PERF (R3; after 8, 10, 12, 13)

- [ ] 19.1 `bench/ops/` and the `ops-bench` job of `perf.yml` for the workloads of design D21; the ADDED requirement "Operations and onboarding throughput" in `hefesto-performance` (append-only). Verify a Performance dispatch run within the targets; record the M1 Mac numbers.

## 20. INTEGRATION (R4)

- [ ] 20.1 Exit table of design D22 with run ids; `check_requirement_coverage.py` for both capabilities; `check_milestone_readiness.py --milestone M13`; `openspec validate --all --strict`.
- [ ] 20.2 `THIRD_PARTY_NOTICES.md` rows (libsodium, OpenSSL static, MoltenVK, Vulkan-Loader, Magic tutorial material; packaging tools listed as build tools), `check_third_party_notices.py`.
- [ ] 20.3 User docs `docs/user/{privacy,getting-started}.md`, roadmap M13 status, `CHANGELOG.md`, `README.md` install section.
- [ ] 20.4 No `OPS-NOTIMPL-001` path left; archive the change once every exit row is met.
