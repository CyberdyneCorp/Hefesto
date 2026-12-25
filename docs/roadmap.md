# Hefesto Roadmap

Hefesto is built desktop-first (decision P-11):

- **Desktop app:** Linux and macOS, written in C++20 on the Raven GUI library. It is built first.
- **iPadOS app:** Swift, SwiftUI and Metal on the same C++20 core. It starts only after the desktop core works and is well tested.

Every capability in `openspec/specs/` is assigned to exactly one milestone. `scripts/check_roadmap_coverage.py` enforces this in CI. A capability may already be used before its milestone, but its milestone is where it must be complete and verified.

Sizes are given in requirements, not dates. Each milestone's work is planned as OpenSpec changes (`/opsx:propose`), with a `design.md` for architecture decisions.

## Principles

1. **The core never depends on the UI.** Raven is confined to the desktop shell (`hefesto-architecture`). The CLI and every test run headless.
2. **Verification drives each milestone.** Before work on a milestone starts:
   - Its open questions are resolved (`Resolution:` lines, per `hefesto-magic-compat-mode`; an entry whose `Status:` is pending user confirmation is not resolved yet). `scripts/check_milestone_readiness.py --milestone M<n>` lists the entries its capabilities cite that are still unresolved; CI runs it with `--through M1`, the gate for starting development.
   - Its golden cases are captured from the reference tools: Magic 8.3.694 @ fc5daa9e, netgen @ 93dcda14, ngspice-47 @ a80f6e3e (the engine's pin, Q-SIM-7 and Q-SIM-23; the M0 image built master @ 7aa47164 until M9 task 3.2 moves it), xschem @ 4142e6d6 (for the schematic cases).
3. **Exit criteria are the same for every milestone:**
   - The area's golden cases pass under the canonical comparison of `hefesto-output-determinism`.
   - Unit, property and fuzz tests are green (`hefesto-testing-strategy`).
   - Output is byte-identical on Linux x86_64, Linux aarch64 and macOS arm64.
   - `openspec validate --all --strict` passes.
4. **Risky questions are settled early,** in the milestone that first depends on them, not at release time. See the schedule at the end of this document.

## Overview

| Milestone | Theme | Capabilities | Requirements | Release |
|---|---|---|---|---|
| M0 | Foundations and Raven go/no-go | 8 | 41 |  |
| M1 | Core model, formats, PDK manager, 2D viewer | 25 | 284 |  |
| M2 | Interactive editing and design system | 19 | 194 |  |
| M3 | Design rule checking | 5 | 72 |  |
| M4 | Scripting and PDK integration | 8 | 94 | **Desktop Alpha** |
| M5 | Mask generation, GDS, CIF | 8 | 203 |  |
| M6 | LEF/DEF and OASIS | 9 | 215 |  |
| M7 | Extraction and netlisting | 21 | 207 |  |
| M8 | Schematic capture (xschem-compatible) | 6 | 101 |  |
| M9 | LVS, simulation and advanced analog simulation | 17 | 184 | **Desktop Beta** |
| M10 | 3D, plotting, diff, routing, EM/IR, digital flow | 14 | 150 |  |
| M11 | AI layout agent | 10 | 59 |  |
| M12 | Plowing (lower priority, after M11; scope cut 2026-12-03) | 1 | 27 |  |
| M13 | Tapeout, plugins, operations and Desktop 1.0 hardening | 11 | 106 | **Desktop 1.0** |
| M14 | iPadOS app (feature scope plus iPad parts of earlier capabilities) | 1 | 4 | **iPad 1.0** |

## M0 — Foundations and Raven go/no-go

**Goal.** Set up the repository, the build and CI, and a headless core. Prove that Raven can host a high-performance layout canvas. Build the capture setup for expected outputs.

**Status (2026-11-10):** merged (OpenSpec change `m0-foundations`). Build, core and CLI, desktop shell and canvas spike, golden tooling and CI run on every Linux and macOS leg. The Raven go/no-go is final: **GO** (user decision 2026-11-10, M2 task 11.4), on the Apple M3 Pro measurements and the Linux lavapipe CI job; the reference M1 frame-rate run, Linux X11/Wayland live input and Orca are M4 confirmation checks (see `docs/decisions/raven-go-no-go.md`). M0 tasks 3.7 and 6.3 are closed with it; 3.6 (the M1 Mac and Linux spike runs) moves to M4, and 3.3 stays open.

**Capabilities:** `hefesto-platform-targets`, `hefesto-architecture`, `hefesto-build-and-distribution`, `hefesto-licensing`, `hefesto-diagnostics`, `hefesto-testing-strategy`, `hefesto-output-determinism`, `hefesto-magic-compat-mode`

**Deliverables**
- **Repository and build:** CMake 3.25 presets for Linux and macOS, a CI matrix (Linux x86_64/aarch64 with GCC and Clang, macOS arm64), dependencies pinned (Raven commit, zlib), and the Apache-2.0 headers.
- **Core and CLI skeletons:** a core library and a `hefesto-cli` skeleton, with the command-API dispatcher and structured diagnostics.
- **Desktop shell skeleton:** a C++20 wrapper over Raven's C API, and a main window with dock area, panels, a command bar and a canvas viewport.
- **Canvas spike:** Hefesto's own Vulkan renderer drawing 10M rectangles inside a Raven viewport, on Linux and on macOS through MoltenVK. This is measured against the targets in `hefesto-performance`.
- **Golden capture setup:** reproducible headless builds of Magic, netgen and ngspice in a pinned container; a capture runner; the canonical comparators; one end-to-end golden case passing.

**Exit criteria**
- The common exit criteria, for this milestone's capabilities.
- **Raven go/no-go.** This is decided by:
  - canvas frame rate on both platforms
  - viewport embedding working
  - text and theming
  - accessibility hooks
  - API stability risk

  If the decision is no-go, only the desktop shell is replaced. The core is unaffected.

## M1 — Core model, formats and 2D viewer

**Goal.** Open real PDK layouts (for example the sky130 standard cells) and display them with Magic-identical styles. Save them byte-identical.

**Capabilities:** `tech-file-format`, `tech-layers-and-planes`, `tech-contacts-and-stacking`, `tech-compose-and-connect`, `tech-styles-section`, `tech-loading-and-scaling`, `tech-command`, `layout-geometry-model`, `layout-paint-semantics`, `layout-hierarchy`, `layout-labels-ports`, `layout-properties`, `cell-file-format`, `cell-library-resolution`, `cell-io-safety`, `cell-timestamps`, `hefesto-mag-extensions`, `display-style-files`, `hefesto-rendering`, `ui-windows-and-views`, `font-labels`, `app-startup`, `hefesto-settings`, `hefesto-files-and-pdks` (desktop parts), `hefesto-pdk-manager`

**Deliverables**
- **Loading:** load tech files, including the PDK tech files.
- **Data model:** a corner-stitched data model that reproduces Magic's tile order (X-1).
- **`.mag` files:** read and write, with hierarchy, labels and properties, plus library path resolution and PDK discovery.
- **Viewer:** a 2D viewer with zoom and pan, expand and unexpand, layer styles from `.dstyle`/`.cmap` (OpenGL variant, X-5), and font labels.
- **PDK manager:** browse, download, verify and install sky130, gf180mcu and IHP sg13g2, with the version pinned per project.
- **Startup:** startup and settings layers, including execution of `.magicrc` files once M4 adds Tcl. Until then only the non-script settings apply.

**Exit criteria**
- The common exit criteria.
- The golden cases TECH, CELL, MODEL and the viewer-related UI cases pass.
- Round-tripping the sky130 standard cell library gives byte-identical files.

**Status (complete, 2026-11-09; change `openspec/changes/m1-core-viewer`, all tasks ticked).** Technology files, the corner-stitched database, `.mag` read and write (with crash backups, archives and locks), display styles and fonts, the Vulkan renderer, the core view commands, the PDK manager (in-process HTTPS downloads with progress, updates, offline packs), settings and the shared startup are implemented and tested. Golden cases: all 142 are captured from Magic and replay identically or differ only where an approved decision says Hefesto deliberately differs (`tests/golden/deviations.toml`). All 441 `sky130_fd_sc_hd` cells round-trip byte-identically. CI is green on every leg (Linux GCC/Clang x64 and arm64, ASan+UBSan, libFuzzer, determinism, macOS oldest/latest, lavapipe GPU readback). M1 requirement coverage is 246 of 247 (GDS font attributes move to M5). The desktop UI was reviewed with the user (task 8.5). The Raven go/no-go of M0 (task 6.3) stays provisional until the reference-hardware check. **Design-system pull-forward:** M1 builds the desktop Desktop-Layout screen on the forge tokens, Inter and JetBrains Mono, status shapes and PDK layer colors (`hefesto-design-system`, decision P-23), ahead of M2; gaps are recorded in `docs/design/m1-ui-conformance.md`.

## M2 — Interactive editing and design system

**Goal.** Make Hefesto a usable editor, with Magic's full editing command set and a modern desktop UI.

**Pull-forward:** the `ui-gui-managers` requirement "Tool modes" (the `tool` command) is implemented in M2 because the M2 tools need it; the rest of `ui-gui-managers` stays in M4.

**Status (complete, 2026-11-10; all tasks ticked):** OpenSpec change `openspec/changes/m2-interactive-editing`, three implementation rounds done (progress in its `tasks.md`). The editing command set, layout undo, selection and connectivity, hierarchy, labels, command dispatch (Magic's Tcl-build name rules, Q-UI-41), macros and tools, highlights and feedback, the color window and the wiring tool are implemented in the core and unit-tested. The desktop routes canvas input through Magic's macro tables and has a live tool rail, selection inspector, layer palette paint layer and menus, command history and completion popovers, undo/redo with an undo history, the color window screen, a key-binding sheet, docking and F6 focus cycling, and prompt dialogs. Golden: 264 cases, 226 pass, 38 differ only by an approved decision or a later milestone's feature (`deferred`), 0 fail. Requirement coverage is 163 of 163. Decisions of 2026-11-10: the board behaviors (Paint/Label/Measure tools, dialog buttons, panel layout and F6, undo history) are confirmed and specified in `hefesto-input-and-touch` and `hefesto-app-ux`; the Raven go/no-go is final (GO), with the M1 frame-rate run, Linux X11/Wayland input and Orca moved to M4 as confirmation checks; the shell gaps listed under M4 "Carried from M2" move to M4. The usability review was done and approved with the user (`docs/design/m2-ux-review.md`), including a VoiceOver pass; the M2 boards stay in `docs/design/mockups/`, now the mockups' source of truth.

**Capabilities:** `cmd-coordinates-and-units`, `cmd-box`, `cmd-paint-erase`, `cmd-selection`, `cmd-hierarchy`, `cmd-labels-properties`, `cmd-misc-edit`, `layout-undo`, `layout-connectivity`, `ui-command-dispatch`, `ui-tools-and-input`, `ui-feedback-and-highlights`, `ui-box-stack-and-measure`, `ui-color-window`, `ui-wizard-and-debug`, `hefesto-input-and-touch` (desktop), `hefesto-app-ux`, `hefesto-design-system`, `wiring-tool`

**Deliverables**
- **Editing:** box tool, paint and erase, selection (chunk, region, net), copy, move and stretch, transforms, arrays, cell hierarchy editing, labels and ports, properties, and undo/redo.
- **Commands:** macros and key bindings (Magic default set), the command bar with history and completion, and the wiring tool.
- **Design system:** the forge tokens, icons and component patterns (`hefesto-design-system`), implemented as a Raven theme.
- **Desktop UI:** layer palette, hierarchy browser, property inspector, status bar, dockable panels, light and dark themes.

**Exit criteria**
- The common exit criteria.
- The CMDEDIT golden cases and the UI command cases pass.
- An internal usability review of the M2 UX design has been done (`docs/design/m2-ux-review.md`).

## M3 — Design rule checking

**Goal.** Run continuous and on-demand DRC whose errors are identical to Magic's.

**Status (complete, 2026-11-11):** OpenSpec change `openspec/changes/m3-drc`, rounds 1, 2a, 2b and 3; all 68 tasks of its `tasks.md` are done. The rule compiler, check kernel, engine with the background checker (worker thread under the shared database lock, TSan-tested), the `drc` command set and mask hints are implemented and unit-tested; M3 requirement coverage is 69 of 69, and M0–M3 pass the readiness gate. The CLI hosts the background checker at Magic's interactive prompt and the desktop app hosts it with a live DRC status chip, a DRC results browser and `drc why` on the canvas (`docs/design/m3-ui-conformance.md`; boards approved 2026-11-10). Golden: all 120 DRC cases are captured (the 113 of `tests/golden/DRC/CASES.md`, five rule-printing and parse cases, and the two standard-cell corpus cases); every one passes except DRC-CIF-4..7, deferred to M5 as below (DRC-CIF-2 and DRC-CIF-3 already match, because Magic reports no mask-layer error on them), and DRC-CMD-1, which differs only by the approved fix Q-DRC-22. The sky130 `sky130_fd_sc_hd` and gf180mcu `gf180mcu_fd_sc_mcu7t5v0` cells give Magic's error sets exactly. Decisions of 2026-11-10: Q-MODEL-32 and Q-MODEL-33 (compat), Q-DRC-24, Q-DRC-25, Q-MISC-14 and Q-MISC-15 (fixes). DRC throughput: single-threaded, Hefesto takes 0.72–0.78× Magic's time on the x86_64 CI runner and 0.65–0.69× on Apple arm64, with identical error counts (`docs/design/m3-ui-conformance.md` "Performance"). Since the user decision of 2026-11-12 the DRC throughput target is judged by callgrind instructions per pass of the all-cells block on the x86_64 runner, not by wall time: no more than the M3 baseline of 12.14 billion + 2 % (12.38 billion), gated by the `drc-profile` job of `perf.yml` (pull requests touching the DRC paths, main, the schedule and dispatch); the timed ratio to Magic is kept as information.

**Capabilities:** `drc-rule-language`, `drc-rule-semantics`, `drc-engine`, `drc-commands`, `mask-hints`

**Deliverables**
- **DRC engine:** every rule type, background checking without blocking the UI, interaction checks across the hierarchy, and the `drc` command set.
- **DRC results browser:** steps through errors in `drc find` order.

**Exit criteria**
- The common exit criteria.
- All 113 DRC golden cases pass, except the six mask-layer check cases DRC-CIF-2..7, which pass in M5 (they need mask-layer generation).
- The sky130 and gf180mcu standard cells are DRC-clean exactly where Magic reports them clean, with identical error sets elsewhere.

## M4 — Scripting and PDK integration → Desktop Alpha

**Goal.** Run real PDK flows: PDK startup scripts, device generators (PCells) and the PDK's menus.

**Status (complete, 2026-11-12; Desktop Alpha signed off 2026-12-05: macOS 2026-12-04 by delegation, Linux 2026-12-05 by user decision on CI's X11 window tests and captures):** OpenSpec change `openspec/changes/m4-scripting`: three implementation rounds, the closing round (PR #38), the final round (PR #39) and the polish round (PR #40: workstreams decide, carry, screens). Every exit criterion is met (exit table in `tasks.md` 13.6, ticked 2026-12-05):

| Criterion | Result | Evidence |
|---|---|---|
| Unit, property and fuzz tests green on every leg | met | CI 43287048713: Linux x86_64 GCC 11/latest and Clang 14/latest, Linux aarch64 GCC and Clang, macOS arm64 latest and Xcode oldest, ASan/UBSan, TSan, lavapipe, fuzz (60 s per target), `pcell-equivalence`; macOS presets debug, asan, bench, xcode locally (2728/2728) |
| Golden cases pass (Magic 8.3.694) | met | 496 captured: 433 pass, 63 differ only where an approved decision or a later milestone says so; all 90 SCRIPT cases committed (72 pass, 18 recorded); the three Desktop Alpha cases pass on every leg; golden-capture verify 43287048743 |
| Output byte-identical on Linux x86_64, Linux aarch64, macOS arm64 | met | determinism job of CI 43287048713 with `--require-area SCRIPT --require-area DESKTOP` |
| M4 requirement coverage | met | 57 of 57 (`mazeroute`'s requirement, deferred to M10 by Q-SCRIPT-30, covered in M10 plot/route round 3) |
| Open questions resolved; readiness | met | M0–M4 ready; `--milestone M5` reports M5's 105 blocking entries |
| `openspec validate --all --strict` | met | 174 passed (OpenSpec 43287049001) |
| DRC throughput (instruction count, decision 2026-11-12) | met | 12.25 billion instructions per block pass ≤ 12.38 (M3 12.14 + 2 %); Magic 10.98 (1.12 ×); instruction gate in Performance 43287048659; timed ratio (information) 0.76 × block, 0.74 × array, counts equal 1314/81 (Performance 43272005414) |
| M2 carry-over (D17) | met, except 11.1 | 11.2–11.8 captured on macOS and compared with the M2 boards; 11.1 is the reference-hardware frame-rate runs and an audible VoiceOver run (manual); Linux live input and Orca moved to the Desktop Beta checks (user decision 2026-12-05) |
| Desktop Alpha checklist on Linux and macOS | met | macOS signed off 2026-12-04 (delegated, the user's M3 Pro, PR #179 build; PR #179 merged); Linux signed off 2026-12-05 by user decision on CI's X11 window tests and captures; live Linux X11/Wayland input and Orca moved to the Desktop Beta checks (M9 task 20.5); `docs/design/m4-ui-conformance.md` "Desktop Alpha" |

Decided 2026-11-12 and applied: Q-CELL-45 and Q-SCRIPT-47 (compat), Q-SCRIPT-45 with the native sg13g2 fixed devices, the DRC slowdown bisected and fixed (sky130 mask hints copied quadratically in the DRC yank); in the polish round Q-SCRIPT-48 (a confirmation that cannot be asked goes ahead with magic-compat ON, as Magic does, and is declined with it OFF), Q-CELL-46 (`cellname list childinst` in Magic's id-hash order ON, placement order OFF) and Q-CELL-47 (the `save` file-name answer cut to 7 characters ON); recorded deviations and deferrals SCRIPT-API-01 and -PDK-09 (Q-SCRIPT-49), -API-20 (`extract`, M7), -GUI-05 (Q-SCRIPT-50), -GUI-12/-13 (Q-SCRIPT-51), the ON-mode refused-load text (Q-SCRIPT-52), DRC-PDK-3 with IHP's `cap_cmim` (Q-DRC-26); the DRC throughput target is the instruction count of a block pass, gated by `perf.yml` `drc-profile`.

Outstanding, none of it machine-checkable here:
- The Raven confirmation checks (11.1): the reference M1 frame-rate run, Linux discrete-GPU frame rate and an audible VoiceOver run; and filing the remaining Raven issues (the user files them; `docs/decisions/raven-go-no-go.md`). Live Linux X11/Wayland input and Orca moved to the Desktop Beta checks (user decision 2026-12-05; M9 task 20.5).
- The App Review inquiry (2.2), drafted for the user to submit.

Desktop Alpha history: macOS was checked 2026-12-04 by delegation on the user's M3 Pro with OS-posted events and signed off the same day (delegated) after the consent fix (PR #177) and the key-binding capture fix (PR #179, re-checked on its build and since merged). The Linux half was signed off 2026-12-05 by user decision on CI's X11 window tests and captures. Board differences recorded in `docs/design/m4-ui-conformance.md` "SCREENS polish pass" and `m2-ui-conformance.md` "M4 polish round" (Raven issues 9–14, control density) are accepted as they are (user decision 2026-12-05) and come back if Raven fixes those bugs; tasks 10.1–10.4 and 10.6 are ticked.

**Capabilities:** `hefesto-scripting`, `scripting-api`, `scripting-pdk-integration`, `pcell-toolkit`, `readspice`, `scripting-auxiliary-tools`, `ui-gui-managers`, `hefesto-security`

**Deliverables**
- **Tcl:** an embedded, sandboxed Tcl (X-3) with the `magic::` namespace and tag callbacks.
- **PDK support:** the PDK `.magicrc` files and device scripts for sky130, gf180mcu and IHP sg13g2.
- **PCells:** generator dialogs, and native C++ generators validated against the Tcl ones.
- **Security:** consent before running PDK scripts.

**Desktop Alpha:** open, edit, DRC-check and place PCells in real PDK designs on Linux and macOS.

**Carried from M2** (user decision 2026-11-10; details in `docs/design/m2-ui-conformance.md` and the notes of m2-interactive-editing tasks 10.1 and 10.3-10.8):
- Raven confirmation checks (`docs/decisions/raven-go-no-go.md`, "Decision (2026-11-10)"): the frame-rate run on the reference M1 Mac and on Linux with a discrete GPU (M0 task 3.6), live mouse, keyboard and trackpad input on Linux under X11 and Wayland, Orca on Linux, and filing the Raven issues upstream (function-key text, key repeat, custom-widget accessibility press and state, anchored popover). The issues were filed on 2026-11-12 as Raven #89–#97; on 2026-12-05 all but #93 (owned tool window) were closed upstream, with Raven v0.3.0 released 2026-11-18 (Hefesto pins v0.2.3).
- Floating panels and drag-to-dock, with panel headers, the drop-zone highlight and collapsed edge strips (the shell moved onto Raven's dock area).
- The panel layout (dock, size, collapsed, floating) saved per user in the settings and restored at launch.
- The modal key-binding sheet: key capture, a conflict warning with Replace, Reset table and Load file.
- The label tool's text entry as a popover on the canvas (needs an anchored popover in Raven); Escape after a measure issuing `unmeasure`; the Paint tool disabled until a paint layer is chosen.
- Undo steps named after the user command that made them (a per-step command label in the undo log), and the undo history on press-and-hold of Undo.
- A per-area minimap update instead of the deferred full rebuild.
- A pixel-width box and selection outline in `render::highlight_batches` (Magic's 2-pixel sides).
- The wiring tracking HUD, the "Wiring · tracking" mode chip and the Wire inspector.
- The capture of the crash-recovery dialog.
- VoiceOver press on custom-drawn controls (tool rail, layer rows), once Raven exposes an accessible press action.

**Early de-risking (start here):** submit the App Review inquiry about running sandboxed Tcl on iPadOS (X-3 risk). The answer decides whether the M14 iPad app runs user-imported PDK scripts or curated packs.

## M5 — Mask generation, GDS and CIF

**Capabilities:** `mask-output-styles`, `mask-output-operators`, `mask-hierarchical-generation`, `mask-input-styles`, `gds-read`, `gds-write`, `cif-format-io`, `drc-cif-rules`

Depends on `mask-hints`, which is completed in M3.

**Deliverables**
- **Mask generation:** cifoutput and cifinput styles with every operator.
- **GDSII:** read and write, including compressed files, read-only vendor views and content-hash timestamps.
- **CIF:** read and write.
- **DRC:** rules that run on generated mask layers.

**Exit criteria**
- The common exit criteria.
- The MASK golden cases pass.
- The DRC mask-layer check cases DRC-CIF-2..7, deferred from M3, pass.
- GDS output is byte-identical to Magic's, apart from the masked time fields.
- Every sky130, gf180mcu and IHP library GDS round-trips.

**Status (complete, 2026-11-24; change `openspec/changes/archive/2026-11-24-m5-mask-gds-cif`, archived by the M5 close-out, PR #107; round 7 integration on branch `m5-round7`).** Mask generation (cifoutput and cifinput styles with every operator), `gds read`/`gds write` (compressed files, read-only vendor views, content-hash timestamps), `cif read`/`cif write` and the mask-layer DRC rules are implemented; the desktop app has Read GDS / Write GDS with a progress card for long reads and writes. Every MASK golden case and every library round trip now matches Magic or carries an approved deviation, and the M5 exit gate (`m5_cases.py --exit-check`) runs in CI and passes. The user approved the round 7 decisions on 2026-11-17 (Q-MASK-418, Q-MASK-419 and Q-MASK-420 compat, Q-MODEL-37 fix), and every exit criterion below is met at 788b187f (task 15.6). The close-out ticked tasks 15.1 (every macOS preset built and tested with -Werror) and 15.7 (documentation, with the `gds-time-zone` setting of Q-MASK-132).

| Criterion | Result | Evidence |
|---|---|---|
| Unit, property and fuzz tests green on every leg | met at 788b187f | CI 44230386061 (788b187f, `m5-round7`): every Linux and macOS leg, GCC 11 and latest with -Werror, ASan/UBSan, TSan, fuzz (60 s per target), lavapipe, pcell-equivalence, and the lint job's M5 exit gate |
| MASK golden cases pass or carry an approved deviation | met at 788b187f | no case is deferred to M5 and `m5_cases.py --exit-check` exits 0 (lint job of CI 44230386061); MASK-OP-021 (Q-MASK-417), MASK-RT-sky130_fd_io-f01/-f09 (Q-MASK-418) and MASK-RT-gf180mcu_fd_io-f02 (Q-MODEL-37) replay under approved decisions. Local replay at 788b187f with the PDK and Magic reference data: 672 pass, 0 fail, 77 deviations, 3 skipped (the standard-cell GDS sets, replayed in CI) |
| DRC-CIF-2..7 pass | met | DRC-CIF-1..8 replay on every leg |
| GDS byte-identical to Magic apart from masked time fields | met at 788b187f | every GW case and every round trip; fix deviations MASK-GW-003 (Q-MASK-201), GW-006 (Q-MASK-209), GW-039 (Q-MASK-219), GW-005 (Q-MASK-208); golden-capture 44230393953 (verify) green |
| Every sky130, gf180mcu and IHP library GDS round-trips | met at 788b187f | Performance 44230390136 (788b187f): `gds-roundtrip` with no case deferred: sky130 8/8, sky130-io 9/9, sky130-sram 4/4, gf180mcu 32/32, gf180mcu-io 3/3, ihp 2/2, ihp-io 1/1, ihp-sram 30/30; golden-capture 44230393953 (verify) green on every capture and round-trip shard |
| Determinism covers MASK | met at 788b187f | determinism job of CI 44230386061 with `--require-area MASK` |
| M5 requirement coverage | met | 194 of 194 |
| `openspec validate --all --strict` | met | 177 passed |
| `perf.yml` green and the equivalence report reviewed | met at 788b187f | Performance 44230390136: `gds-bench`, `drc-profile`, `drc-bench`, `golden-slow` and every `gds-roundtrip` shard. Equivalence reports reviewed (task 15.6): 88 of 89 files round-trip twice (`sky130_ef_io__gpiov2_pad_wrapped.gds` uses a cell defined in another file), 3522 layer and 244 label differences between the two writes, no structure or SREF difference, the same as at 280d99c5; expected by design D19 |

## M6 — LEF/DEF and OASIS

**Capabilities:** `lef-tech-section`, `lef-read`, `lef-write`, `def-read`, `def-write`, `oasis-format`, `oasis-read`, `oasis-write`, `oasis-command`

**Deliverables**
- **LEF/DEF:** abstract views, and DEF import and export for place-and-route flows.
- **OASIS:** read and write, equivalent to the GDS path, and validated with KLayout (`strm2oas`, `strmxor`).
- **Pulled forward from M7:** the `.ext` read-and-flatten subset that `def write` calls, built to `ext-flattening-read`, `ext-flattening-hierarchy` and `ext-flattening-names` (the DEF-write net cases take Magic-written `.ext` files as inputs), and the device, antenna tie-down, substrate and active-type parts of the `extract-tech-section` reader that `lef write` and `def write` read. Both are built in M7's area layout with M7's tags, and M7 extends them (`openspec/changes/archive/2026-11-22-m6-lef-def-oasis` Open Questions 1 and 2, user decision 2026-11-18). Extraction itself stays in M7.

**Exit criteria**
- The common exit criteria.
- The LEFDEF and OASIS golden cases pass. OASIS-012, OASIS-030 and OASIS-061 run without commercial-tool inputs, under an approved deviation (Q-OASIS-2, user decision 2026-11-18).
- The 419-byte OASIS reference file is confirmed by a third-party reader.

**Status (complete, 2026-11-22; change `openspec/changes/archive/2026-11-22-m6-lef-def-oasis`, archived by the M6 close-out, PR #84; round 6 exit-round integration in PR #83).** The tech `lef` section, `lef read`/`write`/`writeall`, `def read`/`write`, the OASIS codec, `oasis read`/`write` with read-only vendor views and GDS transcoding, the `.ext` read-and-flatten subset and the desktop open of OASIS files are implemented, and every decision M6 cites is resolved (the user's decisions of 2026-11-21, G1..G5, are recorded as Q-LEFDEF-139/141/151 and Q-OASIS-14/55/56). On 2026-11-22 the user deferred MASK-OS-016 past M6 as a known Magic crash (Magic exits with SIGSEGV on it, so it cannot be captured; Q-LEFDEF-152, deferred to M13) and accepted the unit and desktop coverage of OASIS-092, which has no headless entry point (Q-OASIS-92, tasks 13.2 and 14.1). `m6_cases.py --exit-check` exits 0 and every exit criterion is met (task 17.7):

| Criterion | Result | Evidence |
|---|---|---|
| Unit, property and fuzz tests green on every leg | met | CI 44987472406 (46d90d0d): every leg, both macOS presets, ASan, TSan, fuzz and the golden replay legs |
| LEFDEF and OASIS golden cases pass or carry an approved deviation; `m6_cases.py --exit-check` has no entry deferred to M6 | met | `--exit-check` exits 0 (M6 close-out, PR #84): MASK-OS-016 (Magic SIGSEGV, capture_blocked) is deferred to M13 (Q-LEFDEF-152) and OASIS-092 is covered by unit and desktop tests (Q-OASIS-92), both user decisions of 2026-11-22. Recaptured in golden-capture 44971808830 and stable in verify 44973981552: OASIS-020 and OASIS-021-* (approved Q-OASIS-56 deviation, 45 cells) and LEFDEF-STARTUP-lef (replays). LEFDEF-128 replays and LEFDEF-232 differs only through Q-LEFDEF-1, after the message-order fix of `lef write` and `def read -annotate`. OASIS-012/030/061 carry Q-OASIS-2. Local replay: LEFDEF 116 pass, 28 deviation, 4 skip, 0 fail |
| `oasis-validate`: no `strmxor` difference, no strict warning for OASIS-051/057/060/061/062 | met | run 44987468409 (46d90d0d): 229 checks, 0 failures, labels cases included |
| 419-byte reference file confirmed (task 17.6) | met | run 44987468409: KLayout 0.30.0 reads it with no warning, `strmcmp` identical, gdstk 1.0.2 reads it and validates its signature |
| Determinism covers LEFDEF and OASIS | met | determinism job of CI 44987472406 with `--require-area LEFDEF --require-area OASIS`, every leg identical |
| M6 requirement coverage | met | 146 of 146 exact and behavioural; 208 of 208 with native |
| `check_milestone_readiness.py --milestone M7` | met | M7: ready |
| `openspec validate --all --strict` | met | 179 passed |
| `perf.yml` green, `lefdef-bench` and `oasis-bench` within baseline + 2 % | met | baselines recorded from Performance dispatch 44971811678 (m6-round6, e3ff89d0); dispatch 44976052953 (c7bfb1ee) green, every workload within its gate |
| Every result from a run at the head declared done | met | the code results are from the round-6 heads named above; the close-out (PR #84) changes only golden tooling, decisions and documentation, and its CI run is green |

## M7 — Extraction and netlisting

**Status (complete, archived 2026-11-30; change `openspec/changes/archive/2026-11-30-m7-extraction`, archived after the user approved Q-EXTRACT-47 on 2026-11-30, from the round 8 integration, PR #151 on branch `m7-round8`, which supersedes PR #143).** The user approved the round 7 items on 2026-11-29 (M7-R7-1 to M7-R7-3, Q-NETLIST-78 compat) with the desktop cancel fix (M7-R8-1) and the MODEL review of the R7 `db/paint.cpp` and `db/plane.cpp` changes (M7-R8-2, no defect). Round 8 found the root cause of sky130 sdfrbp_1's `VNB_uq0`: Magic's temporary unique pass gives a substrate label over space its own node and renames it (probe EX-P05; Q-EXTRACT-47, compat, implemented and approved 2026-11-30), so EXTRACT-PDK-sky130_fd_sc_hd now replays with only the approved probec_p_8 deviation (Q-EXTRACT-36). Ctrl-C and the Interrupt card cancel the Extract job inside the cell, and the cancelled-run capture shows it. Every row of design D25's exit evidence is met: requirement coverage 204 of 204 across the 21 capabilities, `check_milestone_readiness.py --milestone M7` ready, `m7_cases.py --exit-check` clean at 160 cases, determinism and fuzz green (CI run 46339858670), every macOS preset built and tested with -Werror. Speed (perf.yml run 46339889533, 10^9 callgrind instructions): spice-flat 1.08, spice-hier 1.55 and sim 1.35 are below Magic's count and gated at their baselines + 2 %; `extract` is 130.5 against Magic's 98.3 (1.33x) and passes the approved interim gate of 146.8 (M7-R7-2), with 'at or below Magic' kept as the target past M7; `extresist` is 49.0 under its 51.96 gate, with no Magic count (Magic segfaults on the bench block, M7-R7-1).

**Capabilities:** `extract-tech-section`, `extract-nodes-and-labels`, `extract-capacitance`, `extract-resistance-lumped`, `extract-devices`, `extract-hierarchy`, `extract-substrate`, `extract-file-format`, `extract-commands`, `ext-flattening-read`, `ext-flattening-hierarchy`, `ext-flattening-names`, `netlist-spice-options`, `netlist-spice-devices`, `netlist-spice-hierarchy`, `netlist-sim`, `netlist-extcheck`, `extresist-command`, `extresist-network`, `extresist-output`, `antenna-check`

**Deliverables**
- **Extraction:** hierarchical extraction with parasitics (including the fringe-halo model) and device recognition.
- **Netlists:** ext2spice in all five dialects, and ext2sim.
- **R-C extraction:** full R-C extraction with extresist.
- **Antenna:** antenna checks.
- **Extract tech section:** `extract-tech-section` starts from the subset that M10's 3D view writes first, in that capability's home with its tags (style, scale, units, `planeorder`, `noplaneordering`, `height`; `openspec/changes/m10-3d-view` design D5, Open Question 4, user decision 2026-11-13). M7 extends it; there is one extract reader.
- **Pulled forward to M6:** M6 builds the `.ext` read-and-flatten subset (`ext-flattening-read`, `-hierarchy`, `-names`) that `def write` calls, and the device, antenna tie-down, substrate and active-type parts of the `extract-tech-section` reader, in this milestone's area layout and with its tags (`openspec/changes/archive/2026-11-22-m6-lef-def-oasis` design D10, user decision 2026-11-18). M7 extends that code rather than replacing it; those requirements stay M7's in the coverage report.

**Exit criteria**
- The common exit criteria.
- The EXTRACT and NETLIST golden cases pass.
- `.ext` and SPICE output matches Magic's after canonicalization on the PDK standard cells.

## M8 — Schematic capture

**Goal.** Draw schematics in an editor that is compatible with xschem, using the PDKs' symbol libraries. Schematics then drive simulation and LVS.

**Status (complete, archived 2026-12-05; change `openspec/changes/archive/2026-12-05-m8-schematic`).** The user accepted Gate G1 on 2026-12-05: they confirm they are the outside process reviewer who signed the clean-room mapping table on 2026-11-20 (`docs/contributing/cleanroom.md`), and accept an agent spec-team session as the second spec reviewer of the paraphrase review, including the round-8 and round-9 reviews (`docs/decisions/m8-paraphrase-review.md`). With the round-10 integration exit table (PR #150, ci.yml 46335092964), every exit item holds (design D21, "M8 exit (2026-12-05)"). The legal counsel review of the clean-room process stays an M13 (Desktop 1.0) item. The history below is kept as it was.

**Status (2026-11-18): planned; golden capture done, implementation not started.** The 24 open SCHEM questions and D-21 were approved on 2026-11-13 (`docs/decisions/m8-decision-table.md`): xschem quirks are governed by the `xschem-compat` setting (default ON), and the specs follow a two-team clean-room process (`hefesto-licensing`). The plan is OpenSpec change `openspec/changes/archive/2026-12-05-m8-schematic`. Done: the xschem PDK data sets and the inventory (section 2), the clean-room check and pull-request template (tasks 1.3, 1.4), and the 41 SCHEM golden cases, captured from xschem 3.4.8RC with gawk in runs 44239093096 and 44239987461, with the capture-fixed texts recorded in the specs (gate G2, task 3.6). Decided 2026-11-18: Q-SCHEM-30 (fix: relative symbol references resolve against the containing schematic's folder in both modes, with a warning; SCHEM-PR-05 has an approved deviation), the Q-SCHEM-21 OFF-mode amendment (a template LF followed by `+` is kept), and the SCHEM-SIM-01/02 simulation results move to M9 (both cases deferred to M9, captures kept). Open: gate G1 needs the outside reviewer's confirmation of `docs/contributing/cleanroom.md` (task 1.1) and the second spec-team signature of the paraphrase review (task 1.2). Implementation starts after G1.

**Status (2026-11-28): in progress (implementation rounds 1 to 8).** File format, symbols and libraries (with the clean-room system symbol library), SPICE netlisting through the session environment and the `schematic`/`xschem` commands have landed with their input limits (Q-SCHEM-32, -40, -41, -42); round 4 added schematic editing (task 9.1, 9.3, most of 9.2), the read-only desktop Schematic tab with its view models (13.1, part of 13.2), `schem-bench` (14.1) and the install-root `CAD_ROOT` default (Q-SCHEM-45). Round 5 added object order and the clipboard, reload/close state clearing, interruptible netlisting, the schematic deck and launchers (11.1), the M9 deferral of the rest of simulation integration (11.2), the security sign-off of the script paths (12.1), off-UI-thread symbol resolution and the desktop panels, and 30 SCHEM golden cases replaying their file outputs. Round 6 implemented Q-SCHEM-34 to -37 (approved 2026-11-25) in both modes, embedded `embed=true` symbols on save, the PDK netlist digests on three platforms (8.6), SCHEM stdout/stderr comparison after the Q-SCHEM-46 capture filter (31 cases replayed), the Netlist button, system clipboard and `macro schematic` key table of the Schematic tab, and spec text for the net driver check and the xschem subcommands the remaining golden cases use. Round 7 recorded Q-SCHEM-52 to -54, -60 to -62, -66 and -67 (approved 2026-11-27) and implemented them: the net driver check (undriven node, open net, shorted output; exit status 10, decks still built), the system devices library as the default search path, `xschem netlist`/`get_tok`/`clear`/`instance`/`copy`/`paste`/`saveas`/`get instances|wires`, Hefesto's coded diagnostics as the decided `stderr.txt` deviation, and on the Schematic tab the hidden layout docks, zoom-scaled texts, the `tab` command and the schematic Reset table (gating macOS capture); SCHEM-PR-01/02/05, CMD-02 and SIM-02 now replay. Round 8 recorded Q-SCHEM-68 to -72 (approved 2026-11-28) and implemented them: a plain `quit` keeps exit status 10 after a failed `xschem netlist`, the editor-attached flag (interactive `xschem clear`, `saveas` and `paste` in the desktop app), the `saveas` kind word; it added `xschem descend` 1/0 and `resolved_net`, `@@<pin>` nets, scripts that set `XSCHEM_LIBRARY_PATH`, the pin drawings of schematics used as symbols, the NL-05 line-feed rules, flat-mode fields, the `snap`/`layer`/`cut`/`break`/`trim`/`attach`/`setprop selection` editing commands and the Schematic tab's field view; SCHEM-RT-05, PR-04 and SIM-03 now replay (tasks 7.1, 7.2 and 9.2 done). Open: SCHEM-NL-14 (included-subcircuit pin order, proposed Q-SCHEM-74), NL-05 and NL-23 (proposed Q-SCHEM-73), NL-21 (`top-flat.spice`), generator stderr, the DESIGN-redraw rows of the Schematic tab, and Gate G1; the M8 exit check (14.3, design D21) lists the blockers. Progress per task: `openspec/changes/archive/2026-12-05-m8-schematic/tasks.md`.

Round 9 (CMD, 2026-11-28): `xschem search`, `selected_set rect|text`, `set header_text` and `setprop rect` (with the EDIT operations `setprop box` and `setprop schematic <text>`), `schematic nets`/`net` and `schematic export svg`; `export pdf|png` and the M9 options `simulate`, `annotate`, `probe` stay open (design D21, "M8 exit table (round 9 CMD)").

Round 9 (integration, 2026-11-29, PR #146): flat-netlist root (SCHEM-NL-21 replayed), included subcircuit pin order, generator stderr, `xschem search`, the redrawn Schematic tab; still open for the exit: SCHEM-NL-05/NL-23 (proposed Q-SCHEM-73), NL-14 stdout (proposed Q-SCHEM-74), `export pdf|png`, task 13.2's canvas rows and Gate G1 (design D21, "M8 exit table (round 9 integration)").

Round 10 (integration, 2026-11-29, PR #150): Q-SCHEM-73..78 approved; 79 records SR9-2; all implemented (generator references substitute the instance tokens; SCHEM-NL-05, NL-21 and NL-23 replay, NL-14 and NL-23 carry decided deviations), `xschem select instance <index>`, `schematic deck`/`vector`, the Schematic tab's rotated texts, wire picking and drag-to-place; `export pdf|png` deferred past M8 (SR9-9). Every implementation task is done; **exit met except Gate G1** (the outside clean-room review, the user's), so `m8-schematic` is not archived (design D21, "M8 exit table (round 10 integration)").

**Capabilities:** `schematic-file-format`, `schematic-symbols-and-libraries`, `schematic-editing`, `schematic-netlisting`, `schematic-simulation-integration`, `schematic-command`

**Deliverables**
- **Files and libraries:** read and write xschem `.sch`/`.sym` files, and the PDK symbol libraries for sky130, gf180mcu and IHP. Implemented clean-room, because xschem is GPL.
- **Editing:** wires, instances, labels, buses, hierarchy and net highlighting, with desktop input.
- **Netlisting:** SPICE netlists compatible with xschem's, in simulation mode and in LVS mode.
- **Testbenches:** testbench schematics, ready for the embedded simulator in M9.

**Exit criteria**
- The common exit criteria.
- The SCHEM golden cases pass, including round trips of every PDK `.sch`/`.sym` file and netlists matching xschem's for the PDK example schematics. SCHEM-SIM-01/02 are deferred to M9 (their simulation results need the embedded simulator; decided 2026-11-18), as is SCHEM-LVS-01 (its LVS result needs the `lvs-*` capabilities; Q-SCHEM-39, decided 2026-11-22) except its `inv_1.spice` netlist output, which the M8 exit checks (`deferred_outputs`, `replay.py --milestone M8`), and SCHEM-PR-05 differs only by the approved fix Q-SCHEM-30.
- A `hefesto-security` review signs off the schematic script permission model (Q-SCHEM-25).

## M9 — LVS, simulation and advanced analog simulation → Desktop Beta

**Status (2026-11-22): plan drafted; every decision approved by the user on 2026-11-22 (G0 recorded on branch `m9-round0-decide`).**

**Status (2026-11-30): in progress (implementation rounds 1 to 5).** Round 1 landed the worker `hefesto-simd`, the engine library and the SPICE/CDL LVS reader. Round 2 adds the LVS comparison, device reduction and property matching engines (library only; the `lvs` command waits for the hierarchy, report and setup layers), SPICE and raw deck preparation, raw results, CSV and waveform measurements, bounded worker events and off-thread loads, ngspice patch 0005 (`47-hefesto2`), the task 3.3 reference runs (Q-SIM-8, Q-SIMADV-3, -4, -9 verified), the second paraphrase signature and the Desktop Beta layout cell `beta_inv` per PDK. Round 3 adds netgen setup files in a sandboxed interpreter, the hierarchical LVS flow, comp.out/comp.json reports and the `lvs` command on SPICE netlist files (headless exit status 0/1/2), the 77 authored LVS golden cases (73 captured and verified), simulation sweeps, corners and Monte Carlo run sets (library), the IHP OSDI models compiled in through per-module symbol prefixes, the lowerable job-log cap and result budget, and the schematic step of the Beta flow. Round 4 implements decisions R3-7, R3-9, R3-10 and R3-11 (spec text by the LVS spec team, code by the implementation team; 30 more LVS `comp.out`/`comp.json` outputs replay), the `sim` command with run-set options and bundled PDK model lines, the simulate/extract/LVS steps of the Beta flow (extraction and LVS match on all three PDKs), and in the desktop app the LVS status chip, non-blocking LVS runs, `LVS stale` on layout edits and replace-with-confirmation. Round 5 adds the layout and schematic name maps (`render_with_map`, `schem::NetlistResult::names`), `lvs -layout` through `ensure_extracted` and `.sch` sides netlisted in memory, the layout DUT for simulation (parasitic modes none/c/rc, case-collision renames, the net-name map, sg13g2 `mm_ok`), the schematic circuit source with `schematic simulate` and the `xschem simulate`/`raw`/`raw_read` queries, `Job::dut` and the 3D overlay feed (voltages and edge currents of a finished run), layout and device-current probes and op annotations (decisions R5-1 to R5-6). Open: the outside reviewer and the clean-room roster attestation (task 2.1), decisions R4-1 to R4-4 (R5-2 to R5-4 and R5-7 (a), (b) approved 2026-12-01; R5-4 (c) and R5-7 (a) to be re-checked against the task 3.9 captures), the SIM-NET, SIM-UI and SCHEM-SIM golden captures, measurements and statistics, model descriptor corners, schematic-driven LVS and cross-probing, the engine-enabled Beta CI leg, and the result browser and waveform screens. Progress per task: `openspec/changes/m9-lvs-simulation/tasks.md`.

**Status (2026-11-30): round 6 (LVS R2/R3 completion, branch `m9-round6`).** The LVS reader reads structural Verilog, `.sim` and legacy `.ext` (new Verilog input limits, R6-9); the comparison exposes its mismatch class partition and takes typed `equate classes` entries; series and parallel merges follow the specified topology markers; the per-pair flow, pin matching, black boxes, `-noflatten` files and proxy pins follow eight new Hefesto-authored captures (NG-HIER-10..13, NG-PIN-07..09, NG-PROP-12); 39 LVS `comp.out`/`comp.json` outputs replay. Task 8.2 is done. Open: R6-1 to R6-8 and the proposed rows R6-10 to R6-26 (decision table "Round 6"), the NG-* console streams and two-run cases (LVSCMD, round 5), the pin table of a pair that is not equivalent, and the items listed under round 4.

**Status (2026-12-01): round 8 (LVS decisions of 2026-12-01, branch `m9-round8`).** The approved rows R4-1 to R4-4, R6-1, R6-2, R6-4, R6-6, R6-7, R6-8, R6-14 and R6-25 are implemented, with the OFF halves of R6-3, R6-5 and R6-28: setup files read netlists and libraries (`readnet`/`readlib`) through the sandbox, at most 256 per evaluation, `cells` prints netgen's form, `-current` is the cell read last, zero-valued port shorts follow netgen per circuit, `-noflatten` patterns follow R6-8 and the pin-name pass is linear. 25 new NG-* cases were captured (golden-capture runs 46793954631 and 46797821327). Proposed rows R8-1 to R8-11 await the user; the ON halves of R6-3, R6-5 and R6-28 wait for the next captures (P8-1 to P8-4). Fix pass (2026-12-02): R8-1 to R8-11 are approved; R6-28 ON is implemented from NG-REP-08 (a series chain counts once in both modes); R8-14 limits a Verilog read to 65536 generate-loop iterations; R8-13 (pin doubling for device-less cells on every matching path) is proposed.
**Status (2026-12-02): round 7 (simulation completion, branch `m9-round7`).** Bundled PDK model descriptors (sky130A/B, gf180mcuC/D, sg13g2) with one `set ngbehavior=` per job; deck files resolve through `$PDK_ROOT`/`$PDKPATH`, the model folder and the project folder; `job.json` with every stored job; `hefesto-cli` waits for queued jobs. A layout DUT in mode `rc` maps the rnodes of nets `extresist` split, names nets on their layer and measures each resistor's width, so the 3D current-density overlay works on a real layout run. Schematic simulation adds operating-point annotation, `schematic probe`, embedded graphs, raw write and pin-level schematic-to-layout cross-probing. The 53 SIM and the SCHEM-SIM result cases are captured (verify run 46809518871); they replay as deferred until the `sim` command writes the compared outputs. Open: the SIMADV cases (15.x), the desktop viewer (17.2), and the proposed rows R7-SIMLAYOUT-1..5, R7-SIMCORE-1..8, R7-SCHEMSIM-1..6 and R7-GOLDEN-1..3 (decision table "Round 7").
**Status (2026-12-02): round 9 (LVS end to end, branch `m9-round9-lvs`).** `lvs probe` cross-probes a result to the layout and the schematic (task 12.3 done); `hefesto-cli --netgen` is a netgen-style console; `schematic lvs` runs LVS from the schematic tab with the PDK's netgen setup and cross-probes back; the desktop LVS chip opens a result browser card whose rows highlight their places, and the Schematic tab has Run LVS (the LVS-Browser board was signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: the built chip and result browser compared with the board after a matching and a mismatching `lvs -layout` run of sky130A `inv_1`); a probe from the browser then marks the result stale until SO-1 (A) lands, recorded in `docs/design/m9-ui-conformance.md`); R8-3 is implemented with netgen-compat ON for series-chain partners (capture P8-4), R8-13 approved; the Beta flow checks an LVS match and a broken inverter's mismatch with its cross-probe points on sky130, gf180mcu and IHP (new `beta-e2e` CI job). Round-9 rows R9-CORE-1, R9-CMD-1..5, R9-SCHEM-1..4 and R9-SHELL-1..3 are approved under the standing rule. Still open: the NG console stdout (12.1), the SCHEM-LVS-01 pin-row order (16.3), the Waveforms half of the desktop (17.x), and the post-layout Beta run (20.2).
**Status (2026-12-05): round 10, Beta exit (branch `m9-round10-beta-exit`).** The Beta chain gains the post-layout step: the drawn `beta_inv` with `rc` parasitics in the FO4 testbench, `tpd` within 30 % of the schematic run (sky130 and gf180mcu pass; IHP needs the compiled-in PSP103 OSDI models in that job), and `beta-e2e` runs the whole chain on an engine-enabled build on Linux x86_64 and macOS arm64. The security review is done (agent reviewer outside both LVS teams) with four worker-confinement fixes; `lvs-bench` and `sim-bench` run in `perf.yml`; the M9 exit table is in the change's design. Rows R10-BETA-1/2, R10-SEC-1..5 and R10-PERF-1/2 are approved under the standing rule. Still with the user: the legal review of the ngspice linking (D-28), the clean-room roster and outside reviewer (2.1), and the Desktop Beta sign-off (20.5, with live Linux X11/Wayland input and Orca).
**Status (2026-12-06): round 10 integrated (branch `m9-round10`, PR #190).** Besides the Beta-exit work above: the `--netgen` console prints netgen's console texts for lvs/hier and lvs/report and keeps netgen's session database with netgen-compat ON (R10-LVS-5); R6-5 (A) ON makes NG-RED-04/-08 replay exactly and NG-RED-07 replays under the 1.0 % value tolerance (R10-BETA-2); `sim meas|spec|stats` (measurements, `.meas` import, specs, statistics, yield, Cpk, histograms, correlation, export) and the 40 M9 SIMADV golden cases captured and verified; the desktop Waveforms tab (traces of live, stored and imported jobs, cursors with deltas, complex modes, cross-probe to layout and schematic nets, the Simulate button and testbench panel) with its board; the desktop session starts simulation workers (task 5.3); `UndoLog::changes_cell_since` keeps a browser probe from marking LVS stale (12.4). Rows R10-LVS-2/4/5/6, Q-LVS-37, R10-SIM-1..9, R10-SCHEM-1/2 and R10-SHELL-1..3 are approved under the standing rules. Still open for the exit: the netgen top-level console commands (D-34 import) and the remaining NG console texts, the SIM/SIMADV engine replay leg results, the run-set/corner/MC/yield views, the flat50k LVS and single-run simulation performance gates, the IHP OSDI Beta run, and the user's items (2.1, the legal review, 20.5).
**Status (2026-12-22): exit review on main after PR #190 (506556ca7): not exited.** Met: unit, sanitizer, 60 s fuzz and cross-platform determinism legs (`ci.yml` run 50971773249), the engine-boundary, clean-room and notices checks, the security sign-off, `openspec validate --all --strict`, 76 of 76 exact/behavioral requirements, SCHEM-LVS-01 (Q-SCHEM-82), the `sim-bench` gates on the Linux runner (Performance run 50971058179) and the docs (task 20.3 done). Open for the exit (design "M9 exit table"): 63 LVS and 77 SIM/SIMADV golden deferrals (netgen top-level console commands, pin tables of unequal pairs, SIM/SIMADV/SCHEM-SIM replays with the engine), the IHP Beta simulate/postlayout steps (OSDI models in `beta-e2e`), `flat50k` (5.09 x netgen), the sim-bench baseline files, the run-set/corner/MC/yield views, `CORE-NOTIMPL-009` (`sim opt`), a green nightly fuzz run, and the user's items: the legal review (D-28), the clean-room roster and outside reviewer (2.1) and the Desktop Beta sign-off with Linux X11/Wayland input and Orca (20.5).
**Status (2026-12-22): round 11 (branch `m9-round11`, PR #215): not exited.** Landed: netgen's top-level commands at the `--netgen` console (26 more NG cases replay; local LVS replay 76 pass, 37 deviation, 0 fail); the SIM/SIMADV Hefesto sides write their compared files (engine leg, local replay after the integration: SIM and SIMADV 55 pass, 0 fail, 38 deviations left with reasons; the 12 re-authored cases captured in golden-capture run 51168898394); the run-set, corner, Monte Carlo and yield views, `views.json`, live traces and the viewer commands; the sg13g2 OSDI modules in `beta-e2e` (24 of 24 Beta steps on Linux and macOS); `bench/sim/baselines/linux-runner.json`; `CORE-NOTIMPL-009` retired (`sim opt` answers `SIM-CMD-016`); all 98 fuzz targets run 10 minutes each with two findings fixed. Still open: NG pin tables of unequal pairs and the interactive console comparison commands, SCHEM-SIM replay, `flat50k`, the scheduled nightly fuzz (PR #204's sharding), and the user's items (20.1, 2.1, 20.5).
**Status (2026-12-25): round 12 (branch `m9-round12`): not exited.** `flat50k` LVS refinement: same partitions and outputs in 7.6 x fewer instructions on the M3 Pro (1 574.6e9 to 206.1e9); on the x86_64 runner 264.1e9 against netgen's 360.5e9 (0.73 x, Performance run 51812324094), so the `flat50k` gate is met and 19.1 is done. Still open: NG pin tables of unequal pairs and the interactive console comparison commands, SCHEM-SIM replay, the scheduled nightly fuzz (PR #204's sharding), and the user's items (20.1, 2.1, 20.5).
- The plan is OpenSpec change [`openspec/changes/m9-lvs-simulation`](../openspec/changes/m9-lvs-simulation/README.md).
- Its decisions are in [`docs/decisions/m9-decision-table.md`](decisions/m9-decision-table.md). They cover:
  - the 34 entries that `check_milestone_readiness.py --milestone M9` reports as blocking;
  - Q-SIM-1 and the rest of Q-SIMADV-5;
  - audit decisions D-22 to D-28;
  - 18 entries the plan proposes (Q-LVS-30 to -36, Q-SIM-20 to -28, Q-SIMADV-13, Q-SCHEM-39);
  - four planning questions.
- Recommended direction:
  - LVS is clean-room under a two-team process (Q-LVS-30).
  - ngspice runs in the worker `hefesto-simd`, which alone loads a shared `libngspice-hefesto`. That worker is the licence and crash boundary on desktop (Q-SIM-20, -21).
  - D-28 is split: the desktop part is decided in M9, the iPad part before M14 (Q-SIM-26).
  - Desktop Beta is signed off on one inverter flow per PDK (Q-SIM-27).
- Implementation starts after gate G0. The four verify rows (Q-SIM-8, Q-SIMADV-3, -4, -9) are approved as conditional rules; their `Verified` lines come from task 3.3.

**Capabilities:** `lvs-netlist-input`, `lvs-setup-file`, `lvs-comparison-algorithm`, `lvs-device-reduction`, `lvs-property-matching`, `lvs-hierarchy`, `lvs-reports`, `lvs-command`, `simulation-engine-embedding`, `simulation-netlist-preparation`, `simulation-analyses-and-results`, `simulation-ui-and-crossprobe`, `simulation-command`, `simulation-sweeps`, `simulation-corners`, `simulation-monte-carlo`, `simulation-measurements-and-statistics`

**Deliverables**
- **LVS:** built-in LVS compatible with netgen, implemented clean-room from the specs. Reports in `comp.out` and JSON formats, and cross-probing between the report and the layout.
- **Simulation:** embedded ngspice in a worker process, a waveform viewer, and probing from the layout.
- **Schematic simulation results (from M8):** the golden cases SCHEM-SIM-01 (IHP `dc_lv_nmos.sch` simulation results) and SCHEM-SIM-02 (sky130 `test_inv.sch` operating-point annotation), deferred from M8 on 2026-11-18, pass.
- **Schematic simulation integration (from M8, `m8-schematic` design D13):** running the schematic deck (`schem::build_deck`, its validation hand-off and capture points), operating-point annotation, embedded graphs, waveform and schematic-to-layout cross-probing, the schematic-driven LVS command and results interchange with xschem (`schematic-simulation-integration`).
- **Advanced analog simulation:** sweeps, corner matrix, Monte Carlo and mismatch with reproducible seeds, measurements, specs and yield statistics.

**Desktop Beta:** the complete flow (schematic → simulation → layout → DRC → GDS → extraction → LVS → post-layout simulation) on Linux and macOS.

**Moved from the Desktop Alpha (user decision 2026-12-05):** the Beta sign-off (task 20.5) also checks live mouse, keyboard and trackpad input on Linux under X11 and Wayland, and Orca on Linux.

**Early de-risking:** legal review of how ngspice's LGPL (KLU, numparam) and MPL (OSDI) parts are linked. This must be decided before M14 (Q-SIM). The desktop linking question (Q-SIM-20: a replaceable shared `libngspice-hefesto` loaded only by the sandboxed worker `hefesto-simd`) was decided in M9 round R0 on 2026-11-22 and goes through the same legal review before the Desktop Beta; the iPadOS deadline (before M14) is unchanged (Q-SIM-26, D-28).

## M10 — 3D, plotting, diff, routing, EM/IR, digital flow

**Status (2026-11-30): 3D view phase 1 complete and the phase 2 features landed (exit check 14.2 met 2026-11-30); phase 3 started 2026-11-28 (round 7: overlay framework, capacitance and resistance overlays from `.ext`/`.res.ext`, M9 field-data interface; round 8: current density bound to a finished M9 run, which shows a notice until M9's overlay feed lands) (change `openspec/changes/m10-3d-view`; rounds 3 to 7 merged, round 8 in review in PR #152, the archive held for the "Detach view" review); plotting and routing are planned (below); collaboration and diff (`openspec/changes/m10-diff-collab`) and reliability (`openspec/changes/m10-reliability`) are planned (2026-12-25, below).**
- P1 (layout-layer 3D view, `wind3d` and Magic's 3D commands, the desktop 3D tab, picking and net highlighting) meets its exit criteria (design D19): `view-3d` and `hefesto-3d-visualization` P1 requirements covered 7 of 7, MISC-3D-01..16 replay (MISC-3D-11 is the documented Q-MISC-73 deviation), the 3D tab works on Linux (X11, Wayland) and macOS, and 1M rectangles draw at about 46 fps at level 1 on the M3 Pro (gate ≥ 30 fps).
- Round 4 (2026-11-24, branch `m10-3d-round4`): the desktop 3D tab uses the board look in both modes (Q-MISC-84) with non-conducting area layers ghosted by default (Q-MISC-85); tilted views no longer show the stack from below; bottom toolbar strip added (tasks 16.1-16.10).
- Round 5 (2026-11-25, branch `m10-3d-round5`): P1 leftovers done (accessibility pass, floating toolbar, fit at 1280 px, Release frame rates on the M3 Pro); P2 started: mask-layer source in the core and the desktop tab, cross-sections with the clipping plane and the A–A′ panel, `export3d` (glTF, GLB, STL; byte-identical digests on Linux x86_64, Linux aarch64 and macOS arm64), the board's substrate slab (tasks 9.6, 10.1-10.3, 11.1-11.5, 12.5, 13.3, 16.11).
- Round 6 (2026-11-26, branch `m10-3d-round6`): decisions of 2026-11-25 and 2026-11-26 recorded (Q-MISC-86..89); P2 finished: mask-layer net overlay (10.4), "Span connected layers" as window state so `export3d` exports spanned, mask generation errors once per build with magic-compat ON, the mask-layer board view in proportion with magic-compat ON, coplanar faces drawn without z-fighting, the Export format menu, "Detach view" (the "Open in separate window" item), the round's accessibility pass; P2 features landed, exit check 14.2 pending ("Detach view" was reviewed on the user's M3 Pro by delegation on 2026-12-04 and not signed off: the detached window opens behind the main window (re-checked after PR #177: it is now the key window and closing it returns the keyboard, but it still opens behind; on the PR #179 build it opened in front in 11 of 12 presses, with one first-press miss, so it is still not signed off), see `docs/design/m10-3d-ui-conformance.md` round 6 and the idle-machine 13.2 run is outstanding).
- Round 8 (2026-11-30, branch `m10-3d-p3-round2`): P2 exit check met (task 14.2): `view-3d` and `hefesto-3d-visualization` requirements covered 13 of 13, with tests added for the `view-3d` scenarios "No defaults with noplaneordering", "Tall window" and "Abutting cells leave no inner faces"; export determinism green on Linux x86_64, Linux aarch64 and macOS arm64; cgltf notice present. P3: current density bound against M9's field-data interface; SIMPROBE's `OverlayFeed` is still a stub and the `reliability-visualization` producers are not started, so the current-density overlay (bound to the session's latest finished run, legend naming the run, Dataset stepper; CI window capture with a fixture source) shows a notice until they land. Q-MISC-94/95 approved and recorded with F1; Q-MISC-115..117 proposed. The 3D part of the M10 exit (14.3) waits for them, for "Touch orbit" to be listed as deferred to M14 in the coverage report, and for the user's review of "Detach view".
- Task 15.4 pass (2026-12-01, branch `m10-3d-15-4`, after M9 R5): the current-density overlay is tested end to end on a real M9 job of a small cell (NL-RES-01 `wire`, mode `rc`, replayed ngspice result), and only runs whose DUT is the rendered cell are bound. 15.4 stays open. The real run has no linear density, because the layout netlister writes no `w=` on `extresist` resistors. Its rnodes are mapped as nets with point-taken layout names. Both are M9 task 14.2 open items. The IR-drop and EM producers are not started.
- Open: P3 overlays (15.x, after M7 extraction and M9 results), the M1 and reference-hardware frame-rate runs (follow-ups of task 13.2, which is done for the M3 Pro gate), the 64 B/rect memory target (kept at the 170 B/rect gate, decision M2).
- Next: P3 (overlays) after M7 extraction and M9 results.

**Plotting and routing (2026-12-03): round 0 (with the R1 tasks) merged in PR #131, round 2 in PR #149, round 3 in PR #158, round 4 in PR #164; round 5 (maze-route performance, the agent route, desktop jobs, the PNM height) in PR #172 (change `openspec/changes/m10-plot-route`, decision table `docs/decisions/m10-plot-route-decision-table.md`).**
- Round 0 (2026-11-26, branch `m10-plot-route-round0`): gate G0 passed (all 43 decisions approved 2026-11-25 and recorded; the spec deltas synced into `openspec/specs`); the `plot` and `route` core areas, contract headers and CORE-NOTIMPL-010 stubs, with `plot`, `iroute`, `*iroute` and `*mzroute` registered; the technology `plot` and `mzrouter` sections are read and the maze-router styles derived (including the derived `irouter` style with magic-compat off); golden cases MISC-PLOT-01..20 and LEG-MZ-01..31 authored and captured from Magic, with Q-LEGACY-40 verified as replicate and Q-LEGACY-44 as compat (tasks 1, 2.1-2.7, 3.1, 4.1-4.3, 9.1-9.3).
- Round 2 (2026-11-29, branch `m10-plot-route-round2`): `plot postscript`, `plot pnm`, `plot svg` and `plot parameters` work (PostScript and PNM byte-identical to the Magic captures on macOS arm64; atomic output files); view export to SVG and PNG (`display/export`); the maze-router engine `route::maze::route` (engine-level replay of 14 LEG-MZ cases); `iroute` dispatch, help and parameter subcommands (`iroute route` is R3). Golden replay: MISC-PLOT-01, -02, -04, -06..10, -14, -15, -18..20 and LEG-MZ-21, -23, -27 pass; MISC-PLOT-03, -05, -11, -13, -17 and LEG-MZ-01, -09, -22, -30 are documented deviations; MISC-PLOT-12 (Q-MISC-114) and -16 (LEF console lines) stay deferred. Tasks 5.1-5.3, 6.1-6.3, 7.1, 7.2, 8.1, 8.2, 10.1-10.6 and 11.1 done; the rows Q-MISC-100..103, -105..108, -110, -111, -113, -114 and Q-LEGACY-110..113, -120 were approved by the user on 2026-11-30 with the recommended options (with the SVG 1.1 change); the MISC-PLOT-12 re-authoring of Q-MISC-114 (a) is task 8.4 of a later round.
- Round 3 (2026-12-01, branch `m10-plot-route-round3`): `iroute route` and the bare `iroute` (options, endpoints, prompt host, `-timeout` on a per-command cancel token, results, verbosity-2 statistics), `*iroute` and `*mzroute`, the leading `:` of sourced scripts with magic-compat OFF (Q-LEGACY-44); `mazeroute` in `tools/` (TOOLS-MAZE-001 retired, SCRIPT-AUX-02 replays); `plot svg` with the bundled 7bit styles and the window's pixel size, rotated font-label text in the SVG export; MISC-PLOT-12 re-authored and recaptured at 512 x 484 (hefesto-cli's first `-d XR` window follows the chrome defaults); MISC-PLOT-14..16 and -18 replay; the CI-only `plot-validate` mode; Export Image and Maze Helper design boards (signed off 2026-12-04 by the user, delegated; checked on the user's M3 Pro against the built dialog and panel). Tasks 2.8, 7.3, 8.3, 8.4, 11.2-11.4 and 12.1 done. Golden replay: LEG-MZ-03..08, -12..14, -16..21, -23, -24, -28, -29, -33 pass; LEG-MZ-10, -11, -15, -31 are documented deviations; LEG-MZ-25, -26 (maze engine) and -02, -32 (mzrouter section) stay deferred. Proposed rows Q-LEGACY-121, -123..127, Q-MISC-120, -121 and Q-SCRIPT-60, -61, -63 await the user; Q-LEGACY-122 and Q-SCRIPT-62 are resource limits approved under the standing rule.
- Round 4 (2026-12-02, exit workstream on branch `m10-plot-route-round4-exit`): decision hygiene (every plot/route row approved by the user carries its `Status:` and `Resolution:` lines; the stale "pending" and "for sign-off" wording of Q-MISC-57, Q-LEGACY-45, -106, -107 and the round-3 PLOT-EXPORT rows removed); `docs/contributing/plot-route.md` (areas and owners, the `magic-cairo` variant, the D20 fuzz targets, the Lanczos table generator); the `plot::not_implemented` stub removed (no plot/ path reports CORE-NOTIMPL-010). The exit table below is filled where it can be checked on this branch; the rows that depend on the round's other workstreams (MZFIX: LEG-MZ-02, -25, -26, -32; SHELL: 13.2, 13.3; PERF: 14.1, 14.2) wait for the round merge. Task 15.4 ticks at the round integration, after the merged branch's CI and perf runs.
- Round 4 integration (2026-12-02, PR #164): the four workstreams merged; LEG-MZ-02 replays and LEG-MZ-25, -26, -32 are documented deviations on the three platforms (CI 46882910386); the walled-in destination no longer hangs (proposed Q-LEGACY-130); File > Export Image… and the maze helper panel (13.2 done; 13.3: the macOS manual run was made 2026-12-04 by delegation on the user's M3 Pro and found a Verify false failure and a panel layout gap, recorded in `docs/design/m10-plot-route-ui-conformance.md`; the re-run after PR #177 passes on macOS; the Linux run is open); CORE-NOTIMPL-010 retired; the plot stream buffered and the PS paint lines formatted with `to_chars`, so `plot postscript` meets its gate (0.90 x Magic). Open: the maze-route gate (14.2: 1.15-1.44 x Magic, the agent route does not finish), so 15.4 stays open; the 13.1 sign-off and 13.3 manual runs are the user's. Proposed rows Q-LEGACY-130, -138, -139, -140 and Q-SCRIPT-70 await the user; Q-SCRIPT-71 is approved under the standing rule.
- Round 5 (2026-12-03, PR #172): the maze engine meets Magic's instruction count (hinted strip-plane lookups, skipped no-op blockage paints, a flat point hash: routed LEG-MZ cases 0.53-0.98x, `mazeroute` 0.97x; baselines recorded, the instruction gate re-armed); the sky130A agent route finishes (Q-LEGACY-146: layers of pitch 0 no longer set the bounds increment; Q-LEGACY-147: the derived style's window scales with the pitch; about 1 s and 87 MiB of search memory on the runner; its perf step gates again); `plot pnm` sizes images as Magic (the DRC check plane, Q-MISC-136, -137; MISC-PLOT-21); Export Image's Stop and the maze helper's Interrupt take a click during a run (`PlotRouteJobHost`). The 2 s agent-route run on the M3 Pro is met (2026-12-04, 0.663 s minimum, 0.677 s median, 97.4 MiB search memory; 14.2 ticked). Open: the 13.1 sign-off and 13.3 manual runs (user), then 15.4 and the archive.
- Scope: `plot-output` (PostScript and PNM byte-identical to Magic, Hefesto's SVG), view export to SVG and PNG in `hefesto-rendering` (D-37, D-38), `router-maze` and `router-maze-iroute` (a session-scoped engine the M11 agent can call), and `mazeroute` deferred from M4 (Q-SCRIPT-30).
- Gate G0: 19 blocking entries for these capabilities, D-37 and D-38, and 22 new entries (Q-MISC-48..55, Q-LEGACY-37..49, Q-LEGACY-54). Golden cases MISC-PLOT-01..20 and LEG-MZ-01..31 are captured before implementation.
- Collaboration and diff and the reliability capabilities have their own changes, planned 2026-12-25 (below). The digital flow has its own change (below).

**Plotting and routing exit table (design D24; task 15.4).** Status on 2026-12-02 at the merged round-4 branch `m10-plot-route-round4` (PR #164, a626e9cc; CI 46882910386, Performance 46882904230).

| D24 item | Status | Evidence (run id or command) |
|---|---|---|
| Coverage: `plot-output` (exact, behavioral) | met: 13 of 13 | `check_requirement_coverage.py --capability plot-output` |
| Coverage: `router-maze` (exact, behavioral) | met: 19 of 19 | `check_requirement_coverage.py --capability router-maze` |
| Coverage: `router-maze-iroute` (exact, behavioral) | met: 9 of 9 | `check_requirement_coverage.py --capability router-maze-iroute` |
| Coverage: `hefesto-rendering` "View export to SVG and PNG" | met | `tests/unit/display/export/` (`--classes exact,behavioral,native`) |
| Coverage: `scripting-auxiliary-tools` "Netlist maze-routing script" | met | `tests/unit/tools/mazeroute_test.cpp`, SCRIPT-AUX-02 |
| Coverage: `hefesto-performance` "Plot and maze-route throughput" | partial: the requirement is native; its tests are the Python bench tests (`bench/plot/tests`, `bench/route/tests`), which `check_requirement_coverage.py` does not scan; the plot half is met (14.1), the maze-route half is not (14.2) | Performance 46882904230 |
| Coverage: `plot-output` "Plot export from the desktop" (native) | met as view-model scenarios (9 tests; desktop legs green); the dialog's Stop cannot take a click during a run (tasks.md 13.2, open SHELL item) | `tests/unit/shell/plot_export_model_test.cpp`; CI 46882910386 |
| Goldens MISC-PLOT-01..20 on Linux x86_64, Linux aarch64, macOS arm64 | met on main: every case replays or is a documented deviation with an approved decision (MISC-PLOT-03, -05, -11, -13, -17) | CI 46793543061 (main b5ef83c3f) |
| Goldens LEG-MZ-01..33 on the three platforms | met: no case is deferred; LEG-MZ-02 replays; LEG-MZ-25, -26 (Q-LEGACY-113, -130) and -32 (Q-TECH-10) joined the documented deviations (LEG-MZ-01, -09, -10, -11, -15, -22, -30, -31) | CI 46882910386 (linux-x64, linux-arm64, macos-arm64 golden replay); `tests/golden/deviations.toml` |
| Golden SCRIPT-AUX-02 on the three platforms | met (replays; deferral removed in round 3) | CI 46793543061 |
| Both-mode tests for every D5 branch point (12 rows) | met: one test per `magic-compat` setting for Q-MISC-41, -43, -55; Q-LEGACY-33, -37, -42, -43, -44, -45, -85, -87, -89 | `tests/unit/plot/{ps,io}/`, `tests/unit/route/{tech,maze,iroute}/`, `tests/unit/ui/source_line_prefix_test.cpp` |
| Fuzz targets of D20, 10 minutes each | met: all five ran 600 s with no finding (`fuzz_plot_section` 313,736 runs, `fuzz_pnm_cmap_dstyle` 41,219,304, `fuzz_mzrouter_section` 3,499,971, `fuzz_iroute_commands` 41,138, `fuzz_maze_route` 22,488); the run as a whole was cancelled at the 150-minute job limit, because 49 targets no longer fit four shards | fuzz-nightly 46808719342 (this branch at 54846dd3, 600 s per target) |
| `plot-validate` | met: Ghostscript renders every captured and replayed MISC-PLOT PostScript file (MISC-PLOT-03's Magic `c.ps` is the expected Q-MISC-42 error) and resvg every replayed SVG | golden-capture 46808722959 (round 4), 47089817645 (round 5 merged branch) |
| PERF gates of D21 (`plot-bench`, `route-bench`, agent route on the M3 Pro) | round 5: plot-bench met (`plot postscript` 0.90 x Magic; `plot pnm` 0.67 x at Magic's 4000 x 796 size, baseline re-recorded; memory within the gate); route-bench met (routed cases 0.53-0.98 x Magic, `mazeroute` 0.97 x, baselines recorded); agent route finishes on the runner (about 1 s, search memory 97.4 MiB (Performance 47128291395, 54ea4993, after the point-table account fix)); **met: agent route on the M3 Pro, route minimum 0.663 s, median 0.677 s over 9 runs, search memory 97.4 MiB (gate 2 s, under 256 MiB; load average about 9.4-10.7, other builds running), run on the user's M3 Pro by delegation of 2026-12-04 at dc857f0c** | Performance 47100058940 (PR #172, 5e4888f1; route and plot jobs passed, the run cancelled by the next push); M3 Pro run 2026-12-04 (dc857f0c, `route_bench.py --workload agent-route --repeat 9`); tasks.md 14.1, 14.2 |
| `TOOLS-MAZE-001` retired | met: only the retired table row (never reused) and comments remain | `src/core/src/tools/codes.cpp` |
| `CORE-NOTIMPL-010` retired | met: `plot::not_implemented` and `route::not_implemented` removed, the row reads "Retired in M10, never reused" and `kPlotRouteNotImplemented` is gone | `grep -rn kPlotRouteNotImplemented src` (no hit) |
| M4 deferral and UI-G-005's M10 names removed | met (round 3) | `scripts/check_requirement_coverage.py` `DEFERRED`; `tests/golden/deviations.toml` UI-G-005 |
| `THIRD_PARTY_NOTICES.md` and `check_third_party_notices.py` | met: 0 problems | `python3 scripts/check_third_party_notices.py` |
| `openspec validate --all --strict` | met: 178 passed | local run 2026-12-02 |
| Roadmap status and CHANGELOG | met for round 5 | this section; CHANGELOG "M10: plotting and routing, round 5" |

**Digital flow (2026-12-16): rounds 1 and 2 integrated (change `openspec/changes/m10-digital-flow`); round 3 integrated in PR #197; round 4 (the remaining exit rows) next.**
- Scope: `digital-flow-block-import`, `digital-flow-run`, `digital-flow-results`, `digital-flow-mixed-signal` (desktop-only, P-17). With M12's legacy routers removed (PR #173), this is Hefesto's place-and-route path: Yosys and OpenROAD through LibreLane 3.0.17, which the user installs (Q-DIGITAL-9).
- Gate G0: Q-DIGITAL-2..10 resolved and Q-DIGITAL-11..35 raised and resolved, all approved 2026-12-03 under the standing rule; the living specs amended (eight requirements added, seventeen amended).
- Rounds: R1 block import and placement with halo and supply hookup (no LibreLane needed), golden authoring, Magic/netgen captures and the CI-only `librelane-fixtures` job; R2 configuration editor, launch, progress, cancellation; R3 results, extraction and LVS with black-boxed blocks, macro export; R4 live CI cases, performance, exit (design D1, D20).
- Round 1, golden (tasks 6.1–6.3): `docs/decisions/m10-digital-flow-decision-table.md`; the 64 DF cases authored by `tools/golden/authoring/digital_cases.py` (20 hand-oracle cases replayed by `tools/golden/digital_replay.py` once the `block` command exists); the `digital-json` comparator; gate G1-MAGIC met (DF-IMP-16, -17, DF-MS-12..14 captured from Magic and netgen and verified); `[tools.librelane]` pinned by image digest and the `librelane-fixtures` job (spm and spm-user_project_wrapper on sky130A, variable catalogue and step lists; gate G1-LL through its capture PR).
- Round 1 (integration, 2026-12-04): the `digital` core area with the DIGITAL-* codes and CORE-NOTIMPL-012; the `block` command (store, import from `final/`, `MACROS` and loose files, consistency checks 1–5, full and abstract representations, pin mapping, shared subcells and PDK checks, update, detach, attachments, DEF inspection, place, halo, supply map/check/strap, `PDN_MACRO_CONNECTIONS`) and `hefesto-cli --block-import`; hooks H1–H5 (cell resolver list, `.mag` save skip, read-only refusal text, GDS pre-write validators, DRC supplementary findings); three fuzz targets; the Digital menu and the block view models (screens in a later round); the DigitalBlocks board (sign-off is the user's); Q-DIGITAL-36..54 approved 2026-12-04. The 9 hand-oracle DIGITAL cases replay through `hefesto-cli` (`golden-digital.replay`). G1-LL met (capture PR #176 merged into the round). Open: the DF-IMP-01 oracle on the LibreLane fixture, the Raven screens and main-window wiring, DF-MS-13 deferred to round 3.
- Round 2 (integration, 2026-12-05): CONFIG (span-keeping JSON and YAML readers, `ConfigDocument`, the variable catalogue, `flow design new`, `flow config get|set`, `flow macro add`; tasks 8.1–8.4), RUN (installations, PDK selection, login environment, `build_launch`, the POSIX `FlowProcessHost`, watcher and progress, status, cancellation and resume, run management, `hefesto-run.json`, consent and isolation, `flow install|run|resume|cancel|status|runs|keep|label|delete|cleanup`, `hefesto-cli --flow-run`; the scripted fake `librelane`; tasks 4.1, 6.4, 9.1–9.3, 9.5–9.10), RESULTS-MIXED (run results, metrics and gates, the paged log viewer, DRC/antenna/LVS report readers and layout mapping, run comparison, `flow results|report|compare|open`, `hefesto-cli --flow-results`, LVS with black boxes, schematic symbols, pre-export checks, the macro package and `hefesto-cli --macro-export`; tasks 11.1–11.9, 12.2–12.7) and SHELL (the Blocks, Import Block, Place Block and Supply windows wired in the main window, the flow and runs view models, the DigitalFlowRun and DigitalResults boards; tasks 7.1 sign-off, 10.1–10.3, 13.1, 13.2), plus the core adapters of the configuration and results services. Q-DIGITAL-57..73, -77..84 and -89..94 approved 2026-12-05 under the standing rule. Every flow subcommand is landed; DF-RUN-01..13, DF-RES-01, -14 and DF-MS-07 replay through `hefesto-cli` (DF-RUN cases against the fake). Open: the fuzz-nightly 10-minute runs (8.5, 9.11, 11.10), the Linux POSIX host leg (9.4), the run adapter and the run/results screens (10.4, 13.3), 13.4 (with M9's LVS screens), 12.1, and the round-4 live cases and performance gates.
- Round 3 (integration, 2026-12-16, PR #197): CORE (hook H6: supply maps follow instance renames and deletes in the same undo step and are pruned at load; `block extraction` and DF-MS-04; `HEFESTO_BLOCK_OF`; streaming attachment hash; `fuzz_digital_commands`; `CORE-NOTIMPL-012` retired; tasks 4.8, 5.3, 12.1, 14.3, 16.3), SHELL (the flow run adapter and the Flow Designs, Installations, Run and progress windows; the Runs window's Logs, Violations and Compare tabs; Export Macro; Reveal file, Open DEF view, supply picks; Digital window commands; tasks 13.3 and the code of 7.2, 7.3, 10.4, 13.4), PERFLIVE (`bench/digital` and the `digital-bench` job; the live cases DF-RUN-15 and DF-MS-09 green; DF-IMP-16/-17 on the real spm fixture; tasks 6.5, 15.1) and DOCS (tasks 16.1, 16.2, this exit table). Q-DIGITAL-97..103, -105..110 and -113..118 approved 2026-12-15. The integration made clearing a cell linear (the D18 switch to abstract was quadratic). The gds write instruction gate passes after the round 3 GDS writer fix (perf.yml 50034366147). Open: the fuzz-nightly shard count and a green nightly run (14.4), a desktop smoke that renders the progress view (10.4), the MODEL owner's review of hook H7, the LVS panel evidence line (after M9's PR #190), the GUI checks against the boards and the user's manual runs and M3 Pro numbers.

Digital-flow exit table (design D20; "pending round 3 integration" rows are filled by the round 3 pull request with its run ids):

| D20 item | Status | Evidence |
|---|---|---|
| Coverage of the four capabilities | met: 57 of 57 tested requirements (58 in total; "LibreLane mechanisms (informative)" is informative and needs no test) | `check_requirement_coverage.py --capability <each> --classes exact,behavioral,native`, 2026-12-15 on main ddc3633fb |
| Goldens DF-IMP, DF-RUN, DF-RES, DF-MS replay on Linux x86_64, Linux aarch64, macOS arm64, none deferred | met for the replayed cases: 62 of 64 authored with a reference (DF-MS-04 added in round 3 as a hand oracle against DF-MS-12's Magic capture; DF-IMP-16/-17 re-captured on the real spm fixture, three identical captures); DF-RUN-15 and DF-MS-09 are the live cases (row below); `golden-digital.replay` passed on every Linux and macOS leg of the round 3 PR | `tests/golden/DIGITAL/cases/*/digital.toml`; captures 49732149068, 49732153955, 49732158371; CI run 49799273822 (PR #197) |
| Live cases DF-RUN-15, DF-MS-09 green with LibreLane 3.0.17 | met (round 3): DF-RUN-15 metrics equal to the fixture within `digital-json:tol=1e-6/1e-9`; DF-MS-09 Magic DRC 0, Netgen LVS 0 | golden-capture runs 49732149068 (DF-RUN-15), 49739616496 (both) |
| Fuzz targets of D17, 10 minutes each | partial: met per target, all nine ran 600 s with no finding (`fuzz_block_manifest` 9.96M runs, `fuzz_macros_entry` 9.99M, `fuzz_block_import` 1.64M, `fuzz_flow_config` 4.34M, `fuzz_run_dir` 4.17M, `fuzz_magic_drc_rpt` 6.80M, `fuzz_openroad_drc` 3.65M, `fuzz_antenna_rpt` 4.01M in 49700555360; `fuzz_digital_commands` 67,823 in 49757939113); both runs were cancelled as a whole at the 150-minute shard limit (93 targets over 8 shards; `FUZZ_SHARDS` 16 proposed, not this change's file), so one green nightly run after the shard edit is still needed (task 14.4) | fuzz-nightly 49700555360 (main ddc3633fb), 49757939113 (round 3 branch) |
| PERF gates of D18 | partial: the switch to abstract passes at 2.13 s and 1.97 s (was 133 s; fixed in round 3) with the other runner rows; gds write missed at 27.7 G instructions against Magic's 1.56 G (the vendor GDS was re-read per vendor cell) and passes after the round 3 fix (one read per write, copies from memory): 1.147 G against Magic's 1.559 G in perf.yml 50034366147; the switch back to full compared two runs of the same work (a full GDS read) and passed or missed on runner noise (49799273843: 969 s against the import's 974 s; 49882193084: 759 s against 712 s); it now restores the full cell held since the switch to abstract instead of reading the GDS view again (Q-DIGITAL-119), with the gate unchanged (no tolerance); the M3 Pro rows (spm import, large import) are the user's run | perf.yml 49799273843, 49882193084 and 50034366147 (PR #197), baseline 49732144465; the user's numbers |
| No `CORE-NOTIMPL-012` path left; the row retired | met (round 3, task 16.3): only the retired row in `diag/codes.cpp` | `grep -rn CORE-NOTIMPL-012 src tools`; `scaffold_test.cpp` (both modes) |
| Hooks H1–H7 reviewed, no behaviour change without blocks | partial: H1–H5 (round 1); H6 (round 3: empty observer list by default, the supply observer installed with the block commands); H7 (round 3, bulk use removal in `db/hierarchy` and `db/cell`) waits for the MODEL owner's review | CI run 48241439572; `hooks/h6_use_observer_test.cpp` |
| Desktop screens, board conformance, design review sign-off | sign-off met (2026-12-05, delegated); every screen built (round 3), conformance rows 'partial (GUI check pending)': the GUI comparison against the boards on macOS and Linux is the user's item | `docs/design/m10-digital-flow-ui-conformance.md` |
| Manual run of import, place, run, cancel, results on Linux and macOS | the user's item | the user's runs |
| iPadOS core paths (stored block load, stored run browse) | partial: the core builds and links for iPadOS (round 3 PR); `ci.yml` has no iPadOS simulator test job, so the run of the core tests on the simulator is open (a CI change outside this change) | `macos-arm64-xcode-oldest` leg of CI run 49799273822 |
| `THIRD_PARTY_NOTICES.md` LibreLane rows; `check_third_party_notices.py` | met (10 dependencies, 0 problems) | lint job of CI runs 49799273822 and 49882193169 (PR #197) |
| `openspec validate --all --strict`; roadmap, CHANGELOG, README | met (round 3): 179 specs pass; roadmap, CHANGELOG and README updated | `openspec-validate.yml` 49799273911 (PR #197) |

**Collaboration and diff (2026-12-25): planned (change `openspec/changes/m10-diff-collab`, decision table `docs/decisions/m10-diff-collab-decision-table.md`).**
- Scope: `hefesto-collaboration-and-diff` (structural diff at cell, hierarchy and flattened scope; visual diff with ordered regions and a read-only comparison session; git diff and three-way merge drivers that keep `.mag` files readable by Magic; read-only desktop git with repository-configured programs disabled; change-on-disk detection and iCloud conflict versions) and the `hefesto-settings` "Project files" amendment (per-user window state moves to `.hefesto/workspace.json`). Enables the digital flow's layout comparison (Q-DIGITAL-29).
- Gate G0: Q-COLLAB-1..22 raised and approved 2026-12-25 under the standing rule (new file `docs/decisions/open-questions/COLLAB.md`); the spec deltas are synced at the start of round 1 (task 1.3). Golden cases `tests/golden/COLLAB/`: hand oracles, a real-git CI case, and CI captures from Magic (no-op save bytes, `xor` cross-checks, Magic loading merged files).
- Rounds: R1 snapshot, diff, `diff` command and diff driver; R2 merge driver, `git setup`, settings split, compare overlay; R3 git service, sync, Changes panel and conflict resolver, perf, exit. The user's items: manual Linux and macOS runs, the two-device iCloud check, the M3 Pro bench.

**Reliability (2026-12-25): planned (change `openspec/changes/m10-reliability`, decision table `docs/decisions/m10-reliability-decision-table.md`).**
- Scope: `reliability-em-rules`, `reliability-ir-drop`, `reliability-em-check`, `reliability-visualization`: bundled EM rules (sg13g2, gf180mcuA–D; sky130 unavailable), analysis networks from extresist with reductions off, an Eigen-based solver (D-39), per-PDK device-current maps, prepared co-simulation, EM metrics and reports, the sign-off checklist item, one dataset reader for the 2D heat map and the 3D overlay. These are the IR-drop and EM producers the 3D view's `DatasetFieldSource` waits for (m10-3d-view task 15.4).
- Gate G0: Q-RELIABILITY-1..12 and D-39 resolved, Q-RELIABILITY-13..29 raised, all approved 2026-12-25 under the standing rule except Q-RELIABILITY-21 (legal review of MPL-2.0 Eigen in the App Store build) and -28 (asking the PDK publishers), which stay open and block nothing; P-21's solver sentence amended; the spec deltas are synced at the start of round 1 (task 1.3). Golden cases: CI captures from Magic (`extresist` networks) and the reference ngspice (solver, device currents, co-simulation, INV-CHAIN on sg13g2, gf180mcuD and sky130A), plus hand oracles.
- Rounds: R1 rules, networks, solver; R2 IR, device-current maps, EM; R3 co-simulation, views, sign-off item, desktop screens and the 3D binding; R4 perf, fuzz runs, exit. The iPadOS screens and simulator cases REL-IR-13 and REL-VIS-09 are M14 (Q-RELIABILITY-25).

**Capabilities:** `view-3d`, `hefesto-3d-visualization`, `plot-output`, `hefesto-collaboration-and-diff`, `router-maze`, `router-maze-iroute`, `digital-flow-block-import`, `digital-flow-run`, `digital-flow-results`, `digital-flow-mixed-signal`, `reliability-em-rules`, `reliability-ir-drop`, `reliability-em-check`, `reliability-visualization`

**Deliverables**
- **3D view:** parity with Magic's 3D view, plus interactive 3D inspection (cross-sections, net highlighting, picking linked to the 2D view), glTF and STL export, and parasitic and field overlays.
- **Plotting:** PostScript, PNM and SVG.
- **Collaboration:** structural and visual diff, the git diff and merge helpers, and sync.
- **Routing:** the maze router and `iroute`. These are prerequisites for the agent in M11.
- **Reliability:** electromigration and IR-drop analysis from extresist networks and simulation currents, shown as 2D and 3D heat maps.
- **Digital flow (desktop-only):** import hardened blocks, run LibreLane as an external process, browse results, and place digital blocks into mixed-signal layouts.

## M11 — AI layout agent

**Capabilities:** `agent-architecture`, `agent-model-providers`, `agent-safety-and-approval`, `agent-natural-language-commands`, `agent-device-and-cell-generation`, `agent-drc-lvs-fix-loop`, `agent-schematic-driven-layout`, `agent-evaluation`, `simulation-optimization-hooks`, `agent-mcp-server`

**Deliverables**
- **Agent:** the agent with pluggable providers, disabled by default.
- **Approval:** the propose-and-approve flow with visual diff.
- **Abilities:** all four (natural-language commands, device and cell generation, the DRC/LVS fix loop, schematic-driven layout).
- **Benchmarks:** the benchmark suite with CI replay.
- **MCP server (pulled forward 2026-12-04, P-25):** `agent-mcp-server`, planned by `openspec/changes/m11-agent-mcp-server` (four rounds; decisions Q-AGENT-2, -5, -7..31 approved 2026-12-04). A headless `hefesto-cli mcp` over stdio and an opt-in desktop endpoint let external agents (Claude Code and other MCP clients) drive Hefesto through the command API before the in-app agent exists; its tool registry is the one the in-app agent will use. Round 1 (2026-12-04) delivers the headless server: `hefesto-cli mcp` with 29 typed tools (read, edit, DRC and extraction), the `hefesto://` resources, the opt-in, grant, sandbox, audit log and scratch mode; the desktop endpoint, LVS, simulation, routing and image tools follow in rounds 2 and 3. Round 2 (2026-12-06) delivers the desktop endpoint (per-user Unix socket, `hefesto-cli mcp --attach`, desktop scratch sessions), resource subscriptions, the per-PDK confidential mark, the `lvs`, `simulate`, `route`, `place_block`, `view_image`, `plot_image` and `view3d_image` tools, the AgentMCP board (signed off by delegation) with the view models of the Agent menu, approval card and MCP Activity panel, the MCP-DESK, MCP-RUN and MCP-SDK goldens, the guide `docs/guides/mcp.md` and the `mcp-bench` workloads; round 3 wires the desktop screens into the main window.

**Exit criteria**
- The common exit criteria.
- A qualified provider meets the pass-rate threshold on the AGENT benchmark.
- The open questions Q-AGENT-1 (analog routing) and Q-AGENT-5 (confidential PDKs) are resolved.

**MCP server, round 3 (2026-12-16, integrated in PR #200, branch `m11-agent-mcp-server-round3`; exit met except the user's items).** Q-AGENT-72 (the `view_image` bench takes 3 warm-up calls and gates the median of 15) and Q-AGENT-73 (the callgrind `drc_check` row is a whole-process ratio against the equivalent script) approved 2026-12-15; Q-AGENT-47 (the `drc_check` default region grown by the DRC style's halo) implemented; `CORE-NOTIMPL-013` retired; the guide `docs/guides/mcp.md` matches the landed tools. The round also wires the desktop endpoint into the main window (Agent menu, MCP Server and MCP Activity windows, approval card, canvas highlight, scratch review; Q-AGENT-74 to -76) and measures the desktop D20 rows with `hefesto-bench-mcp-desktop` (Q-AGENT-77 for the callgrind script's box). The change is not archived: it waits for the user's items in the table below.

**MCP server exit table (design D21; task 20.2).** Status on 2026-12-16 on the merged round-3 branch `m11-agent-mcp-server-round3` (PR #200, from main ddc3633fb). Every row is met or is the user's item (the review-fix head d463e7682: CI 49976679474 green on every leg, including macos-arm64-latest).

| D21 item | Status | Evidence (run id or command) |
|---|---|---|
| Coverage: every requirement of `agent-mcp-server` (23) and the amended `agent-architecture` (2) and `agent-model-providers` (1) requirements | met: 23 of 23 (`native`); the three amended requirements are covered (the other requirements of those two capabilities belong to the in-app agent) | `scripts/check_requirement_coverage.py --capability agent-mcp-server --classes exact,behavioral,native` |
| Goldens MCP-PROTO, -TOOL, -SAFE, -E2E, -MAGIC, -DESK, -RUN replay on Linux x86_64, Linux aarch64 and macOS arm64; MCP-SDK green | met: the merged branch's CI replays the MCP goldens (MCP-TOOL-01..37 with the new edge-marker case, MCP-MAGIC-01..08) on Linux x86_64 (GCC 11, GCC 14, Clang 14, Clang 18), Linux aarch64 (GCC, Clang) and macOS arm64 (oldest Xcode), all green; MCP-MAGIC-06 recaptured with the halo-grown region (DRCHALO, identical in three captures) and verified against Magic on the merged branch; MCP-SDK-01..08 green on the merged branch | CI 49795164490 (16241906d); golden-capture 49700064236, 49700068534, 49700073367 (capture), 49732732506 and 49796109372 (Magic verify, merged branch); mcp-sdk 49796102752 (merged branch) |
| Fuzz targets of D17, 10 minutes each | met: each of the five MCP targets ran 601 s with no crash, leak, timeout or out-of-memory (`fuzz_mcp_arguments` 21,415 runs, `fuzz_mcp_framing` 3,422,024, `fuzz_mcp_json` 6,673,564, `fuzz_mcp_messages` 97,465, `fuzz_mcp_uri` 358,636). The eight shards then reached the job's 150-minute timeout on later targets (93 targets, 12 per shard), and two non-MCP targets reported findings (`fuzz_flow_config`, `fuzz_lvs_verilog`), owned by other changes | `fuzz-nightly.yml` dispatch 49695343865 on this branch (shards 1, 2, 3, 4, 5) |
| PERF gates of D20 | met on the runner: every runner gate of `mcp-bench` on the merged branch (`view-image-inv` median 34.1 ms per Q-AGENT-72, `drc-check-callgrind` 1.0030 x the script per Q-AGENT-73 and -77, approval card in 1 frame; desktop frame time on lavapipe p99 4.42 ms, information). M3 Pro headless rows met 2026-12-16 (delegated). **The user's:** the M3 Pro desktop probe run (`hefesto-bench-mcp-desktop`, desktop build), which fills both desktop rows: `desktop-frame-time` (p99 <= 16.7 ms, gated on the M3 Pro) and `desktop-approval-latency` (<= 1 frame, gated on every machine; recorded `pending` in `machines.m3pro`, a miss until that run); M1 numbers are recorded, not gated, and the hardware is not present | `perf.yml` 49976679318 (d463e7682, `mcp-bench` green with the woken approval probe: 1 frame, 2.9 ms; `view-image-inv` median 24.2 ms), 49836398521 (eec969e2e, `mcp-bench` job green), earlier 49731627957 and 49737773219; `bench/mcp/baseline.json` |
| No `CORE-NOTIMPL-013` path left; the row retired | met: the header and constant removed, the row reads "Retired in M11, never reused" | `git grep NOTIMPL-013`; `hefesto_mcp_tests` "CORE-NOTIMPL-013 is retired at the M11 exit"; `hefesto_core_tests` |
| Hooks H1–H4 reviewed; no behaviour change without MCP (existing suites green) | met: H1–H3 merged in round 1 and H4 in round 2 with green suites; with the round-3 main-window wiring every leg of the branch's CI is green at the review-fix head, including both macOS legs (macos-arm64-latest was cancelled in 49795164490 and 49913952780 and passed in 49976679474), the desktop legs, lavapipe, ASan and TSan | CI 49976679474 (d463e7682); earlier CI 49795164490 (16241906d, every leg but the cancelled macos-arm64-latest); SHELL CI 49699149272 |
| No listening network socket in any mode | met in round 2 (MCP-DESK-01 replays in `hefesto_mcp_endpoint_tests`); re-checked by the merged branch's CI | MCP-DESK-01 |
| Desktop screens, board conformance, design review sign-off; manual sessions with Claude Code (headless and attached) on Linux and macOS | met except the user's items: board signed off 2026-12-05 (delegated); the MCP Server window, approval card, MCP Activity window and scratch review are wired into the main window and tested on the desktop legs; the MCP Server and MCP Activity windows are captured by CI; the utility-window form and the titles-and-bounding-boxes scratch review are a documented gap (Q-AGENT-76). **The user's:** the manual Claude Code sessions, headless and attached, on Linux and macOS | `docs/design/m11-mcp-ui-conformance.md`; `mcp_window_wiring_test.cpp`; captures in CI 49795164490; the user's manual runs |
| `docs/guides/mcp.md` | met: every section of tasks 18.1 and 18.2, checked against the landed tools; relative links and anchors resolve (no CI link checker exists) | local link and anchor check, 0 broken |
| `openspec validate --all --strict`; roadmap, CHANGELOG, README | met on this branch: 179 passed, 0 failed; roadmap, CHANGELOG and README updated, `docs/specs-index.md` regenerated | `openspec validate --all --strict`; `openspec-validate.yml` on the merged branch |

## M12 — Plowing

**Capabilities:** `plow`

**Priority:** lower than the other milestones. It is scheduled after M11.

**Deliverables**
- **Plow:** the `plow` command and its plowing engine (box and selection plows, jogs, the boundary, straightening), the `plowing` technology section, and the `straighten` command's algorithm. `straighten`'s command surface is already in place (`cmd-misc-edit`).

**Exit criteria**
- The common exit criteria.
- LEG-PL-01..36 pass (LEG-PL-26..36 added by the plan), and UI-G-005's `plow` deferral is removed.
- The `plow-bench` gates of `hefesto-performance` "Plow throughput" are met, and the MCP `plow` tool replays MCP-TOOL-38 and -39.

**Status (plan, 2026-12-25): planned.** OpenSpec change `openspec/changes/m12-plowing` plans the plowing workstream in four rounds (design D1): R1 the LEG-PL captures from Magic 8.3.694, the `plow` core area, the `plowing` section and the plow rule tables (`*plow techshow`), and the working planes and edge queue; R2 the search primitives, the 24 rules, edge processing, the jog horizon, the boundary loop, write-back and the `plow` command; R3 the selection plow, `straighten`, input limits, interruption, locked uses, the MCP `plow` tool and the property and fuzz tests; R4 `plow-bench` and the exit. Q-LEGACY-50 and -97..105 are resolved and Q-LEGACY-55..65 raised, all approved 2026-12-25 under the user's standing rule of 2026-12-02 (`docs/decisions/m12-plowing-decision-table.md`); Magic bugs that change plowed geometry are `compat` (ON copies Magic, OFF does the intended thing; design D6 lists the 13 branch points). No implementation has started.

**Scope cut (user decision 2026-12-03, Q-LEGACY-149).** M12 was "Legacy tools". These capabilities were removed from scope, because no Hefesto feature needs them:

| Removed | Covered by |
|---|---|
| `router-channel` (`route`, `channels`), `router-gate-array` (`garoute`) | digital place-and-route: the M10 digital flow (LibreLane/OpenROAD); analog and netlist routing: the maze router, `iroute` and the `mazeroute` netlist script |
| `router-net2ir` | `mazeroute`, which routes a `.net` netlist with `iroute` directly |
| `netlist-window` | `mazeroute` and its maze helper for routing a netlist; LVS for netlist checking |
| `irsim-interface` | M9's embedded ngspice |
| `scheme-interpreter`, `openaccess` | nothing needed: both were informative and never planned |

The parts that working features use moved to the specs that own them (OpenSpec change `m12-legacy-scope`):
- the `router` technology section grammar moved to `tech-file-format`, without the derived values (Q-LEGACY-150);
- the `.net` format read by `mazeroute` is specified in `scripting-auxiliary-tools`;
- the hierarchical node naming used by simulation probes moved to `simulation-ui-and-crossprobe` (Q-LEGACY-152).

Every command of the removed capabilities that Magic's Tcl build registers stays registered and fails with UI-SCOPE-001 in both magic-compat modes (Q-LEGACY-151): `route`, `channels`, `garoute`, `getnode`, `netlist`, `*garoute`, `*groute`, `*seeflags`, the netlist window's commands, `specialopen netlist`, `send netlist` and the Tcl `irsim` helper. Their golden cases LEG-CH, LEG-GA, LEG-N2I, LEG-NL and LEG-SIM are retired. Magic's behaviour stays described in `docs/reference/magic/`.

## M13 — Tapeout, plugins, operations and Desktop 1.0

**Capabilities:** `hefesto-performance`, `tapeout-fill-and-density`, `tapeout-seal-ring`, `tapeout-signoff-checklist`, `tapeout-shuttle-packages`, `hefesto-onboarding-and-help`, `hefesto-product-operations`, `plugin-api`, `plugin-packaging-and-distribution`, `plugin-security-and-platforms`, `plugin-sdk`

**Deliverables**
- **Tapeout:** fill generation and density checks, seal rings, the sign-off checklist, and export packages for shuttles (Tiny Tapeout, ChipFoundry, wafer.space, IHP). The KLayout sign-off approach follows decision P-18 (external KLayout on desktop; resolves Q-TAPEOUT-1).
- **Plugins:** a stable plugin C ABI with a C++20 SDK, plus signed packaging and distribution.
- **Operations:** opt-in crash reporting and telemetry, signed update channels, and published system requirements.
- **Onboarding:** the new-project wizard, templates and example designs per PDK, interactive tutorials, and command help.
- **Performance:** the targets met on the reference workloads. Batch runs no slower than Magic.
- **Accessibility and localization:** completed.
- **Packaging:** an AppImage and a native Linux package, and a signed, notarized macOS app with MoltenVK bundled.
- **Release gates:** license and acknowledgements checks. Every open question is resolved for the shipped scope.
- **Clean-room counsel review (exit item):** legal counsel has reviewed the two-team clean-room processes of the schematic editor (xschem) and of LVS (netgen, Q-LVS-30) and the system-library interface table, and the review is recorded (J-1, Q-SCHEM-10, Q-LVS-30; capability `hefesto-licensing`, Requirement "Two-team clean-room process for specs written from GPL source", scenario "Counsel review before Desktop 1.0"; early de-risking schedule, "Before Desktop 1.0"). Desktop 1.0 does not ship the xschem-compatible system symbol library without it.

**Seal rings (pulled forward, plan 2026-12-02):** OpenSpec change `openspec/changes/m13-tapeout-sealring` plans `tapeout-seal-ring` (sky130, IHP sg13g2, gf180mcu; the `sealring` command and the Seal Ring dialog). Q-TAPEOUT-11..13 and -32..43 are approved under the user's standing rule of 2026-12-02; implementation rounds 1–4 follow its design D1.

**Status (seal rings, round 1, 2026-12-02):** the shared `tapeout` core area and `CORE-NOTIMPL-011`, the recipe registry, input validation and limits, the sky130 generator and the `sealring` command (`recipes`, `generate` for sky130A; `wrap`, `find`, IHP and gf180mcu answer the not-implemented code) are in place. The KLayout references are pinned, TAPEOUT-SEAL-01..18 are authored, and the Magic cases were captured in CI (gate G1-SKY). SEAL-01..03 and the DRC case SEAL-13 replay; IHP, gf180mcu, wrap and the Seal Ring dialog follow in rounds 2–3.

**Desktop 1.0:** release on Linux and macOS, ready to take a design to a shuttle.

**Pulled forward (2026-12-02):** shuttle export packages are planned in OpenSpec change `m13-tapeout-shuttle` (Q-TAPEOUT-15 resolved, Q-TAPEOUT-18..31 approved), in parallel with `m13-tapeout-fill`, `m13-tapeout-sealring` and `m13-tapeout-signoff`.

**Status (fill and density, pulled forward):** plan `openspec/changes/m13-tapeout-fill` drafted 2026-12-02; Q-TAPEOUT-4..10, -16 and -44..52 approved 2026-12-02 under the user's standing rule. Round 1 (2026-12-02): shared `tapeout` area skeleton, `fillgen`/`density` registered (not implemented yet), recipe and rule-set data with the bundled sky130/gf180mcu/IHP files, window coverage and the sky130 stepped density check in the core, 15 TAPEOUT-FILL golden cases captured (gate G1), the Fill & Density board (signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: the board rendered in WebKit in both themes with every state drawn; the panel is not built yet)); Q-TAPEOUT-120 approved; Q-TAPEOUT-75..79 and -121..124 raised and approved 2026-12-02 under the standing rule, with the spec amended (fill's rows 70..74 were renumbered 120..124 when seal ring's 70..74 landed first).

**Status (sign-off checklist, pulled forward):** change `openspec/changes/m13-tapeout-signoff`, round 1 of 4 (branch `m13-signoff-round1`): the `tapeout` core area, checklist profiles (generic sky130, gf180mcu and IHP sg13g2), run order, run key and staleness, run folders and the results.json/.md/.xml reports, and the structural items 1-5, 7 and 8 with record-based fill and seal ring presence on GDS, `.gds.gz` and OASIS; golden cases TAPEOUT-SIGNOFF-01..22 with tool references captured in CI; the Sign-off panel board. Q-TAPEOUT-53..69 and -80..93 approved 2026-12-02. The `signoff` command answers CORE-NOTIMPL-011 until round 2.

**Status (shuttle export packages, round 1, 2026-12-02):** `m13-tapeout-shuttle` round 1 created the shared `tapeout` core area (`CORE-NOTIMPL-011` for unimplemented paths) and landed the sign-off, seal-ring and fill ports with stubs that never report a package ready, the seven built-in program profiles with verification records, project profiles, the bounded `info.yaml` reader, round-trip writer and Tiny Tapeout checks, the program-tool golden stage with the TAPEOUT-SHUTTLE-02..06, 13 and 14 captures, and the Export for Shuttle board. Q-TAPEOUT-100..103 are approved under the standing rule. Package writing, the IHP metadata and the real `shuttle` command follow in round 2.

**Status (tapeout round 2, 2026-12-06, PR m13-tapeout-round2):** seal rings: IHP sg13g2 native cells (byte-equal to the TAPEOUT-SEAL-06/-10/-12 PCell captures) and assembly, `sealring wrap` (one undo step) and `sealring find`, the Seal Ring dialog view model; gf180mcu and the dialog's Raven view move to round 3. Fill and density: `density check|rules|report` and `hefesto-cli --density` with native rules, boundary selection, JSON/table/reference-text reports and the fill digest and status; the gf180mcu deck rules folded into the recipes; TAPEOUT-FILL-DEN-02/-03/-05/-06/-10 replay; fill generation, obstructions and the panel move to round 3. Sign-off: the XML, `.lyp` and `.lyrdb` readers, the sign-off session with Magic DRC and antenna, providers, pins, waivers, the KLayout deck runner (external processes, P-18), the `signoff` command and `hefesto-cli --signoff`, the Sign-off panel view model; the desktop panel and runner move to round 3. Shuttle: package paths, the atomic writer, MANIFEST.sha256, deterministic zip, assembly, GDS/LEF/DEF/Verilog views, IHP `doc/info.json`, validation, readiness, `shuttle export|validate|metadata` and `hefesto-cli --shuttle`; the port adapters and the Export for Shuttle dialog move to round 3. New rows Q-TAPEOUT-156..164 (shuttle), -190..197 (sign-off), -198 (seal ring) and -235..238 (fill) are approved under the standing rule. CORE-NOTIMPL-011 is retired in tapeout/signoff/ and tapeout/shuttle/.

**Status (tapeout round 3, 2026-12-18, PR #204):** seal rings: the native gf180mcu ring (TAPEOUT-SEAL-08's five dies and SEAL-16 match the reference's stream-geometry digests; CORE-NOTIMPL-011 retired for gf180mcu `generate`/`wrap`), the IHP PCell as the default ring with `-magic` for the assembly, the Seal Ring dialog and Tapeout > Seal Ring…, the CI `sealring-validate` mode (sky130A, ihp-sg13g2, gf180mcuD), fuzz targets and the `sealring-bench` perf job. Fill: `fillgen run [<layout>]`, `fillgen clear` and `hefesto-cli --fill` with the sky130 tiled flow (private worker sessions, at most 8), the gf180mcu painted flow, fill cell apply and clear as undo steps, the digest and status, and obstructions (no-fill uses, the seal ring band, reserved regions); TAPEOUT-FILL-01..06 replay. Sign-off: program profiles through the shuttle model, seal ring and density providers, lapsed waivers in reports, the marker overlay, the desktop Sign-off panel (now built by the main window), Window > Sign-off and the desktop KLayout runner, and the `signoff-bench` perf job. Shuttle: the sign-off and seal-ring port adapters (gf180mcu included), the Export for Shuttle wizard view model, typed `info.yaml` scalars, the weekly `shuttle-drift` job and the `shuttle-bench` perf job. New rows Q-TAPEOUT-300..303 (seal ring), -310..316 (fill), -320..327 (sign-off) and -330..339 (shuttle) are approved under the standing rule. Round 4 has fill's native flow, the Fill & Density panel and fill-bench, the fill-status and fill-port adapters, and each change's exit; the sign-off structure gate and the shuttle export gate still miss their D14/D15 targets.

**Operations, onboarding and packaging (pulled forward, plan 2026-12-06):** OpenSpec change `openspec/changes/m13-operations` plans `hefesto-product-operations` (opt-in crash reports and telemetry with a local preview, signed stable and beta update channels, system requirement checks), `hefesto-onboarding-and-help` (new-project wizard and `project new`, templates and example designs for sky130A, gf180mcuD and ihp-sg13g2, tutorials, structured command help) and the packaging deliverable (AppImage and `.deb`, macOS `.app` with MoltenVK; signing and notarization run only with the user's secrets). Q-TAPEOUT-125..155 are approved under the user's standing rule of 2026-12-02; the specs are amended (`docs/decisions/m13-operations-decision-table.md`). Implementation rounds 1–4 follow its design D1.

**Status (operations round 1, 2026-12-06):** branch `m13-operations-round1`. Landed: the `ops` core area (`OPS-<SUB>-NNN`, `OPS-NOTIMPL-001`) with ports and test doubles, `src/platform_ops` and the shared `src/platform_crypto` (Ed25519 and SHA-256: CryptoKit on macOS, libsodium 1.0.22 on Linux; RFC 8032 vectors); consent resolution (site layer restricts only), the first-launch state and the exact-bytes preview, with `preferences set|firstlaunch done|preview`; the crash handler in `hefesto` and `hefesto-cli`, `hefesto-crash/1` reports, the store and `crashreport`/`--crash-reports`; signed `hefesto-update/1` manifests, rollback and freeze refusal, artifact checks and `updates check|status|channel`/`--check-updates` on local manifests; `hefesto-template/1`, the template registry, `project new`/`--new-project` and the empty-layout and analog-block templates for three PDKs with golden OPS-TPL-01..06 captured in CI; the Operations and Onboarding boards, the first-launch sheet, Settings > Privacy & Updates and the New Project wizard; packaging (`stage.py`, the AlmaLinux 8 AppImage and `.deb`, the macOS `.app`) in `package.yml`, all unsigned; fuzz targets for manifests, signature lines, templates and raw crash records. Sending, telemetry, downloads, system requirements, more templates, help, tutorials and signing follow in rounds 2 to 4.

**Plugins (pulled forward, plan 2026-12-06):** OpenSpec change `openspec/changes/m13-plugins` plans `plugin-api`, `plugin-sdk`, `plugin-packaging-and-distribution` and `plugin-security-and-platforms` in four rounds: R1 the provisional 1.0 C ABI and loader, the C++20 SDK, plugin commands, importers and exporters with the `hello-c`, `hello-cpp` and `rect-csv-io` samples, the manifest and permission model, and fuzzing; R2 threads, faults, script plugins, panels, overlays, the harness and the Plugins board; R3 checks, PDK adapters, signed packages, the `hefesto-plugin` tool and project requirements; R4 catalogs and updates, the Plugin Manager screens, the iPadOS rules, SDK docs, performance and the ABI freeze. Q-PLUGIN-1..3 and -5..8 resolved and Q-PLUGIN-9..28 raised, all approved 2026-12-06 under the user's standing rule (`docs/decisions/m13-plugins-decision-table.md`); 16 ADDED requirements in the living specs. User items, not blocking: counsel review of GPL plugins (Q-PLUGIN-5), App Review inquiry (Q-PLUGIN-4), release signing (Q-PLUGIN-3), official catalog key (Q-PLUGIN-7).

**Status (plugins round 1, SDK workstream, 2026-12-06; branch `m13-plugins-round1-sdk`, merged into the round's single PR at integration):** The workstream delivered:
- the header-only C++20 wrapper `hefesto/plugin.hpp`, with no exported symbol, no RTTI and exceptions optional;
- the CMake package with `hefesto_add_plugin` and pkg-config, and the install component `PluginSDK`;
- the samples `hello-c`, `hello-cpp` and `rect-csv-io`, plus seven test fixtures;
- the SDK tests: PLUGIN-ABI-04, PLUGIN-SDK-01 (out-of-tree build), PLUGIN-SDK-02 (header matrix) and every rect-csv-io bound;
- `fuzz_plugin_rect_csv`;
- the 38 round-1 PLUGIN golden cases (`tools/golden/authoring/plugin_cases.py`) and the `plugin` step of `golden-capture.yml`;
- `docs/contributing/plugins.md`.

Q-PLUGIN-29 (the code of the wrapper's exception diagnostic) is approved under the standing rule. For gate G1, Magic captured PLUGIN-CMD-01/-02, -IO-01, -DB-02, -CLI-01 and -ARG-01 three times identically (golden-capture runs 47626233982, 47626236293 and 47626238896, with the `.mag` timestamp masked), and the expected files are committed. The replay of the R1 cases follows at integration.

**Status (plugins round 1 integrated, 2026-12-06; branch `m13-plugins-round1`, one PR):** the CORE (scaffold, `hefesto/plugin.h`, ABI tables, diagnostics, permissions, grant store, command classes), LOADER (manifest, SemVer, discovery, resolution, lifecycle, ELF/Mach-O dependency readers, the POSIX loader, the `hefesto-cli` plugin flags and the `plugin` command), BRIDGE (plugin commands, `run_command`, named arguments, Tcl-form results, undo groups, host streams, the format registry, `import`/`export`, snapshots, the 4.5 benchmark) and SDK branches are merged. Integration wires the command bridge and the format registry into `plugin::Runtime` (`Runtime::attach`, the session's dispatcher is the command thread), so real plugins register and run commands in `hefesto-cli`; it fixes nested plugin commands being written twice to the command history, lets plugins `export` inside the project folder, and stages the built plugins for the PLUGIN golden replays. Q-PLUGIN-30..43 (raised by the round) are approved under the standing rule. Open in CI: the 10-minute fuzz runs, Linux PLUGIN-SEC-06/ABI-03 and the 10^7-tile benchmark; R2 follows design D1.

**Status (plugins round 2, HARNESS, DESIGN, GOLDEN and DECIDE, 2026-12-15; branch `m13-plugins-round2-harness-docs`, merged into the round's single PR at integration):** `hefesto-plugin-test` (tasks 16.1–16.3: test files with the five assertion commands, `--junit`, `--fuzz-importer`, `--sanitize`; CTests `plugin.harness.*`); the Plugins board with its conformance table, signed off by delegation (17.1, 17.2); the 17 round-2 PLUGIN golden cases (11.4: PLUGIN-OVL-01 Magic-referenced, the rest hand oracles; replays that need THREAD, FAULT, SCRIPT, PANEL, OVERLAY or the R2 samples wait for integration); Q-PLUGIN-65..68 approved by the user's decision of 2026-12-15. No row of Q-PLUGIN-1..49 was still proposed; the personal items (Q-PLUGIN-3, -4, -5, -7) stay open.

**Status (plugins round 2 integrated, 2026-12-16; branch `m13-plugins-round2`, one PR):** the RUNTIME (ABI round 2: `post_command`, `submit_task`, panel and overlay host functions; exporters on a worker; the fault counter; crash breadcrumbs in `hefesto-cli`; the `posted-mutation` sample), SCRIPT (sandboxed Tcl script plugins with the `hefesto::plugin` namespace, time and memory limits through Tcl patch 0003), PANEL/OVERLAY (the toolkit-free panel and overlay models) and HARNESS/DESIGN/GOLDEN/DECIDE branches are merged. Integration binds the panel and overlay host functions to the Runtime's registry and store (headless in `hefesto-cli`), wires script plugins into `hefesto-cli`, adds `post_command` to the Tcl namespace, keeps script exporters on the command thread, fixes a double count that refused the 33rd panel, and replays the R2 golden cases by their tests. Q-PLUGIN-50..64 are approved by the user's decision of 2026-12-15. Next round: the desktop panel and overlay hosts (14.2, 15.2) with the `panel-demo` and `density-overlay` samples (10.5, 10.6), then R3 (checks, PDK adapters, packages). Open in CI: the 10^7-tile benchmark job (4.5) and PLUGIN-ABI-03 (6.5).

## M14 — iPadOS app → iPad 1.0

Starts after Desktop 1.0, or earlier only if the desktop core's golden suite has been stable for a full milestone (P-11).

**Capabilities:** `hefesto-ipad-feature-scope`

**Scope:** the feature set of `hefesto-ipad-feature-scope`. It is delivered as the iPadOS parts of capabilities that are already complete:
- `hefesto-architecture`: the iPadOS shell, in Swift and SwiftUI, using Swift/C++ interoperability
- `hefesto-rendering`: the Metal backend
- `hefesto-input-and-touch`: touch and Pencil, with mode-based gestures (X-5)
- `hefesto-files-and-pdks`: the sandboxed PDK store and security-scoped documents
- `hefesto-scripting`: Tcl inside the iPadOS sandbox, or curated packs, depending on App Review
- `simulation-engine-embedding`: in-process ngspice with OSDI and code models compiled in
- `agent-model-providers`: the offline provider
- `hefesto-app-ux`: SwiftUI panels, scenes and Stage Manager
- `hefesto-settings`: iCloud sync
- `schematic-editing`: touch and Pencil schematic editing
- `hefesto-pdk-manager`: sandboxed PDK installation, the only way to get PDKs on iPadOS

Desktop-only at first: the digital flow, the legacy tools, `shell` and git integration.

**Exit criteria**
- The full golden suite passes in the iPadOS simulator and on device, byte-identical to Linux (`hefesto-testing-strategy`).
- The `hefesto-performance` targets for iPad are met: frame rate and memory.
- App Review approval.

## Early de-risking schedule

| When | Item | Decides |
|---|---|---|
| M0 | Raven canvas spike (Linux and MoltenVK) | Whether Raven is used for the desktop shell |
| M0 | Golden capture setup for Magic | Whether the X-6 verification approach works at all |
| M1 entry | Resolve open questions TECH, CELL, MODEL | Starting M1 work on settled behavior |
| M4 | App Review inquiry on sandboxed Tcl | iPad scripting: user-imported scripts or curated packs (X-3) |
| M5 | ~~KLayout sign-off decision (Q-TAPEOUT-1)~~ Done: decided by P-18 (2026-11-06) | How gf180mcu and IHP sign-off DRC, fill and density are run on desktop and on iPad |
| M8 | SCHEM golden capture from xschem 3.4.8RC with gawk | The exact texts of Q-SCHEM-14, -21, -22, -27 and -28, and the start of M8 implementation |
| M9 | ngspice LGPL/MPL linking review | How the iPad simulation engine is built |
| M11 | Analog routing evaluation | Whether to add a dedicated analog router (Q-AGENT-1) |
| Before Desktop 1.0 | Counsel review of the two-team clean-room process for xschem and for netgen (LVS, Q-LVS-30) and of the system-library interface table (J-1, Q-SCHEM-10); an M13 exit item | Whether the xschem- and netgen-derived specs and the symbol interface may ship |
| Before the M14 iPad scope freeze | Usability test of finger vs Pencil wire drawing (Q-SCHEM-24) | The final iPad schematic gesture set |
