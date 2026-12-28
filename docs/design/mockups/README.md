# Hefesto UI mockups (design source)

The reference mockups cited by capability `hefesto-design-system`. Since 2026-11-10 these files are the source of
truth (user decision, M2 task 2.1): design changes are made here first, with renders in `docs/images/ui/`. The M1
boards were first drawn in the design artifact https://claude.ai/artifact/9fWfmyGAx1EYtzhmgqyeeK ("Hefesto UI
Mockups"), which is no longer updated.

| Board | File | Screen |
|---|---|---|
| Design system — tokens & components | `Main.dc.html` | forge tokens, type scale, components |
| Desktop — layout editor | `Desktop-Layout.dc.html` | layer palette, hierarchy, canvas, inspector, command bar, status bar |
| Desktop — schematic editor (M8; redrawn round 9) | `Schematic.dc.html` | renders `schematic-m8.png`, `-light` |
| Desktop — DRC results browser | `DRC-Browser.dc.html` | M3 (redrawn with the M3 states; see below) |
| Desktop — 3D inspection | `View3D.dc.html` | M10 |
| Desktop — AI agent proposal review | `Agent-Review.dc.html` | M11 |
| iPad — layout editing | `iPad.dc.html` | M14 |
| M2 boards | `M2-*.dc.html` | see below |
| M3 boards | `DRC-Browser.dc.html`, `M3-*.dc.html` | see below |
| M4 boards | `M4-*.dc.html` | see below |
| M10 plot/route boards | `PlotExport.dc.html`, `MazeHelper.dc.html` | see below |
| M10 collaboration and diff boards | `CollabCompare.dc.html`, `CollabConflicts.dc.html` | File > Compare With ▸; Compare dialog (side A, scope, metadata); compare overlay (hatched `success`/`danger`, `warning` outlines, region stepping, Show A / Show B); Changes panel; iPad swipe intent (M14); merge-conflict resolver (sidecar), two-way sync resolver, change-on-disk prompt. Table and review in `docs/design/m10-diff-collab-ui-conformance.md`; signed off 2026-12-27 (delegated; rendered in headless Chrome at 1440 px in both themes, nothing clipped; the screens are not built yet) |
| M13 fill and density board | `FillDensity.dc.html` | Tapeout > Fill & Density… panel (idle, running, results, stale), density heat map, fill overlay, "No fill over"; table and review in `docs/design/m13-tapeout-fill-ui-conformance.md`; signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: the board rendered in WebKit in both themes with every state drawn; the panel is not built yet) |
| M13 sign-off board | `Signoff.dc.html` | see below |
| M13 seal ring board | `SealRing.dc.html` | see below |
| M13 shuttle export board | `ShuttleExport.dc.html` | see below |
| M13 operations and onboarding boards | `Operations.dc.html`, `Onboarding.dc.html` | see below |
| M11 MCP server board | `AgentMCP.dc.html` | Agent menu; MCP Server sheet (off, enabled with clients and Disconnect, confidential acknowledgment, attach line); approval card (edit, run, 120 s countdown, queued calls); status-bar chip (off, listening, n clients, waiting for approval); MCP Activity panel (list, filter, one call's detail, export range); scratch review (changed cells, side by side, Apply, Discard); canvas highlight of a touched region; iPad-width note. Table and review in `docs/design/m11-mcp-ui-conformance.md`; signed off 2026-12-05 by the user (delegated; checked on the user's M3 Pro: the board rendered in a 1440 px WKWebView in both themes, 2600 px tall, nothing clipped, every D19 state drawn) |
| M10 reliability boards | `ReliabilityRun.dc.html`, `ReliabilityBrowser.dc.html`, `ReliabilityHeatMap.dc.html` | see below |

## M2 boards (interactive editing)

Design D8 of `openspec/changes/m2-interactive-editing`. These boards were drafted here (user decision 2026-11-09) and
approved by the user on 2026-11-10 together with the M2 usability review (task 2.3); they were not copied into the
old design artifact. `canvas.json` places them below the M1 boards.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Editing tools | `M2-Tool-States.dc.html` | tool rail states, canvas feedback of box / select / paint / wire / label / measure, cursor glyphs | `m2-tool-states.png`, `-light` |
| Selection and inspector | `M2-Selection.dc.html` | white selection highlight; inspector for paint, label, port, instance, mixed | `m2-selection.png`, `-light` |
| Layer palette | `M2-Layer-Palette.dc.html` | hover toggles, active paint layer with Paint/Erase on box, locked and hidden rows, row menu | `m2-layer-palette.png`, `-light` |
| Command bar | `M2-Command-Bar.dc.html` | Tab completion (layers, commands, cells), history popover, multi-line result with Console expander | `m2-command-bar.png`, `-light` |
| Undo and redo | `M2-Undo-Redo.dc.html` | top-bar buttons and tooltip, enabled/disabled/recording-off states, history popover, status after undo | `m2-undo-redo.png`, `-light` |
| Prompt dialogs | `M2-Dialogs.dc.html` | crash recovery (Hefesto and Magic backups), `flush`, unsaved color map, quit with modified cells, `writeall` | `m2-dialogs.png`, `-light` |
| Color window | `M2-Color-Window.dc.html` | `specialopen color` window: Magic surface, caption, index stepper, Load/Save, value strip | `m2-color-window.png`, `-light` |
| Feedback list | `M2-Feedback.dc.html` | feedback areas on the canvas, Feedback tab with find / clear / save | `m2-feedback.png`, `-light` |
| Wiring tool | `M2-Wiring.dc.html` | wiring tool tracking: preview leg, box, HUD, mode chip, wire inspector | `m2-wiring.png`, `-light` |
| Dockable panels | `M2-Panels.dc.html` | docked, collapsed, floating panel, drag with drop zone, edge strip | `m2-panels.png`, `-light` |
| Key bindings | `M2-Key-Bindings.dc.html` | macro tables by tool, key capture, conflict warning | `m2-key-bindings.png`, `-light` |

## M3 boards (design rule checking)

Design D11 of `openspec/changes/m3-drc`. Drafted here in the M2 board format (shared token `<style>` block, numbered
annotation pins, "Notes for SHELL"); approved by the user on 2026-11-10 (task 2.1). `DRC-Browser.dc.html` replaces the M1
drawing of the same board: its later-milestone parts (measured versus required, nets, suggested fix, Fix with agent,
sign-off) are kept as disabled rows naming M7, M11 or M13. `canvas.json` places both boards below the M2 boards. The
M1 render `drc-browser.png` shows the old drawing.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| DRC results browser | `DRC-Browser.dc.html` | docked DRC panel populated (errors grouped by why-text with counts, rectangles, ignored rules, style selector, Re-check), `#k of n` stepping with Prev/Next, error tiles and box on the canvas, inspector for the error area with ignore; empty (not checked, clean), running and stale panel states; style menu | `m3-drc-browser.png`, `-light` |
| DRC status | `M3-DRC-Status.dc.html` | top-bar chip and status-bar segment in the five states (not run, checking, clean, N errors, off), chip tooltip and DRC menu, `drc why` popover on the canvas, job-completion notification | `m3-drc-status.png`, `-light` |

## M4 boards (scripting and PDK integration)

Design D13 of `openspec/changes/m4-scripting`. Drafted here in the M2/M3 board format (shared token `<style>` block,
numbered annotation pins, "Notes for SHELL"). The user approved them on 2026-11-11 (task 3.1); SHELL builds
each screen from its board. `canvas.json` places them below the M3 boards. The diagnostic codes on the boards
are the assigned ones (`SCRIPT-PDK-004`, `SCRIPT-SANDBOX-001`, `SCRIPT-SANDBOX-002`; round 3 replaced the
`SCRIPT-PDK-…` / `SCRIPT-SANDBOX-…` placeholders in the HTML, and the PNG renders still show the placeholders until
they are re-rendered). Generated-cell suffixes are illustrative.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Menu bar | `M4-Menu-Bar.dc.html` | in-window menu bar (Linux) and native menu bar (macOS) with File/Edit/Cell/Window/Layers/Drc/Options; the sky130 Devices 1 menu open, with the hovered item's command in the status bar; the contents of every menu, with accelerators; the PDK-inserted `Import SPICE` and `DRC Routing` items; later-milestone items disabled; the skipped-statement report in Diagnostics | `m4-menu-bar.png`, `-light` |
| Place device and PCell dialog | `M4-PCell-Dialog.dc.html` | Place device popover on the tool rail; parameter dialog for a new device (native generator), editing an instance, an invalid value corrected by `_check`, a dependency recomputed (Tcl generator); the error when no dialog opens | `m4-pcell-dialog.png`, `-light` |
| Script consent | `M4-Script-Consent.dc.html` | consent prompt with the script origin and PDK version (store release and auto-discovered variant); trusted PDK versions in the PDK panel; declined read-only state with `minimum`; sandbox-denial diagnostics; a long-running script with Interrupt, and the interrupted result | `m4-script-consent.png`, `-light` |
| Managers | `M4-Managers.dc.html` | cell manager (Cells tab), library manager (Libraries tab), technology manager, text helper, layer toolbar order, reorder dialog | `m4-managers.png`, `-light` |
| Tcl console | `M4-Console.dc.html` | Console tab as a Tcl console: transcript with input, continuation lines, stdout, results, stderr and errors; multi-line input with an incomplete command; running with Interrupt; interrupted; window command entry | `m4-console.png`, `-light` |

## M10 plot and route boards

Design D17 of `openspec/changes/m10-plot-route` (task 13.1). Drafted in round 3 in the M2–M4 board format (shared
token `<style>` block, numbered annotation pins, "Notes for SHELL"); signed off 2026-12-04 by the user (delegated; checked
on the user's M3 Pro: both boards rendered in WebKit in both themes, and the built Export Image dialog and Maze Router panel
compared with them), recorded in `docs/design/m10-plot-route-ui-conformance.md`. `canvas.json` places them below the M4 boards. No PNG
renders yet.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Export Image | `PlotExport.dc.html` | File > Export Image… dialog with the four formats (PostScript, PNM, SVG, PNG), their options and the exact console command; progress and Cancel; the console echo with an interrupt and PLOT-CMD-004; the File menu entry; the iPadOS note | none yet |
| Maze helper | `MazeHelper.dc.html` | Options > Maze Router helper panel: net list, route, rip up, verify, save and load of failed nets; a net with fewer than two pins left unrouted with a note (Q-LEGACY-49); no parameter window (Q-LEGACY-54) | none yet |

## M13 sign-off board

Design D15 of `openspec/changes/m13-tapeout-signoff` (task 7.1). Drafted in round 1 in the M2–M4/M10 board format (shared
token `<style>` block, numbered annotation pins, "Notes for SHELL"); signed off 2026-12-04 by the user (delegated; checked on
the user's M3 Pro: the board rendered in WebKit in both themes with every D15 state drawn; the panel itself is not built yet),
recorded in `docs/design/m13-tapeout-signoff-ui-conformance.md`. `canvas.json` places it below the M10 boards. No PNG
renders yet. iPadOS screens are M14.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Sign-off panel | `Signoff.dc.html` | docked Sign-off panel idle with a generic profile; running with per-item progress and Cancel; a finished not-ready run beside the canvas (failing Magic DRC item with markers, `not run` KLayout deck items with the "needs a desktop with KLayout" banner, a stale item, a lapsed waiver, the "open layout differs" banner, the details pane with markers, evidence and fingerprint); the waive dialog and the refusal for an unwaivable item; the attach dialog with its three outcomes; the run history; the console echo; Window > Sign-off and the enabled Sign-off row of the DRC panel | none yet |

## M13 seal ring board

Design D10 of `openspec/changes/m13-tapeout-sealring` (task 10.1). Drafted in round 1 in the M2–M4 board format (shared
token `<style>` block, numbered annotation pins, "Notes for SHELL"); signed off 2026-12-04 by the user (delegated; checked
on the user's M3 Pro: the board rendered in WebKit in both themes with every D10 state drawn; the dialog itself is not built
yet), recorded in `docs/design/m13-tapeout-sealring-ui-conformance.md`. `canvas.json` places it below the M10 boards. No PNG
renders yet.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Seal Ring | `SealRing.dc.html` | Tapeout > Seal Ring… dialog: sky130 with the live preview (ring outline, corner cells, slot pitch over the chip outline); IHP non-square with the extra separation and the conditional "Magic cell assembly" row (Q-TAPEOUT-13); gf180mcu wafer.space slot; invalid size with the nearest valid size and Generate disabled (TAPEOUT-SEALRING-003, -040); outputs exist with "Replace?" and `-force`; program supplies its ring (Tiny Tapeout, TAPEOUT-SEALRING-030); running with Cancel and the preview cancelled on edit; the console echo; the Tapeout menu; the iPadOS note | none yet |

## M13 shuttle export board

Design D11 of `openspec/changes/m13-tapeout-shuttle` (task 10.1). Drafted in round 1 in the M2–M4/M10 board format
(shared token `<style>` block, numbered annotation pins, "Notes for SHELL"); the file has a second root with the five
steps in the light theme. Signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: the board rendered in
WebKit in both themes with the five steps, the error states, progress, both summaries, the menu and the console echo drawn;
the wizard itself is not built yet), recorded in `docs/design/m13-tapeout-shuttle-ui-conformance.md`. `canvas.json` places it below the M10 boards. No PNG renders yet.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Export for Shuttle | `ShuttleExport.dc.html` | File > Export for Shuttle… wizard: Program (profiles with version, PDK, source and verification badges; other-PDK profiles disabled), Design (top cell, tiles, die area, forbidden and pin layers, pin template), Metadata (info.yaml form, edited in place), Checks (sign-off table in the program's names with the stub-port note), Export (folder kind, `.zip`); errors VAPWR without analog pins, top mismatch, refused folder, symbolic link; progress with Cancel; not-ready and ready summaries; the File menu entry, the iPadOS note and the console echo | none yet |

The M2, M3 and M4 boards use the forge tokens as CSS variables on the root element: set `data-theme="light"` on it for the
light theme. The layout canvas and everything drawn on it keep the dark tokens in both themes (as the M1 shell does).
Numbered purple pins are annotations, not UI; the "Notes for SHELL" under each board explain them. Each board says
which command every control issues.

Each `.dc.html` is self-contained HTML (inline styles; the M2 boards add one shared `<style>` block with the tokens):
colors, sizes and spacing can be read directly. PNG renders are in `docs/images/ui/`: the M2, M3 and M4 boards are rendered at
1x in both themes (`<board>.png` dark, `<board>-light.png` light) with WebKit (macOS Quick Look for M2; a 1440 px
WKWebView snapshot for M3 and M4, the light one with `data-theme="light"` on the root), fonts from `assets/fonts/`.

## M9 LVS board

Design D23 of `openspec/changes/m9-lvs-simulation` (task 17.1, LVS half). Drafted in round 9 in the M2–M4 board format
(shared token `<style>` block, numbered annotation pins, "Notes for SHELL"); signed off 2026-12-04 by the user (delegated;
checked on the user's M3 Pro: the board rendered in WebKit, and the built LVS chip and result browser compared with it after a
matching and a mismatching `lvs -layout` run of sky130A `inv_1`), recorded in `docs/design/m9-ui-conformance.md`. `canvas.json` places it below the M10 plot and route boards.
The Waveforms board (`Waveforms.dc.html`, M9 round 10, task 17.1) was drawn in the same format and signed off 2026-12-05
by the user (delegated; rendered in WKWebView in both themes on the user's M3 Pro, notes in
`docs/design/m9-ui-conformance.md`); `canvas.json` places it beside the LVS board. No PNG renders in the repository yet.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| LVS results browser | `LVS-Browser.dc.html` | top bar with the six-state LVS chip (activating it opens the browser); browser card over the canvas with pairs in queue order (status, device and net counts, flattened / black-boxed markers), mismatch groups (net and device fragments by circuit), pin table, property errors, the raw `comp.out` tab, Clear highlights; a probed net outlined on the canvas; not run / running / stale body states; the Schematic tab's Run LVS and the probed wire | none yet |
| Waveforms viewer and Simulate | `Waveforms.dc.html` | top bar with the live Simulate button and the Waveforms tab; viewer card over the layout canvas (title with the job, Probe, Mode, Fit, Clear, ✕; plot with SI-prefixed x ticks, cursors A and B, the readout line with ΔX and 1/ΔX; trace table Trace / A / B / ΔY, a live trace dashed); a trace's net outlined on the canvas; the engine-unavailable tooltip; testbench panel with Run, Run corners, Simulate schematic; complex display modes; decimated drawing with a glitch; run-set table, corner states, Monte Carlo histogram with the spec limit and yield | none yet |

## M10 digital-flow boards

Design D14 of `openspec/changes/m10-digital-flow` (task 7.1; Q-DIGITAL-33). Drafted in round 1 in the M2–M4/M10 board
format (shared token `<style>` block, numbered annotation pins, "Notes for SHELL"); the design review sign-off is the
user's and is pending, recorded in `docs/design/m10-digital-flow-ui-conformance.md`. `canvas.json` places it below the
M9 LVS board. `DigitalFlowRun.dc.html` (R2) and `DigitalResults.dc.html` (R3) follow. No PNG renders yet.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Digital blocks | `DigitalBlocks.dc.html` | Blocks side panel (representation chip, PDK, warnings, abstract-only and other-PDK rows); Block Inspector (views and attachments with size and hash, pins with direction and use, supply pins, checks, metrics); Import Block sheet (source picker run `final/` / `MACROS` entry / loose files, inferred views with correction, check results, abstract-only warning, progress with Cancel); Place Block dialog (µm position, the eight DEF orientations, instance name, grid refusal with nearest positions); Supply panel (per-instance map, check results, strap action); halo overlay; the Digital menu and the iPad-width note (import disabled, DIGITAL-BLOCK-011); console echo | none yet |
| Digital flow runs | `DigitalFlowRun.dc.html` | Flow Designs list (configuration file, last status, active run, configuration picker) and New flow design; configuration editor (key table with value text, type, default, documentation, ■ wrong type with Save disabled, ▲ unknown key, filter, all-variables toggle, key detail); read-only banners (Tcl, DIGITAL-CONFIG-028); LibreLane installations sheet (mode, location, version, tested / untested / unusable, DIGITAL-RUN-002); launch sheet (installation, PDK and library, step range, jobs, argument vector, run folder, DIGITAL-RUN-025); untested-version warning and consent dialog; progress view (step, fraction, log tail, counts, live metrics) and the indeterminate state; cancel escalation; close-with-active-run dialog; the Digital menu's run items and the iPad-width note | none yet |
| Digital flow results | `DigitalResults.dc.html` | Runs window: run list and the Summary (facts, argument vector, sign-off table with pass / fail / missing), Metrics (grouped, dimension columns, history), Logs (filters, paged mode), Violations (by category, next and previous, show on layout, DIGITAL-RESULT-002) and Compare (baseline, changes with direction, configuration and environment, DIGITAL-RESULT-029 notice) tabs; Export Macro dialog with pre-export findings | none yet |

## M13 operations and onboarding boards

Design D16 of `openspec/changes/m13-operations` (tasks 14.1, 14.2). Drafted in round 1 in the M2–M4/M10 board format (shared
token `<style>` block, numbered annotation pins, "Notes for SHELL"); each file has a second root that repeats every state in the
light theme. Signed off 2026-12-06 by the user (delegated; checked on the user's M3 Pro: both boards rendered in a 1440 px
WKWebView in both themes with every D16 state drawn and nothing clipped), recorded in `docs/design/m13-operations-ui-conformance.md`.
`canvas.json` places them below the M10 digital-flow boards. No PNG renders yet. iPadOS screens are M14 (Q-TAPEOUT-155).

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Operations | `Operations.dc.html` | first-launch "Privacy and updates" sheet over the main window; Settings > Privacy (crash-report mode, local crash report list with Show and Delete, Delete All, usage statistics with View Pending Data and Delete Queued Data, Preview) and its administrator-locked state; the preview sheet with the exact bytes (crash report, usage statistics, update check); next-launch "Hefesto quit unexpectedly" dialog; Settings > Updates; update available, downloading, ready to restart, tampered-update error, the `.deb` notice; system-requirement message with one and several items and the below-recommendation notice; the console echo | none yet |
| Onboarding | `Onboarding.dc.html` | New Project wizard (Template cards per PDK, PDK with Install, Location with the invalid-name and folder-not-empty errors, Settings, Review with the command line, creating, failure); File > New Project… and the Welcome window entries (New Project…, Open Example…, Tutorials); Help > Command Reference browser; tutorial panel (step with hint, failed check explained, completed); the console echo | none yet |

## M13 plugins board

Design D18 of `openspec/changes/m13-plugins` (task 17.1; Q-PLUGIN-23). Drawn in round 2 in the M2–M4/M10/M11 board format
(shared token `<style>` block, numbered annotation pins, "Notes for SHELL"); the file has a second root that repeats every
state in the light theme. Signed off 2026-12-15 by delegation under the user's rule of 2026-12-04 (checked in a 1440 px
WKWebView in both themes, every D18 state drawn, nothing clipped), recorded in `docs/design/m13-plugins-ui-conformance.md`.
`canvas.json` places it in its own band at y 60000, below every M10, M11 and M13 board. No PNG renders yet. iPadOS screens are M14.

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Plugins | `Plugins.dc.html` | Plugin Manager from Options > Plugins…: Installed tab (active, dependency, update available, unsigned, disabled, faulted rows; details with permissions, extension points, commands, dependencies and the native-plugin statement; Disable, Revoke Permissions, Check for Update, Uninstall…), Catalogs tab (official catalog disabled, verified local catalog, PLUGIN-CAT-001 signature failure, entries, Add Catalog…, Check Now, automatic checks), Developer tab (developer mode, extra roots, Reload Script Plugins, script limits); consent sheets for `publisher`/native, `unsigned`/script (warning-styled `process.exec` and unlisted `network:` host) and `hefesto`/built-in; update consent with a new permission and a changed key; post-crash prompt; developer-mode status-bar segment; safe-mode banner; a plugin panel docked beside the DRC panel with every node type | none yet |

## M10 reliability boards

Design D12 and D13 of `openspec/changes/m10-reliability` (task 13.1; Q-RELIABILITY-23, Q-RELIABILITY-25). Drawn in round 1 in the
M2–M4/M10/M13 board format (shared token `<style>` block, numbered annotation pins, "Notes for SHELL"); each file has a second root
that repeats every state in the light theme. Design review: delegated 2026-12-27 (user's standing rule; recorded as delegated, not a
personal sign-off; checked in a 1440 px WKWebView in both themes, every D12/D13 state drawn, nothing clipped),
recorded in `docs/design/m10-reliability-ui-conformance.md`. `canvas.json` places them in their own band at y 68000, below the
plugins board. No PNG renders yet. iPadOS screens are M14 (Q-RELIABILITY-25).

| Board | File | Screen states | Renders (`docs/images/ui/`) |
|---|---|---|---|
| Reliability runs | `ReliabilityRun.dc.html` | Reliability menu with the Heat Map submenu (run available; no run yet); IR Drop… dialog prefilled from the setup file (static), dynamic with window, step and method, and a supply without a source point (REL-IR-001, Run disabled); EM Check… dialog for sg13g2 (nets, current source, IR run, temperature from the setup file, r_warn, rule chip, modelling limitations) and for sky130A without rules (REL-EMR-020 banner, Import Rule File…); progress with Cancel; the console echo; the per-cell setup editor (supplies, polarity choice, source points with R_s, defaults); the Reliability window's Runs tab (result chips, ▲ stale badges, estimated qualifier, details, actions), empty state, app-storage notice and delete confirmation | none yet |
| Violation browser | `ReliabilityBrowser.dc.html` | Violations tab for an EM run: counts per status and per net, filters (net, layer, status, metric), step with F8 / Shift+F8, sortable columns in report order, details with the five metrics and the cross-probe actions; IR run with devices over budget and the per-supply summary; stale notice, no-row and no-run states; Mark Reviewed sheet, a note carried from the previous run, no display name (author ""); cross-probe menu and "No schematic net for VDD"; Show Current in the waveform viewer with the value and limit lines; the layout-selection filter | none yet |
| Heat map, EM rules and 3D | `ReliabilityHeatMap.dc.html` | em.ratio heat map on the layout canvas (toolbar with dataset, opacity, range, log, Export PNG…, Off; legend with thresholds and run id; hover readout; hatched unchecked item; selection above the overlay); the zoomed-out chip with 8×8-pixel worst-item markers; ir.drop with the sequential map, user range and node tile regions; the time cursor with Worst Time linked to the waveform viewer; Reliability > EM Rules… for sg13g2 (effective file, precedence, rules, limit over temperature, `emrules show`, REL-EMR-006 on an override) and for sky130A ("SkyWater publishes no electromigration limits" with Import Rule File… and the import result); the 3D tab's Electromigration and IR drop entries with the Dataset stepper (em.ratio, em.density, em.cut; ir.drop, ir.current), the stale notice (VIEW3D-OVERLAY-005) and a missing run | none yet |
