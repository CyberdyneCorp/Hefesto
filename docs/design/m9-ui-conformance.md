# M9 UI conformance

How the M9 desktop items match the forge design system (`openspec/specs/hefesto-design-system/spec.md`, decision P-23)
and the M9 boards (`openspec/changes/m9-lvs-simulation/design.md` D23). This file is seeded with the LVS rows (task
17.1, LVS half, and task 17.2, LVS half); the Waveforms rows (`Waveforms.dc.html`, the Simulate button, the testbench
panel, the Waveforms tab, run-set, corner and Monte Carlo views, the stale M8 labels) were added in round 10 (sections "Waveforms ..." below).

Every row names one element, how the shell implements it, and any gap with its reason. Where Raven cannot match the
board, the shell does the closest faithful thing and the gap is recorded here; a gap that needs a Raven change is also
reported as an open item (proposed upstream, never patched locally).

Owner: SHELL (task 17.2), DESIGN (task 17.1). Status values:

- **done**: seen in a capture of the product app and matching the board within the noted tolerance.
- **model**: the headless view model and its command lines are built and unit-tested (`tests/unit/shell/lvs_*_test.cpp`); the Raven widget that shows it is built but no capture was compared with the board yet.
- **later**: shown disabled; the function arrives in the round or milestone named.
- **todo**: not built yet.

Nothing is claimed from code reading alone: a row is **done** only after a capture of the product app (`hefesto ...
--capture`) was compared with the board, on macOS and Linux, as in M1–M8.

## Board review (DESIGN + SHELL, task 17.1)

Round 9 (branch `m9-round9-lvs-shell`, 2026-12-02; SHELL session, on neither LVS team). `docs/design/mockups/LVS-Browser.dc.html`
was drawn in the M2–M4 board format (the M3-DRC-Status token block, numbered annotation pins, "Notes for SHELL") from
design D23, the `lvs-command` requirements "Result browser", "Cross-probing" and "LVS status chip", and the round-4
chip as landed. The board was reviewed against those sources and the DRC browser (`DRC-Browser.dc.html`), whose
patterns it reuses (virtual rows, a probe zooms with `box values …; findbox zoom`, every control names its command):

| Board part | Source | Review finding |
|---|---|---|
| Six-state chip (`LVS not run`, `LVS match`, `LVS mismatch (<n>)`, `LVS error`, `LVS cancelled`, `LVS stale`) with ◆ ● ■ ■ ▲ ▲ | "LVS status chip"; round-4 shapes (`lvs_chip`) | Keep. The chip is a button (it was text in round 4): activating it opens the browser. |
| Browser as a card over the canvas, top right, under the DRC stepper | D23 ("cross-probe highlights reuse the M2 highlight layer"); the canvas stays visible while probing | Keep. A docked panel (like the DRC browser) needs the panel host to know a new dock; the card needs none. Revisit with the user at the sign-off. |
| Pair rows in queue order: status, `<d1>/<d2> devices · <n1>/<n2> nets`, flattened / black-boxed | "Result browser"; `lvs::BrowserPair` | Keep; matches "Navigate to failing cell". |
| Mismatch groups (net and device fragments by circuit), pin table, property errors | "Result browser" | Keep. Groups start open, pins and properties closed. |
| `comp.out` tab | "Result browser" (the raw log) | Keep. |
| Probe highlight outline on the canvas and zoom | "Cross-probing", scenario "Highlight unmatched net"; ui-feedback-and-highlights "Highlight layer and clients" | Keep: client `lvs-probe` on the highlight layer, white outline (style 6, outline highlights). |
| Clear highlights | "Cross-probing" (`lvs probe clear`) | Keep. |
| Schematic tab Run LVS and the probed wire | schematic-simulation-integration "Schematic-driven LVS command", "Schematic to layout cross-probing" | Keep: top bar button beside Netlist; `schematic hilight wire|instance` in the Schematic tab. |
| Running state | "Execution model"; the M5 Interrupt card as landed in round 4 | Keep; no new card. |

**Sign-off:** signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: `LVS-Browser.dc.html` rendered in a
1440 px WKWebView in both themes; on the macos-release build of origin/main dc857f0c, sky130A `inv_1` was extracted and run
through `lvs -layout sky130_fd_sc_hd__inv_1 <netlist> setup.tcl` against a matching and a mismatching netlist, and the chip
(`● LVS match`, `■ LVS mismatch (1)`, `▲ LVS stale`), the result browser card (title, Clear highlights, ×, summary with shape,
Pairs and comp.out tabs, pair rows with status shapes and counts, black-boxed device pairs, the first failing pair opened with
its net groups by circuit and the pin count) and a probed net (`lvs probe net 1 A` echoed, the view zoomed, the net outlined on
the highlight layer) were compared with the board). No board changes asked for. Task 17.1 stays unticked for its Waveforms
half. No PNG render exists yet (`docs/images/ui/m9-lvs-browser.png`, `-light`): open item.

Conformance notes from that check (small deltas, not board changes): the DRC and LVS chips are left out of the top bar at a
1440 px window (they appear at 1700 px; the board draws them at 1280); the pair names and the Detail column are cut without an
ellipsis ("sky130_fd_sc_hd__inv_1 vs sky1", "devices" cut to "jevices"); the Status column of a net row shows "ircuit 1 ·
group 1" cut at the left. Fixed on branch `signoff-fixes-2026-12-04`: a hidden top-bar group frees its gaps and the "undo off" chip takes room only while shown, so the chips stay at 1440 px; the browser's cells end in "…" where their column cuts them.

Open gap seen in the same check (task 17.2, not the board): selecting a net row in the browser runs `lvs probe net 1 A` and
then `box values …; findbox zoom`, which moves the undo mark, and the chip and browser turn to `▲ LVS stale` ("An input of
sky130_fd_sc_hd__inv_1 changed after this run") although nothing was edited. This is the coarse signal that decision SO-1 (A)
of `docs/decisions/m9-decision-table.md` (`UndoLog::changes_cell_since`, approved 2026-12-04, not implemented yet) removes. Repro: open sky130A `inv_1`, `extract all;
ext2spice lvs; ext2spice -o inv.spice`, edit the netlist so a pin differs, `lvs -layout sky130_fd_sc_hd__inv_1 bad.spice
setup.tcl` (an empty setup file), open the chip's browser, click "Net: A".

## Top bar

| Element | Implemented as | Status / gap |
|---|---|---|
| LVS status chip, six states and shapes | `lvs_chip(lvs::layout_chip(...))` (round 4, `lvs_status.cpp`); `MainWindow::build_lvs_chip` (`lvs_window.cpp`) paints it with `paint::chip`, wide enough for `■ LVS mismatch (8888)` | model: "The LVS chip's six states" (`lvs_flow_test.cpp`); no capture yet |
| Chip activation opens the browser | the chip is a `Role::button`; click toggles the card (`show_lvs_browser`); accessible name = the label | model; no capture yet |
| `LVS stale` after a layout edit | `LvsEditWatch` (round 4) | model: "Edit after a match" (`lvs_probe_test.cpp`) |
| `LVS stale` after a schematic input edit | `LvsSchematicWatch` (undo mark of each open schematic) → `lvs::note_input_edit` (LVSCMD) | model: "A schematic input edit makes the chip stale" |
| Run LVS (Schematic tab) | top bar button beside Netlist, in the group that gives way first; `schematic lvs -layout <cell>` (SCHEM's schematic LVS command: the active schematic, its PDK's netgen setup; M9 R9 integration) as a typed line (`schematic_lvs_line`), then opens the browser | model: "Run LVS from the Schematic tab" |

## Result browser card

| Element | Implemented as | Status / gap |
|---|---|---|
| Title `LVS · <document>`, Clear highlights, ✕ | `LvsPanel::build_header` (`lvs_panel.cpp`) | todo: capture |
| Summary with shape | `LvsBrowser::summary` | model: "Navigate to failing cell" |
| Not run / running / stale notices | `lvs_browser_state`, `lvs_browser_notice` | model: "Pair status shapes and the browser body" |
| Pair rows, counts, markers, queue order | `LvsBrowser` rows from `lvs::browser_model` | model: "Navigate to failing cell" |
| Mismatch groups, pin table, property errors | `LvsBrowser` sections (virtual Raven Table, 3 columns) | model: "The browser lists mismatch groups, pins and property errors" |
| `comp.out` tab | second Table, one row per log line, monospace | todo: capture |
| A new result keeps the open pairs; the first failing pair opens | `LvsBrowser::set_result` | model: "A new result keeps the open pairs" |

## Cross-probing

| Element | Implemented as | Status / gap |
|---|---|---|
| Row → `lvs probe net|device|pin <circuit> <name> [<cell>]` | `LvsBrowser::command` run through `run_line` (LVSCMD's command: echoed, logged, replayable) | model: "Browser rows cross-probe through the lvs probe command" |
| Layout highlight on the M2 highlight layer | `LvsShellLink::sync_probe` after every command draws `lvs::Session::probe`: `LvsLayoutHighlight`, client `lvs-probe`; areas from a hierarchical connectivity search at each place's point (`lvs_probe_areas`) | model: "Highlight unmatched net", "A probe outside the shown layout highlights nothing" |
| Zoom to the bounding box | `box values <i>; findbox zoom` | model: "Highlight unmatched net" (the bounding box) |
| Schematic-side object → layout partner or `no layout counterpart` | resolved by LVSCMD's `lvs probe` (`find_partner`); the shell shows `<Kind> <name>: no layout counterpart` when the probe has no layout place | model: "A probe outside the shown layout highlights nothing" |
| Schematic highlight in the Schematic tab | `schematic_probe_lines` → `schematic hilight clear; schematic hilight wire <i>` / `instance <name>`, when the tab shows the place's document | model: "A probed schematic place is highlighted in the Schematic tab"; opening or descending to another document is SCHEM's API (open item) |
| `lvs probe clear` | Clear highlights runs `lvs probe clear`; `sync_probe` removes the highlights | model: "Highlight unmatched net" |

## Progress and replace

| Element | Implemented as | Status / gap |
|---|---|---|
| Interrupt card while a run waits | `LvsJobHost` (round 4) | model (round 4) |
| Console-panel `lvs` during a run asks to replace it | `TclConsole::hold_filter` → `LvsShellLink::intercept` | model: "Console lvs during a run asks to replace it" (regression test of the round-4 open item) |

## Screenshots

No capture was taken in this round: this Mac has no Vulkan SDK, so the desktop app cannot be built here, and the
captures come from the CI desktop legs. A capture step for the LVS browser (an LVS run of a Hefesto-authored netlist
pair, the chip clicked, a fragment row selected) needs an edit of `.github/workflows/ci.yml` (shared file): open item.

## Waveforms board review (DESIGN + SHELL, task 17.1, M9 R10)

Round 10 (branch `m9-round10-waveforms`, 2026-12-05; SHELL/SCHEMSIM session, on neither LVS team).
`docs/design/mockups/Waveforms.dc.html` was drawn in the M2–M4 board format (the LVS board's token block, numbered
annotation pins, "Notes for SHELL") from design D23 and the `simulation-ui-and-crossprobe` requirements "Waveform viewer
layout", "Axes, units and complex display", "Cursors and readouts", "Waveform rendering performance", "Live waveforms
during a run", "Highlighting the layout net of a trace", "Probing a layout net" and "Simulate button":

| Board part | Source | Review finding |
|---|---|---|
| Viewer as a card over the layout canvas, opened by the Waveforms tab | D23; the LVS browser card pattern; the layout stays visible for the cross-probe | Keep. One panel this round (the spec's stacked panels are a later step; recorded as a gap below). |
| Plot: SI-prefixed x ticks, unit at the top left, cursors A and B | "Axes, units and complex display", "Tick labels"; "Cursors and readouts" | Keep. Click places A, secondary click B. |
| Readout line `ΔX = 10n s`, `1/ΔX = 100M Hz`; trace table Trace / A / B / ΔY | "Period readout" | Keep. |
| Live trace: dashed swatch and "(live)" | "Live then final" | Keep. |
| Complex modes db, mag, phase, re, im | "Axes, units and complex display" | Keep; Mode cycles them on the selected trace. |
| Decimated drawing, a glitch as a vertical span | "Glitch remains visible" | Keep. |
| Cross-probe: the trace's net outlined in white on the canvas; schematic net highlighted | "Highlighting the layout net of a trace"; schematic-simulation-integration "Waveform cross-probing" | Keep: client `sim-probe` on the M2 highlight layer (outline style as `lvs-probe`). |
| Simulate disabled with `simulation engine unavailable: <reason>` | "Simulate button", "Worker missing" | Keep. |
| Testbench panel: testbenches, Run / Run corners / Simulate schematic | "Simulate button"; simulation-command `sim run` | Keep: each action a typed command line with `-wait`. |
| Run-set table, corner states, Monte Carlo histogram, spec and yield | simulation-measurements-and-statistics (SIMMEAS) | Keep on the board; the views wait for SIMMEAS's statistics (written in parallel this round). |

**Sign-off:** signed off 2026-12-05 by the user (delegated; checked on the user's M3 Pro: `Waveforms.dc.html` rendered at
1440 × 1600 in WKWebView (offscreen, `createPDF`, converted with `sips`) in the dark and the light theme and compared part by
part with the requirements above; the first render showed the testbench row's DUT running into the Corner column, the right
column's plots overflowing it, and, in the light theme, the selected trace row of the viewer card (over the dark canvas)
light on light; all three were fixed on the board (`.hf .cv{--sel:…}`, ellipsized cells, plot widths) and re-rendered
clean). Renders kept outside the repository (session scratchpad). No PNG in `docs/images/ui/` yet.

## Waveforms tab, viewer and Simulate (task 17.2, Waveforms half, M9 R10)

| Element | Implemented as | Status / gap |
|---|---|---|
| Waveforms tab enabled; `tab waveforms` | `click_view_tab` / `tab_command` → `show_waveforms` (`waveform_window.cpp`); `EditorTab::waveforms` | model: `parse_tab_command({"waveforms"})` (`schematic_panels_test.cpp`) |
| Stale "arrive in M9" labels | view-tab tooltip and accessible name (`main_window.cpp`), `deferred_view_tabs`/`deferred_actions` (`view_models.cpp`), the netlist bar hint and the property card line (`schematic_view.cpp`) | done in code; capture pending |
| Simulate button: opens the testbench panel; disabled with the engine reason | `add_simulate_button`, `simulate_button_view` (`sim_simulate.hpp`), refreshed after each command | model: "Worker missing", "The Simulate button opens the testbench panel" |
| Testbench panel | `TestbenchPanel` (`waveform_panel.cpp`) over `testbench_panel_view` | model; capture pending |
| Traces from a job's vectors, legend, refused scale mix | `WaveformViewer::add`, `legend` (`waveform_model.hpp`); `load_latest_job` takes the newest running or ended job with vectors | model: "Corner overlay", "A plot of another scale type is refused" |
| Tick labels, cursors, ΔX, 1/ΔX, ΔY | `si_label`, `WaveformViewer::readout` | model: "Tick labels", "Period readout" |
| Complex display | `ComplexMode`, `displayed`, Mode button | model: "Complex display modes" |
| Decimated rendering | `decimate` (min/max per pixel column), drawn by `WaveformPanel::paint_trace` | model: "Glitch remains visible", "Few samples are drawn as they are" |
| Live traces | `WaveformViewer::update_job(…, final)`, `LiveTraces` (≤ 10 updates/s); since M9 R11 from `sim::JobRecord::live` (≤ 4 000 000 points per vector, R10-SHELL-2), polled each frame while a job is active (`poll_sim_jobs`) | model: "Live then final", "A running transient is drawn from its streamed points, then from its stored vectors", engine "A running job's streamed points are kept before it ends", "Streamed points beyond the limit", "vectors_reset voids the streamed points kept so far"; no capture of a running job (no engine on the desktop legs) |
| Trace → layout net | `trace_layout_highlight` (sim::trace_highlight + the LVS probe's connectivity search), client `sim-probe` | model: "Trace to layout", "Current trace has no layout net", "A window rooted at another cell highlights nothing" |
| Trace → schematic net | `trace_schematic_lines` → `schematic hilight net <name>` (top level of the shown document) | model (code path); nets below the top level are not highlighted yet |
| Layout probe → trace (selected paint's type) | `layout_probe_target` + `selected_paint_type` → `sim::probe_vectors` | model: "The layout probe names the node on the selected paint's type" |
| Schematic probe → trace | `schematic probe -selection` (SCHEM's command) → `add_probed_vectors` | code path; capture pending |
| Viewer actions as commands (`sim view`, `sim cursor`, `sim probe -selection`) | M9 R11: `sim::Session::viewer` set by the window (`viewer_hook`, `waveform_commands.hpp`); headless keeps the window error | model: `waveform_commands_test.cpp` (both paths); seen in a capture (below) |
| Stacked panels, pan/zoom input, iPad gestures | M9 R11: panels as bands of the plot sharing the x axis (`sim view panel add`, `remove`), y axis lin/log; pan/zoom input and iPad gestures not yet | stacked panels: model and capture; input: later |
| Viewer state persistence | M9 R11: `simulations/<tb>/views.json` (`waveform_views.hpp`), restored when a testbench becomes current, written on change; placeholders `missing: <vector> [<job>]` | model: "Deleted job", "A viewer's state is saved to views.json and restored", "Oversized views file" |
| Run-set, corner, Monte Carlo and yield views | M9 R11: Run set button → `RunSetPanel` (`runset_panel.cpp`) over `runset_view` (`sim::evaluate_run_set`, `run_set_matrix`, `histogram`, `wilson_yield`): point table with state shapes, corner verdicts, histogram with limit lines, spec rows and the yield line | model: `runset_view_test.cpp` (sweep, corners, Monte Carlo); no capture (a run set needs an engine) |

## Waveforms screenshots

GUI check of 2026-12-05 by the user (delegated; checked on the user's M3 Pro, macos-debug build of this branch against
MoltenVK's headers; the app's own `--capture` frame buffer, no screen capture, no key events): `hefesto --theme dark|light
--width 1440 --height 900 --run 'sim import tran.raw; tab waveforms' --press 640,300 --capture waveforms-<theme>.ppm`, with a
Hefesto-authored 2001-point transient raw file (`v(in)` pulse, `v(out)` its inverted RC response). Seen and compared with
the board: the Waveforms tab selected in the segmented control; the viewer card over the layout canvas with
`Waveforms · <date>-import`, Probe, Mode, Fit, Clear, ✕, the notice `Stored results`; both traces with x ticks `0 4n 8n 12n
16n 20n` and the unit `s`; the press placed cursor A (`A 4.231n s   B –`) and the trace table showed `v(in) 0 V` and
`v(out) 1.8 V` at A; the light theme keeps the dark plot over the light card. Deltas (not board changes, open for the next
SHELL round): the trace table has no color swatches (the board draws them); each trace is scaled to its own y range (the
board shares one y axis per panel); the first capture (card 520 px) was cut by the canvas of a 900 px window with the
Console open, fixed in this round (card 440 px, plot 180 px) and re-captured. Not checked here: the Simulate button and
testbench panel (hidden in the 1440 px top bar's narrow-width group, no engine on this Mac) and a cross-probe on a layout
(no simulated layout job without `hefesto-simd`). Captures kept in the session scratchpad (`gui/waveforms-dark.png`,
`gui/waveforms-light.png`).

The CI capture step for `waveforms-<leg>.ppm` and `lvs-browser-<leg>.ppm` needs an edit of `.github/workflows/ci.yml`
(owned by beta-exit): open item with the exact step in the round-10 report.

## Views, live points and LVS-browser capture (task 17.2, M9 R11)

CI capture step (M9 R11, `ci.yml` desktop legs, not gating): "Capture the LVS browser, a layout cross-probe, the Simulate
panel and the viewer commands" uploads `lvs-browser-captures-<leg>` with `lvs-browser-<leg>.ppm` (EX-026's `ex` in the
exttest technology against the netlist Hefesto's `ext2spice lvs` writes for it, `lvs probe net 1 d`, a click on the
chip), `simulate-<leg>.ppm` (a click on the Simulate button; its panel, or the disabled tooltip without an engine) and
`views-<leg>.ppm` (`sim import`, `sim view panel add 2`, `sim view trace add $j tran1 v(out) -panel 2`, `sim cursor a 1n`).

GUI check of 2026-12-22 by the user (delegated; checked: the macos-debug build of branch `m9-round11-views` on this Mac,
the app's own `--capture` frame buffer at 1920 x 1000 requested (the window is limited to the 1728-point screen), no
screen capture, the scripted pointer of `--input` only; dark and light themes):
- LVS browser: `lvs -layout ex ex_ref.spice setup.tcl` matched (`Netlists match uniquely.`); the chip showed `● LVS match`,
  a click on it opened the card `LVS · ex` with `● clean · 1 pair`, Pairs and comp.out tabs and the row `ex vs ex ● match
  1/1 devices · 4/…`; `lvs probe net 1 d` outlined the net's place on the highlight layer (the exttest technology has no
  display styles, so the canvas shows the outline only). Matches the board's browser card.
- Viewer commands: two stacked bands sharing the x axis (ticks `0 400p 800p 1.2n 1.6n 2n`, unit `s`), `v(out)` drawn in
  the second band, cursor A at `1n` (`A 1n s`, the table's A column `1.8 V`), the Run set button in the header. In the
  light theme the plot stays dark over the light card, as before.
- Not seen here: the Simulate panel (at 1728 points the top bar hides the group that holds the Simulate button; the CI
  capture at 1920 x 1000 under Xvfb shows it), the run-set card and a running job's live traces (no engine on this Mac),
  and a simulation cross-probe on a layout (needs a simulated layout job).
Captures kept in the session scratchpad (`r11views/gui/*.png`). Deltas, none asked as board changes: the divider between
bands uses the border token, which is light in the light theme over the dark plot.

CI: `ci.yml` run 51069746960 (branch `m9-round11-views`, every job green); artifact `lvs-browser-captures-linux-x64-gcc-latest` (job 157722100180) shows the LVS browser card with `ex vs ex ● match` and the probed net's outline, and the Simulate panel with the row `tb_capture` and Run / Run corners (the Simulate button is shown at 1920 points).
