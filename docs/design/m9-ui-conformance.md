# M9 UI conformance

How the M9 desktop items match the forge design system (`openspec/specs/hefesto-design-system/spec.md`, decision P-23)
and the M9 boards (`openspec/changes/m9-lvs-simulation/design.md` D23). This file is seeded with the LVS rows (task
17.1, LVS half, and task 17.2, LVS half); the Waveforms rows (`Waveforms.dc.html`, the Simulate button, the testbench
panel, the Waveforms tab, run-set, corner and Monte Carlo views, the stale M8 labels) are added by a later round.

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
