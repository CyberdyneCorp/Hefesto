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
| Dialog frame | "Spacing, radius, elevation…": popover elevation, 8 px radius, 4 px spacing scale; desktop density 28–32 px controls | the four dialogs (pins 1–4): title bar with Close, body, footer with Cancel and Export (ember primary) | | todo |
| Format selector | "Typography" label style; segmented control of the M2–M4 boards | `Format` segmented PostScript / PNM / SVG / PNG | | todo |
| Area (PostScript, PNM) | "Screen patterns follow the reference mockups" (desktop dialogs) | `Area` radio Box (box coordinates in mono) / Cell (cell name in mono), pins 1–2 | | todo |
| Layers (PostScript, PNM) | dropdown input of the M4 boards | `Layers` dropdown "Visible layers", default noted | | todo |
| PNM width | mono input (numbers in JetBrains Mono) | `Width` field, pin 2 | | todo |
| SVG and PNG: whole window | disabled controls kept in place with the reason (M2–M5 later-control rule) | `Area` "Whole window as shown"; `Layers` disabled with its note, pin 3 | | todo |
| PNG size | mono inputs; caps DISPLAY-EXPORT-001 | `Size` W × H defaulting to the window's pixel size, pin 4 | | todo |
| PNG text note (Q-MISC-111 (a)) | "Status is never color-only": ◆ info shape with text | `Note` row "◆ Bitmap-font label text and cell names are not drawn…", pin 4 | | todo |
| Command preview | "Typography": commands in JetBrains Mono | `Command` row with the console line (`plot postscript inv.ps`, `plot pnm inv.pnm 1024`, `plot svg inv.svg`, the PNG comment line) | | todo |
| Progress and Cancel | long-running card of the M4 boards (Interrupt); "Spacing, radius, elevation, motion" (200 ms panel motion, none with reduced motion) | "Exporting inv.pnm" card: ember progress bar, strip count in mono, Running chip, danger Cancel, pin 5 | | todo |
| Console echo | "Scripting and PDK screens": console with stdout, stderr and errors kept apart; "Status is never color-only" | console panel: `%` input lines, ▲ `[Interrupted]`, ■ `PLOT-CMD-004 …`, pin 6 | | todo |
| File > Export Image… | "Scripting and PDK screens": Magic's wrapper menus (native on macOS, in the window on Linux) | File menu with Export Image… highlighted; iPadOS note (document menu and share sheet, M14), pin 7 | | todo |

## Maze helper panel (D15; task 13.3)

| Component | Spec pattern (`hefesto-design-system`) | Board element (`MazeHelper.dc.html`) | Shell | Status |
|---|---|---|---|---|
| Panel frame | "Screen patterns follow the reference mockups": dock panels of the managers (M4) with undock and close | "Maze Router" panel with the net icon, undock and close, pin 1 | | todo |
| Toolbar | desktop density 28–32 px; ghost buttons for secondary actions | Load netlist… (with the loaded file name in mono), Fence, Sort, More; no Params button (Q-LEGACY-54), pin 1 | | todo |
| Unrouted and Routed lists | list rows of the managers; net and cell names in JetBrains Mono; counts as `cnt` badges | the two columns with titles, counts, rows `{A Y/a}` with pin counts, extended selection, pin 1 | | todo |
| Route, Rip up, Verify | primary (ember) for the main action, secondary for the rest; icon plus text label | the transfer column: Route → (primary), ← Rip up, Verify, pin 1 | | todo |
| Routing state and Interrupt | long-running card of the M4 boards (Interrupt) | Route becomes the danger Interrupt button; footer "Routing net 2 of 3 · VDD p1/s → n2/s", pin 2 | | todo |
| One-pin net (Q-LEGACY-49) | "Status is never color-only": ▲ warning shape plus text | the ▲ mark on `{c}` in the unrouted list after a run, and the console note, pins 3 and 5 | | todo |
| Failed net reordered | — (Magic's `routenet` behaviour shown in the list) | `{p1/s n2/s p3/s VDD}` back in the unrouted list with its first pin last, pin 3 | | todo |
| Empty state | empty states of the M3 DRC panel | "(no netlist loaded)", "Load a .net netlist", "No routed nets", pin 4 | | todo |
| Save failed… / Load failed… | ghost buttons in the footer | footer buttons, pin 4 | | todo |
| Console transcript | console with stdout, stderr and errors kept apart; "Status is never color-only" | `iroute route …` lines with their results, ▲ one-pin note, ■ `ERROR:` from Verify, ● `VERIFIED`, pin 5 | | todo |
| Options > Maze Router | "Scripting and PDK screens": Magic's Options menu | the check item in the Options menu; not on iPadOS (`hefesto-ipad-feature-scope`), pin 6 | | todo |

The one-pin console note text on the board ("Net {c} has fewer than two pins; left unrouted.") is illustrative; the text SHELL prints is the one the 13.3 view model defines for Q-LEGACY-49.

## Design-system follow-up

`hefesto-design-system` "Screen patterns follow the reference mockups" lists the main screens; the scenario "New screen" asks for a board and a bullet in that requirement before implementation. The boards are added here; the bullet ("Plot and route screens: the Export Image dialog … and the maze helper panel …") and the rows of `docs/design/mockups/README.md` and `canvas.json` belong to files outside this workstream and are reported as open items for the round integration.

## Sign-off

- Boards drawn: 2026-11-30 (DESIGN, round 3).
- Design review sign-off: pending (round PR review). No human design review was available in the round-3 session; the reviewer of the round PR signs off here (name, date, and any board changes asked for) before SHELL starts 13.2 and 13.3.
- Manual runs on Linux and macOS (task 13.3): todo (round 4, SHELL).
