# M10 reliability UI conformance

How the M10 reliability desktop screens, the Reliability menu and window, the IR Drop and EM Check dialogs, the setup editor, the runs list, the violation browser, the 2D heat map with its time cursor, the EM rules panel and the 3D tab's reliability entries, match the forge design system (`openspec/specs/hefesto-design-system/spec.md`) and their reference boards `docs/design/mockups/ReliabilityRun.dc.html`, `docs/design/mockups/ReliabilityBrowser.dc.html` and `docs/design/mockups/ReliabilityHeatMap.dc.html` (`openspec/changes/m10-reliability/design.md` D12, D13; Q-RELIABILITY-23, Q-RELIABILITY-25). Same format and rules as [m10-plot-route-ui-conformance.md](m10-plot-route-ui-conformance.md), [m10-3d-ui-conformance.md](m10-3d-ui-conformance.md) and [m13-plugins-ui-conformance.md](m13-plugins-ui-conformance.md).

Every row maps one requirement or scenario of the living specs that has a user interface (`reliability-visualization`, `reliability-em-rules`, `reliability-ir-drop`, `reliability-em-check`) to the board element that draws it (board and pin), the `hefesto-design-system` pattern it follows, the view model that will implement it and the test that will check it. SHELL fills in the view-model, test and status columns as tasks 13.2–13.7 land; where Raven cannot match a board, the shell does the closest faithful thing and the gap is recorded here. If SHELL finds an element missing from a board, DESIGN draws it first and the row says so. Layer colors come from the display styles, never from theme tokens; the heat-map colours come from the shared colour maps of the 3D view (design D12), not from theme tokens either.

Owner: DESIGN (task 13.1: the boards, the tables below and the board review). SHELL fills in "View model", "Test" and "Status" (tasks 13.2–13.7) and records the manual runs on Linux and macOS. Status values as in the M10 and M13 records: **done** (seen in a capture of the product app and matching the board), **partial** (built, gap recorded), **model** (the toolkit-free view model is built and unit-tested; the Raven screen is not wired yet), **todo** (not built yet), **M14** (iPadOS, deferred by Q-RELIABILITY-25). Nothing is claimed from code reading alone.

## Sign-off

- [x] Design review (task 13.1): delegated 2026-12-27 (user's standing rule; recorded as delegated, not a personal sign-off). What was checked: the three boards rendered in a 1440 px WKWebView (macOS, headless snapshot) in both roots, the dark one and the light one (`ReliabilityRun.dc.html` 2 × 2960 px, `ReliabilityBrowser.dc.html` 2 × 2220 px, `ReliabilityHeatMap.dc.html` 2 × 3620 px), with no element extending past its root and no text clipped by an `overflow:hidden` box; every D12/D13 state in the tables below is drawn. Three layout defects found in the first renders were fixed and re-rendered before sign-off: the dynamic IR dialog's supplies table ran past the dialog edge, the time strip's Worst Time button was cut at the panel edge, and the segmented controls on the canvas lost their selected-state contrast in the light root (the canvas now keeps the dark selection token in both themes). Cards and sheets follow the theme while the canvas keeps its dark tokens. No screen of the app exists yet, so none was compared.

## Boards (DESIGN, task 13.1)

Drawn on 2026-12-27 (M10 reliability round 1, branch `m10-reliability-round1`) in the M2–M4/M10/M13 board format: the shared forge token `<style>` block and the 1.6 px stroke icon set copied from the M13 plugins board (dark and light through `data-theme` on the root; a second root repeats every state in the light theme), nine added icons (filter, sort, cube, image, note, wave, heat, schematic, time), a hatch pattern for unchecked items and the two shared colour ramps (`vir` for the sequential map, `emr` for the em.ratio bands), numbered annotation pins and "Notes for SHELL" under each board, every control naming the command or setting it drives. Example data follow the specs: cell `core` on sg13g2, nets VDD and VSS, runs `20261106-143000-core-irdrop` (and its `-2` sibling), `20261106-151200-core-em`, rules `JMAXM2`, `JMAXVIA1`, the failing via1 R17 with ratio 1.2500.

| Board | File | States drawn |
|---|---|---|
| Reliability runs | `ReliabilityRun.dc.html` (1440 × 5920: two roots of 2960) | Reliability menu and Heat Map submenu, with a run and with no run (pin 1); IR Drop… static (2); dynamic with REL-IR-001 (3); EM Check… sg13g2 (4) and sky130A without rules (5); progress with Cancel (6); console echo (7); setup editor (8); empty Runs tab, app-storage notice, delete confirmation (9); Reliability window, Runs tab with stale badges and details (10) |
| Violation browser | `ReliabilityBrowser.dc.html` (1440 × 4440: two roots of 2220) | counts (pin 1), filters (2), stepping (3), sortable table (4), details and cross-probe actions (5); IR run (6); stale, no-row and no-run states (7); Mark Reviewed (8); carried note and no display name (9); cross-probe menu and unresolved target (10); Show Current in the waveform viewer (11); layout-selection filter (12) |
| Heat map, EM rules and 3D | `ReliabilityHeatMap.dc.html` (1440 × 7240: two roots of 3620) | em.ratio heat map with toolbar (pin 1), legend (2), readout (3), hatched unchecked item (4), selection above the overlay (5); zoomed out with 8×8-pixel markers (6); ir.drop with the sequential map and node tile regions (7); time cursor with Worst Time (8); linked waveform cursor (9); EM rules panel sg13g2 (10); sky130A gap with Import Rule File… and the import result (11); 3D Electromigration with the Dataset stepper (12); 3D IR drop (13); 3D stale and missing notices (14) |

Renders in `docs/images/ui/` (`m10-reliability-run.png`, `m10-reliability-browser.png`, `m10-reliability-heat-map.png`, `-light`) are not made yet; the review snapshots were not committed.

## Entry points, dialogs and runs (D13; tasks 13.2, 13.3)

| Requirement / scenario | Board element (pin) | Spec pattern (`hefesto-design-system`) | View model (planned) | Test (planned) | Status |
|---|---|---|---|---|---|
| `reliability-visualization` "Desktop reliability entry points": the Reliability menu with IR Drop…, EM Check…, EM Rules…, Runs, Violation Browser, Heat Map (five datasets and Off) | `ReliabilityRun` pin 1 | native menus (M4 menu-bar board); check mark for the shown dataset | `ReliabilityMenuModel` | view-model test | todo |
| Scenario "Heat map from the menu" | `ReliabilityRun` pin 1 (em.ratio checked) → `ReliabilityHeatMap` pins 1–2 (legend names the run id) | same | `ReliabilityMenuModel`, `HeatMapOverlayModel` | view-model test (task 13.2) | todo |
| Scenario "No run yet" | `ReliabilityRun` pin 1 (datasets disabled, Off checked; IR Drop… and EM Check… enabled); pin 9 (empty Runs tab) | disabled items kept in place | `ReliabilityMenuModel` | view-model test (task 13.2) | todo |
| Dialogs, runs list and browser open in a Reliability window (Q-RELIABILITY-23) | `ReliabilityRun` pin 10; `ReliabilityBrowser` pin 1 header | window with tabs (LVS and digital-flow windows) | `ReliabilityWindowModel` | CI window test on Linux (task 13.3) | todo |
| `reliability-ir-drop` "The irdrop command": the dialog runs `irdrop` in the background, with progress, cancel and the run id | `ReliabilityRun` pins 2, 3 (Command row), 6 (progress, Cancel), 7 (console echo with the id) | dialog frame; mono command; long-running card with danger Cancel | `IrDropDialogModel` over the job host | view-model test; CI window test | todo |
| "Supply definitions": polarity defaults from port `use`, user choice otherwise; REL-IR-001 for a supply with no source point | `ReliabilityRun` pins 3 (■ none, REL-IR-001 line, Run disabled), 8 (VDDA ▲ choose) | "Status is never color-only"; error line with ■ and the code | `IrDropDialogModel`, `ReliabilitySetupModel` | view-model test | todo |
| Scenario "Ports as sources" | `ReliabilityRun` pin 8 (port sources per pad, R_s) | table rows; mono coordinates | `ReliabilitySetupModel` | view-model test | todo |
| "Drop budget and violations": 5 % static, 10 % dynamic defaults | `ReliabilityRun` pins 2, 3 (Budget column and its hint) | hint text in the tertiary colour | `IrDropDialogModel` | view-model test | todo |
| "Reliability run storage": setup file `reliability/setup/<cell>.json` prefills the dialogs (Q-RELIABILITY-19) | `ReliabilityRun` pins 2 (Setup row), 8 (setup editor: supplies, sources, budgets, decap, window, method, EM temperature, r_warn) | dialog frame; segmented controls; numbers in JetBrains Mono | `ReliabilitySetupModel` | view-model test | todo |
| Storage: app storage when the project folder is not writable, and the user is told where | `ReliabilityRun` pin 9 (◆ notice with Reveal) | info banner | `ReliabilityRunsModel` | view-model test | todo |
| Scenario "Two runs in the same second" (`-2` suffix) | `ReliabilityRun` pin 10 (`20261106-143000-core-irdrop-2` row) | table rows, ids in mono | `ReliabilityRunsModel` | view-model test | todo |
| Scenario "Stale after an edit and a save" | `ReliabilityRun` pin 10 (▲ stale badge and banner naming the reason) | warning badge with shape and text | `ReliabilityRunsModel` (staleness record) | view-model test | todo |
| `reliability-em-check` "The emcheck command": defaults, r_warn range, rule file, run on the job host | `ReliabilityRun` pin 4 (Command row) | dialog frame; mono command | `EmCheckDialogModel` | view-model test; CI window test | todo |
| Scenario "Setup file supplies the temperature" | `ReliabilityRun` pin 4 (85 °C from the setup file) | hint text | `EmCheckDialogModel` | view-model test | todo |
| Scenario "No rules" (sky130A, REL-EMR-020) | `ReliabilityRun` pin 5 (▲ banner, ◇ unavailable chip, Run enabled) | warning banner; chip with shape | `EmCheckDialogModel` | view-model test | todo |
| "Modelling limitations": the EM panel states them | `ReliabilityRun` pin 4 (Limits row with the five entries) | ◆ info line | `EmCheckDialogModel` | view-model test | todo |

## Violation browser, notes and cross-probes (D12; task 13.6)

| Requirement / scenario | Board element (pin) | Spec pattern (`hefesto-design-system`) | View model (planned) | Test (planned) | Status |
|---|---|---|---|---|---|
| "Violation browser": columns status, net, layer or device, metric, value, limit or budget, ratio, location, rule id | `ReliabilityBrowser` pin 4 | table rows; numbers in JetBrains Mono; "Status is never color-only" (■ fail, ▲ warn, ● pass, ◇ unchecked) | `ViolationBrowserModel` over the stored files | view-model test | todo |
| Sort by any column, default the report order | `ReliabilityBrowser` pin 4 (Ratio ↓ header, note under the table) | sortable header with an arrow | `ViolationBrowserModel::sort` | view-model test | todo |
| Filter by net, layer, status and metric | `ReliabilityBrowser` pin 2 | dropdown inputs of the M4 boards | `ViolationBrowserModel::filter` | view-model test | todo |
| Step to next and previous (keys on desktop, buttons on iPadOS) | `ReliabilityBrowser` pin 3 (buttons, F8 / Shift+F8, "2 of 7" announced) | icon buttons with names; key hints | `ViolationBrowserModel::step` | view-model test | todo |
| Summary counts per status and per net | `ReliabilityBrowser` pin 1 | chips with shape | `ViolationBrowserModel::counts` | view-model test | todo |
| `stale` when the run is stale | `ReliabilityBrowser` pin 7 (badge, banner with the reason, Rerun) | warning banner | `ViolationBrowserModel` | view-model test | todo |
| Selecting a row zooms to the box with a 10 % margin and highlights in 2D and 3D | `ReliabilityBrowser` pin 5 (Zoom To); `ReliabilityHeatMap` pin 5 (selection above the overlay) | selection highlight of the M2 boards | `ViolationBrowserModel::select` | view-model test | todo |
| Scenario "Select violation" (iPad tap) | `ReliabilityBrowser` pins 4–5 (desktop click; same model) | — | same | M14 | M14 |
| IR runs list devices over budget | `ReliabilityBrowser` pin 6 (REL-IR-010 rows, per-supply summary) | table rows | `ViolationBrowserModel` (IR) | view-model test | todo |
| `reliability-ir-drop` scenario "Budget violation" (drop and budget per device) | `ReliabilityBrowser` pin 6 | same | same | view-model test | todo |
| `reliability-em-check` "Violation grouping" / scenario "Series segments grouped" | `ReliabilityBrowser` pin 4 (metal1 ×3, ratio 1.3000, one box) | table rows | `ViolationBrowserModel` | view-model test | todo |
| "Limit comparison" / scenarios "IHP metal2 pass and warn", "IHP via1 violation" | `ReliabilityBrowser` pins 4–5 (VSS metal2 0.8500 ▲; via1 0.500 / 0.400 per cut, 1.2500 ■) | same | same | view-model test | todo |
| "EM report file" / scenario "Row format" (per-cut values, unchecked rows last) | `ReliabilityBrowser` pin 5 (metrics per cut, no rule dimmed); pin 4 (unchecked last) | dimmed rows for missing rules | same | view-model test | todo |
| "Review notes": mark `reviewed` with a comment, stored in `review.json` | `ReliabilityBrowser` pin 8 | dialog frame; segmented control; text area | `ReviewNotesModel` | view-model test | todo |
| Scenario "Note carried to a new run" | `ReliabilityBrowser` pin 9 (◆ reviewed, from the previous run); pin 4 (Note column) | info colour with shape | `ReviewNotesModel` | view-model test | todo |
| Scenario "No display name" (author "") (Q-RELIABILITY-24) | `ReliabilityBrowser` pin 9 | key–value list in mono | `ReviewNotesModel` | view-model test | todo |
| "Cross-probing": violation to waveform / scenario "Show current waveform" | `ReliabilityBrowser` pins 5, 10, 11 (trace, value and limit lines, window shaded) | waveform viewer card of the M9 board | `ReliabilityCrossProbe` | view-model test | todo |
| Violation to schematic / scenario "No schematic" | `ReliabilityBrowser` pin 10 (◆ "No schematic net for VDD" in the status bar, nothing else changes) | status-bar segment with shape | `ReliabilityCrossProbe` | view-model test | todo |
| Layout to results | `ReliabilityBrowser` pin 12 (Selection chip, IR drop line, filtered EM items) | chip with a clear action | `ViolationBrowserModel::filter_to_selection` | view-model test | todo |
| "Touch and platform parity": desktop hover readout and context menu | `ReliabilityHeatMap` pin 3; `ReliabilityBrowser` pin 10 | tooltip; context menu | `HeatMapOverlayModel::readout`, `ReliabilityCrossProbe` | view-model test | todo |
| Scenario "Long press on iPad" | `ReliabilityBrowser` pin 10 (the same four entries on desktop) | — | same | M14 | M14 |

## Heat map, time cursor, EM rules and 3D (D12, D13; tasks 13.4, 13.5, 13.7)

| Requirement / scenario | Board element (pin) | Spec pattern (`hefesto-design-system`) | View model (planned) | Test (planned) | Status |
|---|---|---|---|---|---|
| "2D heat map": overlay above the layout layers, below selection; opacity 0–100 % | `ReliabilityHeatMap` pins 1, 5 | canvas keeps the dark tokens; slider | `HeatMapOverlayModel` (canvas pass) | headless image test (task 13.5) | todo |
| Colour maps: sequential (ir.drop, ir.current, em.density, em.cut) with user range and log; em.ratio bands neutral / `warning` / `danger`; unchecked hatched | `ReliabilityHeatMap` pins 1 (Range, Log disabled for em.ratio), 2, 4, 7 | `warning` and `danger` color tokens for the bands; hatch with a legend entry | shared colour maps with the 3D view (design D12) | headless image test | todo |
| Legend: unit, range, thresholds, run id; qualifier | `ReliabilityHeatMap` pins 2, 7, 8 | legend card of the 3D board | `HeatMapOverlayModel::legend` | view-model test | todo |
| Scenario "Violation visible when zoomed out" (8×8-pixel markers) | `ReliabilityHeatMap` pin 6 | markers with ■ / ▲ shape and colour | `HeatMapOverlayModel` (bins) | REL-VIS-02 pixel probe (task 13.5) | todo |
| Scenario "Overlay not saved" | `ReliabilityHeatMap` pin 1 (note: never changes or saves the cell) | — | `HeatMapOverlayModel` | save byte-identity test | todo |
| "Overlay datasets" / scenario "Values come from the run" (23.0 mV readout) | `ReliabilityHeatMap` pin 7 (VDD.n12 · drop 23.0 mV) | tooltip, numbers in mono | `ReliabilityDatasetReader` (one reader, Q-RELIABILITY-27) | view-model test | todo |
| Scenario "Wire split between its two nodes" (Q-RELIABILITY-14) | `ReliabilityHeatMap` pin 7 (10 mV and 14 mV halves) | — | same | headless image test | todo |
| Image export with the legend (PNG through the view export) | `ReliabilityHeatMap` pin 1 (Export PNG…) | dialog of `PlotExport.dc.html` (PNG) | view export with the legend composited | image test | todo |
| "Time scrubbing": cursor over the run window, linear interpolation, shared with the waveform viewer | `ReliabilityHeatMap` pins 8, 9 | slider; ◆ link chip | `TimeCursorLink` | view-model test | todo |
| Scenario "Jump to worst time" (4.2 ns in both views) | `ReliabilityHeatMap` pins 8 (Worst Time), 9 (cursor at 4.20 ns) | button with icon | `TimeCursorLink::worst_time` | view-model test | todo |
| EM window statistics stay fixed; ir.current follows the cursor | `ReliabilityHeatMap` pin 9 (note) | — | `TimeCursorLink` | view-model test | todo |
| `reliability-em-rules` "Rule file authoring and inspection": effective file, source, status, limit curve over temperature, project override | `ReliabilityHeatMap` pin 10 | dialog frame; key–value list; table rows; plot | `EmRulesPanelModel` | "UI explains the gap" and view-model tests (task 13.4) | todo |
| Scenario "Show rule" (`JMAXM2 wire metal2 avg/any perWidth 2@105`) | `ReliabilityHeatMap` pin 10 (`emrules show` line) | mono command | `EmRulesPanelModel` | view-model test | todo |
| "Rule source precedence" (four steps, exactly one effective file) | `ReliabilityHeatMap` pin 10 (Precedence list with the effective step) | list rows with a chip | `EmRulesPanelModel` | view-model test | todo |
| "Rule file validation" / scenario "Overlapping width ranges" (REL-EMR-006 naming both ids) | `ReliabilityHeatMap` pin 10 (■ banner on the override) | error banner with ■ and the code | `EmRulesPanelModel::validate` | view-model test | todo |
| Scenario "Unknown layer name" (REL-EMR-008, type ignored) | `ReliabilityHeatMap` pin 11 (import result) | warning banner | `EmRulesPanelModel::import` | view-model test | todo |
| "No bundled rules for sky130" / scenario "UI explains the gap" | `ReliabilityHeatMap` pin 11 ("SkyWater publishes no electromigration limits for sky130", Import Rule File…) | warning banner; primary button | `EmRulesPanelModel` | "UI explains the gap" (task 13.4) | todo |
| Scenario "sky130 without user data" (every item unchecked, REL-EMR-020) | `ReliabilityHeatMap` pin 11; `ReliabilityRun` pin 5 | same | same | view-model test | todo |
| "3D overlays" / scenario "Via colored in 3D" (danger colour, ratio 1.25, JMAXVIA1) | `ReliabilityHeatMap` pin 12 | legend card of the 3D board; Dataset stepper of the 3D record | `DatasetFieldSource` (reliability branch of the field-source factory) | "Via colored in 3D", REL-VIS-04 (task 13.7) | todo |
| Scenario "Same values in 2D and 3D" | `ReliabilityHeatMap` pins 2, 12 (same range and run id) | — | `ReliabilityDatasetReader` | "Same values in 2D and 3D" | todo |
| Dataset stepper entries ir.drop / ir.current (IR) and em.ratio / em.density / em.cut (EM); entries enabled exactly when a run binds them | `ReliabilityHeatMap` pins 12, 13 | stepper rows "Overlay dataset down/up" | `DatasetFieldSource` | CI window test "3D tab with the EM overlay" | todo |
| Scenario "Stale run in 3D" (notice naming the run, no colouring) | `ReliabilityHeatMap` pin 14 (▲ VIEW3D-OVERLAY-005 with the reason) | warning banner | `DatasetFieldSource` | "Stale run in 3D", REL-VIS-10 | todo |
| No run: entry disabled with its reason | `ReliabilityHeatMap` pin 14 (Electromigration "(needs a reliability run)", ◆ EM Check…) | disabled entry with the reason (3D record) | same | view-model test | todo |

## Accessibility labels

Every control on the boards carries an accessible name (`aria-label` on the board; the Raven accessible name in the shell), and every group a role: dialogs (`IR Drop dialog`, `EM Check dialog`, `Mark violation reviewed`, `Reliability setup editor for core`, `EM rules panel for sg13g2`), menus (`Reliability`, `Cross-probe menu for R17`), segmented controls as radio groups (`Current source`, `Analysis mode`, `Integration method`, `Nets to check`, `Review status`, `Range`, `Time value`), switches (`Log scale`), sliders with their value (`Heat map opacity`, `Time cursor` "4.20 ns"), the stepping buttons with their keys (`Next violation (F8)`, `Previous violation (Shift+F8)`), the 3D stepper (`Overlay dataset down/up`, group `Overlay dataset`, as the 3D record), legends as images naming the dataset and the run, and status lines (`role="status"` / `role="alert"`) for progress, REL-IR-001, the stale notices and "No schematic net for VDD". Icon-only buttons name their action ("Edit supply VDD", "Remove source VDD port pad W", "Undock the Reliability window"). The browser's "k of n" position and run completion are announced politely.

## Open items

- SHELL (13.2–13.7) fills in the view-model, test and status columns as they land, with the GUI comparison on Linux and macOS.
- iPadOS screens (tap readout, long-press menu, step buttons) are M14 on the same view models (Q-RELIABILITY-25).
- PNG renders of the three boards in `docs/images/ui/` are not made yet.
