# Proposal: M13 operations, onboarding and packaging (hefesto-product-operations, hefesto-onboarding-and-help, packaging)

> **Status: plan drafted 2026-12-06; every decision approved 2026-12-06 under the user's standing rule of 2026-12-02 (follow the recommendation); gate G0 passed at plan time.** Neither capability cited an open question before this plan. The plan raised Q-TAPEOUT-125 to -155 for every behaviour the specs left undecided (`docs/decisions/m13-operations-decision-table.md`); each has a `Resolution:` line. The spec amendments are applied directly to the living specs (`skip_specs: true`). `check_milestone_readiness.py --milestone M13` lists no `hefesto-product-operations` or `hefesto-onboarding-and-help` entry.

## Why

Desktop 1.0 (roadmap M13) must be installable, updatable and learnable by someone who has never used Magic. The roadmap lists, under M13:
- **Operations:** opt-in crash reporting and telemetry, signed update channels, and published system requirements (`hefesto-product-operations`, P-22).
- **Onboarding:** the new-project wizard, templates and example designs per PDK, interactive tutorials, and command help (`hefesto-onboarding-and-help`, P-16).
- **Packaging:** an AppImage and a native Linux package, and a signed, notarized macOS app with MoltenVK bundled (`hefesto-build-and-distribution`, "Packaging per platform").

This work is pulled forward so that the user can take a design to a fab sooner: the shuttle changes (`m13-tapeout-*`) produce the submission, and this change makes the app itself something a submitter can install, start a project in, and keep up to date.

What exists today (origin/main 5aca28ea):
- **Specs.** `hefesto-product-operations` (5 requirements) and `hefesto-onboarding-and-help` (4) are written; both are `native` with no Magic counterpart except Magic's `help` output.
- **Settings and projects.** The layered settings stack and `hefesto.project` reader and writer (`app/settings_stack.cpp`, `app/project_file.cpp`, `settings/project_settings.cpp`); the app state folder of D-8 (`platform/session_log.cpp`); no `project new` command.
- **PDK manager.** Catalog, HTTPS downloads with SHA-256 verification, packs and updates (`pdk/`); the catalog has no Ed25519 check yet, and no Ed25519 implementation exists anywhere (only the core SHA-256 in `pdk/sha256.hpp`).
- **Network.** `src/platform_net` has an HTTPS GET fetcher (URLSession on macOS, pinned libcurl on Linux); no POST.
- **Crash handling.** Crash backups of `cell-io-safety` (`cell/crash.hpp`); no crash handler or report.
- **Help.** `cmd::CommandSpec` has `synopsis` and a one-paragraph `help`; `help [pattern]` prints Magic's text (`ui/session_commands.cpp`, `ui/magic_help.cpp`). No options, examples or related-command metadata.
- **Templates and examples.** None. Shuttle profiles exist as data (`assets/tapeout/shuttle/profiles/`, `tapeout/shuttle/profile/`).
- **Packaging.** No `install()` rules, no `packaging/` folder, no packaging workflow. CI installs MoltenVK from Homebrew for the macOS desktop leg. Magic's own AppImage recipe (`magic/appimage/8`, EL8) is a useful reference.
- **Desktop.** The Raven shell with menus, dialogs and settings panels; no privacy, update, wizard, help browser or tutorial screens.

## What Changes

- **Decisions (DECIDE, done).** Q-TAPEOUT-125 to -155 with options and a recommendation each, approved under the standing rule; spec amendments applied.
- **Operations core (`ops` area).** Consent settings and the first-launch sheet model; a crash handler that writes local raw records and a report builder that turns them into `hefesto-crash/1` JSON with no design data; daily aggregate telemetry with a viewer; the update-channel model with a signed manifest, Ed25519 verification, rollback and freeze protection, and the per-package install steps; system requirement checks from one data table.
- **Platform modules.** `src/platform_crypto/` (Ed25519 and SHA-256 through CryptoKit and libsodium, shared with the plugin change), `src/platform_ops/` (signal handler, system probes), and a POST addition to `src/platform_net`.
- **Onboarding.** `project new` with atomic creation, the template format, twelve-plus built-in templates for sky130A, gf180mcuD and ihp-sg13g2, nine example designs kept DRC- and LVS-clean by Magic, netgen and KLayout in CI, a tutorial engine with step checks on the editor state and the tutorial series, and structured command help attached to command registration (`help -full`, `hefesto-cli --help <command>`, a help browser), with Magic's `help` unchanged in `magic-compat` ON.
- **Desktop screens.** Privacy and updates (first-launch sheet, Settings panes, crash prompt, telemetry viewer, update dialog, system-requirement message), the New Project wizard, the help browser and the tutorial panel, each drawn on a design board first.
- **Packaging.** `packaging/` and `.github/workflows/package.yml`: AppImage and `.deb` for x86_64 and aarch64 from an EL8 build, the macOS `.app` with pinned MoltenVK and the Vulkan loader, signing, notarization and manifest signing wired to run only when the user's secrets exist, smoke tests on the oldest supported distributions, and a manual, user-approved publish job.
- **Exit.** Golden cases, fuzz targets, performance gates, requirement coverage and documentation (design D22).

### Non-goals

- The iPadOS requirements of both capabilities (App Store and TestFlight updates, system crash reporting, the privacy disclosure, the iPad wizard scenario, template downloads as verified content): M14 (Q-TAPEOUT-155). The core models and view models are built without desktop-only types so that M14 reuses them.
- Running the receiving servers for crash reports, telemetry and the update feed; the user provides the endpoints (design D11).
- An `.rpm` package and a signed apt repository (Q-TAPEOUT-141).
- Plugin packaging and signing (`m13-plugins`), the shuttle exports (`m13-tapeout-*`), accessibility and localization completion, and the release gates on licences (other M13 workstreams). This change keeps tutorial and help text by string id so localization can follow.
- Desktop template downloads between app releases: templates update with the app.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

The amendments are applied directly to the living specs (`skip_specs: true`), as `m13-tapeout-shuttle` did:
- `hefesto-product-operations`: ADDED "Operations settings and consent" (Q-TAPEOUT-126, -127), "Crash report storage and preview" (-128 to -132), "Telemetry record format and queue" (-133, -134), "Operations endpoints and offline operation" (-135), "Update manifest and verification" (-136 to -139), "Operations input limits" (-153).
- `hefesto-onboarding-and-help`: ADDED "New-project command and atomic creation" (-147), "Template format and limits" (-148, -149), "Tutorial format" (-151), "Command help in magic-compat mode" (-152); MODIFIED "Command help" (one bullet now points to the mode rules).
- `hefesto-build-and-distribution`: ADDED "Release packaging pipeline" (-140 to -145).
- `hefesto-performance`: ADDED "Operations and onboarding throughput" in round 3 (design D21), append-only.

## Impact

- **New code (core):** `src/core/{include/hefesto,src}/ops/{consent,crash,telemetry,update,sysreq,net,project,templates,tutorial,help,cmd}/`; `tests/unit/ops/`; `tests/fuzz/fuzz_ops_*.cpp`.
- **New platform modules:** `src/platform_crypto/` (shared with the plugin change, Q-TAPEOUT-154), `src/platform_ops/`; an append-only `HttpPoster` in `src/platform_net/`.
- **New code (desktop):** `src/shell/desktop/src/ops_*.cpp`, `onboarding_*.cpp`; `tests/unit/shell/ops_*`, `onboarding_*`.
- **Data:** `assets/ops/` (release keys, system requirements, schemas), `assets/templates/`, `assets/examples/`, `assets/tutorials/`, `assets/help/` (if the help tables are data); `tests/data/ops/` (test key pair, manifests, raw records).
- **Packaging:** `packaging/{linux,macos,common}/`, `.github/workflows/package.yml`, `tools/ops/` (fake server, manifest signer, requirements renderer).
- **Shared files, append-only:** `src/core/CMakeLists.txt` (`ops` area), the root `CMakeLists.txt` (two subdirectories), `cmake/Dependencies.cmake` (libsodium; MoltenVK and Vulkan-Loader for packaging), `diag` area tables, `cmd/registry.hpp` (`CommandSpec::help_meta`), `cmd/all_commands.cpp`, `ui/session_commands.cpp` (`help -full`), `src/cli/options.cpp` and `app.cpp`, `src/shell/desktop/` (`main.cpp`, `menu_bar_model.cpp`, `CMakeLists.txt`), `src/simd/main.cpp` (handler install), `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`, `golden-capture.yml`, `perf.yml`, `THIRD_PARTY_NOTICES.md`, `docs/roadmap.md`, `CHANGELOG.md`, `README.md`, `docs/specs-index.md`.
- **Docs:** `docs/diagnostics/codes/ops.md`, `docs/user/system-requirements.md`, `docs/user/privacy.md`, `docs/user/getting-started.md`, `docs/contributing/releasing.md`, `docs/design/m13-operations-ui-conformance.md`.

## Dependencies

| Needs | From |
|---|---|
| Decisions approved, specs amended | DECIDE (section 1), gate G0 (passed 2026-12-06) |
| Settings stack, project file, app state folder | M1 (exist) |
| PDK catalog and manager (wizard PDK step, install) | M1 (exist) |
| HTTPS client | M1 `platform_net` (exists; POST added here) |
| DRC, extraction, LVS, schematic netlisting (examples, tutorials) | M3, M7, M8, M9 (exist; M9 round 10 in progress) |
| Shuttle profiles (shuttle templates) | `m13-tapeout-shuttle` round 1 (on main, read-only) |
| Ed25519 service | this change or the plugin change, whichever lands first (Q-TAPEOUT-154) |
| Apple Developer ID, notary key, release signing key, endpoints | the user (personal items; the jobs run unsigned until then) |
