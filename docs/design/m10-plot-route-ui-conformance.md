# M10 plot/route UI conformance

How the M10 plot/route desktop screens, the Export Image dialog (File > Export Image…) and the maze helper panel (Options > Maze Router), match the forge design system (`openspec/specs/hefesto-design-system/spec.md`) and their reference boards `docs/design/mockups/PlotExport.dc.html` and `docs/design/mockups/MazeHelper.dc.html` (`openspec/changes/m10-plot-route/design.md` D15, D17). Same format and rules as [m10-3d-ui-conformance.md](m10-3d-ui-conformance.md) and [m4-ui-conformance.md](m4-ui-conformance.md).

Every row names one element of a board, the `hefesto-design-system` pattern it follows, and where it is on the board. SHELL (tasks 13.2 and 13.3, round 4) adds how the shell implements each row and its status; where Raven cannot match the board, the shell does the closest faithful thing and the gap is recorded here. If SHELL finds an element missing from a board, DESIGN draws it first and the row says so. Layer colors come from the display styles, never from theme tokens.

Owner: DESIGN (task 13.1: the boards, the tables below and the board review); SHELL fills in "Shell" and "Status" in 13.2 and 13.3 and records the manual runs on Linux and macOS. Status values as in the M10 3D record: **done** (seen in a capture of the product app and matching the board), **partial** (built, gap recorded), **todo** (not built yet). Nothing is claimed from code reading alone.

## Boards (DESIGN, task 13.1)

Drawn on 2026-11-30 (M10 round 3, branch `m10-plot-route-round3-aux`) in the M2–M4 board format: the shared forge token `<style>` block copied from the M4 boards (dark and light themes through `data-theme` on the root), the 1.6 px stroke icon set, numbered annotation pins and "Notes for SHELL" under each board, every control naming the command it issues. No shell code is part of 13.1.

| Board | File | States drawn |
|---|---|---|
| Export Image dialog | `PlotExport.dc.html` (1440 × 1360) | the dialog for each format (PostScript, PNM, SVG, PNG) with its options and the exact console command; export progress with Cancel; the console echo with an interrupted export and a file that cannot be created; the File menu entry and the iPadOS note |
| Maze helper panel | `MazeHelper.dc.html` (1440 × 1580) | netlist loaded with a selection; routing in progress with Interrupt; after a run (routed nets moved, a failed net put back with its first pin last, a one-pin net kept with a warning mark); empty state; the console transcript of route, verify and the one-pin note; the Options > Maze Router check item |

Renders in `docs/images/ui/` (`m10-plot-export.png`, `m10-maze-helper.png`, `-light`) are not made yet: they are made with the round's board review (see "Sign-off").

## Export Image dialog (D17; task 13.2)

| Component | Spec pattern (`hefesto-design-system`) | Board element (`PlotExport.dc.html`) | Shell | Status |
|---|---|---|---|---|
| Dialog frame | "Spacing, radius, elevation…": popover elevation, 8 px radius, 4 px spacing scale; desktop density 28–32 px controls | the four dialogs (pins 1–4): title bar with Close, body, footer with Cancel and Export (ember primary) | `PlotExportDialog` (`plot_export_dialog.cpp`): a non-modal utility window kept above the layout window (as the PCell dialog); footer Cancel and Export (primary). Raven's window chrome stands for the board's title bar | partial |
| Format selector | "Typography" label style; segmented control of the M2–M4 boards | `Format` segmented PostScript / PNM / SVG / PNG | four Raven buttons, the chosen one primary (no segmented control in Raven); `with_format` keeps the file's default extension in step | partial |
| Area (PostScript, PNM) | "Screen patterns follow the reference mockups" (desktop dialogs) | `Area` radio Box (box coordinates in mono) / Cell (cell name in mono), pins 1–2 | Box / Cell buttons; Box disabled without a box in the root cell, its tooltip the box in λ (`plot_export_view`); Cell runs `pushbox`, `box values <bbox>i`, the plot line, `popbox` (board note 1) | partial |
| Layers (PostScript, PNM) | dropdown input of the M4 boards | `Layers` dropdown "Visible layers", default noted | a mono text input with the placeholder "Visible layers" (empty = the window's visible layers); the layer list is typed, not picked from a dropdown (gap) | partial |
| PNM width | mono input (numbers in JetBrains Mono) | `Width` field, pin 2 | mono input, blank keeps `plot pnm`'s 1000; 1..65 535 checked (PLOT-PNM-003), a non-integer is PLOT-CMD-001 | partial |
| SVG and PNG: whole window | disabled controls kept in place with the reason (M2–M5 later-control rule) | `Area` "Whole window as shown"; `Layers` disabled with its note, pin 3 | Area and Layers disabled in place with the note "SVG and PNG export the window as drawn: no area or layer choice" | partial |
| PNG size | mono inputs; caps DISPLAY-EXPORT-001 | `Size` W × H defaulting to the window's pixel size, pin 4 | two mono inputs, blank = the window's pixel size (`display::window_export_options`), 1..16 384 checked (DISPLAY-EXPORT-001); another size fits the window's visible area into it | partial |
| PNG text note (Q-MISC-111 (a)) | "Status is never color-only": ◆ info shape with text | `Note` row "◆ Bitmap-font label text and cell names are not drawn…", pin 4 | `kPngTextNote`: "◆ Bitmap-font label text and cell names are not drawn in the PNG yet (Q-MISC-111 (a))." | partial |
| Command preview | "Typography": commands in JetBrains Mono | `Command` row with the console line (`plot postscript inv.ps`, `plot pnm inv.pnm 1024`, `plot svg inv.svg`, the PNG comment line) | mono selectable label: `% plot …` (with "(box set to <cell>, then restored)" for the Cell area) or the PNG `#` comment line; validation errors under it as "■ <code> <text>" | partial |
| Progress and Cancel | long-running card of the M4 boards (Interrupt); "Spacing, radius, elevation, motion" (200 ms panel motion, none with reduced motion) | "Exporting inv.pnm" card: ember progress bar, strip count in mono, Running chip, danger Cancel, pin 5 | in-dialog running row "Exporting <file> · Running" with Cancel (`PlotExportRun::cancel` sets `ui::state(editor).interrupt_pending`, the token the writers poll); no strip progress bar: the writers' progress lines go to the console (gap). Gap (round 4 review): the export runs synchronously on the UI thread and the only frame pump (the Tcl progress hook) fires between Tcl commands and blocks widget input, so Cancel cannot be clicked during a long `plot` command; open SHELL item (a job host as `MaskJobHost`, M5 D16) | partial |
| Console echo | "Scripting and PDK screens": console with stdout, stderr and errors kept apart; "Status is never color-only" | console panel: `%` input lines, ▲ `[Interrupted]`, ■ `PLOT-CMD-004 …`, pin 6 | every line runs through `run_script_action` (echoed in the console and logged); the result line is ● / ▲ `[Interrupted]` / ■ `<code> <text>` (`export_result_line`); PNG echoes its comment line and result | partial |
| File > Export Image… | "Scripting and PDK screens": Magic's wrapper menus (native on macOS, in the window on Linux) | File menu with Export Image… highlighted; iPadOS note (document menu and share sheet, M14), pin 7 | `add_export_image_item` puts "Export Image…" after Write GDS in `session_menu_bar`; the window opens the dialog for `kExportImageScript`. iPadOS: not built (M14) | partial |

## Maze helper panel (D15; task 13.3)

| Component | Spec pattern (`hefesto-design-system`) | Board element (`MazeHelper.dc.html`) | Shell | Status |
|---|---|---|---|---|
| Panel frame | "Screen patterns follow the reference mockups": dock panels of the managers (M4) with undock and close | "Maze Router" panel with the net icon, undock and close, pin 1 | `MazeHelperPanel` (`maze_helper_panel.cpp`): a non-modal utility window "Maze Router" kept above the layout window; the board's dock panel with undock is not built (gap) | partial |
| Toolbar | desktop density 28–32 px; ghost buttons for secondary actions | Load netlist… (with the loaded file name in mono), Fence, Sort, More; no Params button (Q-LEGACY-54), pin 1 | Load netlist… (native open dialog, `.net` filter), the netlist name in mono, Fence, Sort; no Params button (Q-LEGACY-54) | partial |
| Unrouted and Routed lists | list rows of the managers; net and cell names in JetBrains Mono; counts as `cnt` badges | the two columns with titles, counts, rows `{A Y/a}` with pin counts, extended selection, pin 1 | two Raven tables (Net, Pins) with titles and counts; rows `{A Y/a}` (`net_text`). Raven's table selects one row: "Select all" under each list stands for Shift/Cmd extended selection (gap; the model has extended selection) | partial |
| Route, Rip up, Verify | primary (ember) for the main action, secondary for the rest; icon plus text label | the transfer column: Route → (primary), ← Rip up, Verify, pin 1 | Route → (primary), ← Rip up, Verify; enabled from the selection (`MazeHelperView::can_*`) | partial |
| Routing state and Interrupt | long-running card of the M4 boards (Interrupt) | Route becomes the danger Interrupt button; footer "Routing net 2 of 3 · VDD p1/s → n2/s", pin 2 | Route is replaced by Interrupt while a run goes; the footer reads "Routing net 2 of 3 · VDD → p1/s"; Interrupt sets the interrupt token and ends the run after the current route (Q-LEGACY-139, approved 2026-12-02). Gap (round 4 review): the run is synchronous on the UI thread and the progress-hook pump blocks widget input, so Interrupt cannot be clicked while a run goes (the model behaviour is tested with a scripted host); open SHELL item with the export dialog's job host | partial |
| One-pin net (Q-LEGACY-49) | "Status is never color-only": ▲ warning shape plus text | the ▲ mark on `{c}` in the unrouted list after a run, and the console note, pins 3 and 5 | ▲ before the row and the stderr note "Net {c} has fewer than two pins; left unrouted." (`one_pin_note`) | partial |
| Failed net reordered | — (Magic's `routenet` behaviour shown in the list) | `{p1/s n2/s p3/s VDD}` back in the unrouted list with its first pin last, pin 3 | `MazeHelperModel::route`: first pin last, inserted where the selection started (mazeroute.tcl:522-535) | partial |
| Empty state | empty states of the M3 DRC panel | "(no netlist loaded)", "Load a .net netlist", "No routed nets", pin 4 | "(no netlist loaded)", "Load a .net netlist", "No routed nets" labels under the lists | partial |
| Save failed… / Load failed… | ghost buttons in the footer | footer buttons, pin 4 | footer buttons with native dialogs; Save proposes `<netlist>.failed` (proposed Q-LEGACY-138: Magic overwrites the netlist); Load reads `<file>`, else `<file>.failed` | partial |
| Console transcript | console with stdout, stderr and errors kept apart; "Status is never color-only" | `iroute route …` lines with their results, ▲ one-pin note, ■ `ERROR:` from Verify, ● `VERIFIED`, pin 5 | commands through `run_script_action` (echo and log); notes and `ERROR:` lines (▲ stderr) and `VERIFIED` (stdout) through the window's console | partial |
| Options > Maze Router | "Scripting and PDK screens": Magic's Options menu | the check item in the Options menu; not on iPadOS (`hefesto-ipad-feature-scope`), pin 6 | `gui::wrapper_menus(".layout1", true)` in `session_menu_bar`; choosing it toggles the panel and sets `Opts(mazehelper)`; closing the window clears it. Not on iPadOS | partial |

The one-pin console note text on the board ("Net {c} has fewer than two pins; left unrouted.") is illustrative; the text SHELL prints is the one the 13.3 view model defines for Q-LEGACY-49.

## Design-system follow-up

`hefesto-design-system` "Screen patterns follow the reference mockups" lists the main screens; the scenario "New screen" asks for a board and a bullet in that requirement before implementation. The boards are added here; the bullet ("Plot and route screens: the Export Image dialog … and the maze helper panel …") and the rows of `docs/design/mockups/README.md` and `canvas.json` belong to files outside this workstream and are reported as open items for the round integration.

## Shell implementation (SHELL, tasks 13.2 and 13.3, round 4)

Landed on 2026-12-02 (branch `m10-plot-route-round4-shell`). Every row above is **partial**: built and unit-tested, not yet seen in a capture of the product app (no window capture was made in the round-4 session), and with the gaps the rows name.

- Export Image: `src/shell/desktop/include/hefesto/shell/plot_export_model.hpp`, `src/shell/desktop/src/plot_export_model.cpp` (headless view model, `export_window_png`), `plot_export_dialog.{hpp,cpp}`, `plot_export_window.cpp` (menu hook). Tests: `tests/unit/shell/plot_export_model_test.cpp` (command per format and option, the Cell area, width and size caps, no window, cancel through the interrupt token, the menu entry, and the "Export as PostScript" scenario headless).
- Maze helper: `src/shell/desktop/include/hefesto/shell/maze_helper_model.hpp`, `src/shell/desktop/src/maze_helper_model.cpp`, `maze_helper_panel.{hpp,cpp}`, `maze_helper_window.cpp`. Tests: `tests/unit/shell/maze_helper_model_test.cpp` ("Helper net with one pin" and the chain, verify and rip-up run on Magic's scmos with `tests/data/shell/maze_helper.{mag,net}`, skipped without scmos; the failed-net reorder, Interrupt, Verify errors, Sort, Fence, endpoint obstructions, the per-mode netlist and obstruction-flag rules, Save/Load failed, the size limit, the empty state).
- Gaps: the dialog and the panel are utility windows, not the board's dock panel; Raven tables select one row (Select all stands in); the format selector is four buttons; the layer choice is a text field; no strip progress bar in the dialog.

## Sign-off

- Boards drawn: 2026-11-30 (DESIGN, round 3).
- Design review sign-off: pending (round PR review). No human design review was available in the round-3 session; the reviewer of the round PR signs off here (name, date, and any board changes asked for) before SHELL starts 13.2 and 13.3.
- Manual runs on Linux and macOS (task 13.3): pending (the user's; the panel and dialog landed in round 4, SHELL).
- Desktop review of the Export Image dialog and the maze helper panel against the boards: pending (the user's).
