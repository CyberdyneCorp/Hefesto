# M13 tapeout sign-off UI conformance

How the desktop Sign-off panel (Window > Sign-off; the DRC panel's Sign-off row) matches the forge design system (`openspec/specs/hefesto-design-system/spec.md`) and its reference board `docs/design/mockups/Signoff.dc.html` (`openspec/changes/m13-tapeout-signoff/design.md` D15; spec `tapeout-signoff-checklist` Requirement "Sign-off panel"; Q-TAPEOUT-54, Q-TAPEOUT-68). Same format and rules as [m10-plot-route-ui-conformance.md](m10-plot-route-ui-conformance.md).

Every row names one element of the board, the `hefesto-design-system` pattern it follows, and where it is on the board (pin numbers are the board's purple annotation pins). SHELL (section 16 of tasks.md, round R3) adds how the shell implements each row and its status; where Raven cannot match the board, the shell does the closest faithful thing and the gap is recorded here. If SHELL finds an element missing from the board, DESIGN draws it first and the row says so. Layer colors come from the display styles, never from theme tokens.

Owner: DESIGN (task 7.1: the board, the tables below and the board review); SHELL fills in "Shell" and "Status" in 16.x and records the manual runs on Linux and macOS. Status values as in the M10 records: **done** (seen in a capture of the product app and matching the board), **partial** (built, gap recorded), **todo** (not built yet). Nothing is claimed from code reading alone. iPadOS screens are out of scope (M14); the toolkit-free view model `SignoffPanelModel` is what M14 reuses.

## Board (DESIGN, task 7.1)

Drawn on 2026-12-02 (M13 sign-off round 1, branch `m13-signoff-round1-design`) in the M2–M4/M10 board format: the shared forge token `<style>` block copied from the M10 boards (dark and light themes through `data-theme` on the root), the 1.6 px stroke icon set plus six new icons (`i-play`, `i-stop`, `i-shield`, `i-attach`, `i-file`, `i-folder`), numbered annotation pins and "Notes for SHELL" under the board, every control naming the `signoff` command it issues. No shell code is part of 7.1.

| Board | File | States drawn |
|---|---|---|
| Sign-off panel | `Signoff.dc.html` (1440 × 3680) | 1 idle with `generic-sky130`, no run; 2 running with per-item progress and Cancel; 3 Window > Sign-off and the DRC panel's Sign-off row enabled; 4–9 a finished not-ready run docked beside the canvas: a failing Magic DRC item with its markers on the canvas, `not run` KLayout deck items with the "needs a desktop with KLayout" banner, a stale item (LVS), a lapsed waiver (off-grid), the "open layout differs" banner and the details pane with markers, evidence and fingerprint; 10 the waive dialog; 11 the waive refusal for an unwaivable item; 12 the attach dialog with its three outcomes; 13 the run history; 14 stale-item and lapsed-waiver details; 15 the console echo |

Verified on 2026-12-02: the board renders in WebKit (a 1440 px WKWebView snapshot of the file, dark and light, content height 3680 px, nothing clipped) and every state listed in design D15 is drawn (table "D15 states" below). Renders in `docs/images/ui/` (`m13-signoff.png`, `-light`) are not committed yet: they are made with the board review (see "Sign-off").

## D15 states

| D15 state | Board pin(s) |
|---|---|
| Panel docked, idle with the generic profile | 1 |
| Running with progress and Cancel | 2 |
| Finished not-ready run: failing DRC item | 4, 7, 8 (`magic-drc`, 3 markers) |
| Finished not-ready run: `not run` KLayout item with the "needs a desktop with KLayout" note | 6, 7 (`klayout:feol`, `klayout:beol`) |
| Finished not-ready run: a stale item | 7, 14 (`lvs`, reference netlist changed) |
| Finished not-ready run: a lapsed waiver | 7, 14 (`off-grid`) |
| Details pane with markers and evidence | 4, 8 |
| Waive dialog | 10 |
| Waive refusal for an unwaivable item | 11 |
| Attach dialog with its three outcomes (sidecar hash; "matched by top cell and size"; refused) | 12 |
| "The open layout differs from the signed-off file" banner (Q-TAPEOUT-54: shown, results not stale) | 5 |
| Run history | 13 |
| Window > Sign-off | 3 |
| DRC panel's Sign-off row enabled | 3 |

## Sign-off panel (D15; tasks 16.x)

| Component | Spec pattern (`hefesto-design-system`) | Board element (`Signoff.dc.html`) | Shell | Status |
|---|---|---|---|---|
| Panel frame | "Screen patterns follow the reference mockups": dock panels of the managers (M4) and the M3 DRC panel, with undock and close | "Sign-off" panel with the shield icon, undock and close, docked to the right of the canvas, pins 1, 2, 4 | | todo |
| Profile picker | dropdown input of the M4 boards; ids in JetBrains Mono | `Profile` dropdown `generic-sky130` with version and PDK variant; locked while running, pins 1, 2 | | todo |
| File to check | mono input with Choose… (M10 Export Image) | `File` field `gds/tt_um_example.gds` with the "last export" hint and Choose…, pin 1 | | todo |
| Run and Cancel | primary (ember) for the main action; danger for Cancel (long-running card of the M4 boards) | Run with the play icon; while running, the danger Cancel, pins 1, 2 | | todo |
| History and Open report folder | ghost buttons for secondary actions; icon plus label, or icon with tooltip | History (clock icon) and the folder icon button "Open report folder", pin 9 | | todo |
| Run progress | long-running card of the M4 boards; "Spacing, radius, elevation, motion" (no motion with reduced motion) | Running chip, "Item 14 of 19 · magic-drc", elapsed time, ember progress bar, run id and engine progress in mono, pin 2 | | todo |
| Run summary | "Status is never color-only": shape plus word | chip "■ Not ready" / "○ not run yet" / Ready / Incomplete with blocking and stale counts and the run id in mono, pins 1, 7 | | todo |
| Checklist rows | list rows of the M3 DRC panel; ids in JetBrains Mono; desktop density 28 px rows | index, severity (B/W), item id, title, optional note ("waiver lapsed", "needs KLayout", "no provider", "3 markers"), stale tag, result chip; selected row highlighted, pins 2, 7 | | todo |
| Result chips | "Status is never color-only": chip with shape glyph and word | legend row: ● pass, ■ fail, ▲ warning, ◆ waived, – n/a, ○ not run, ◇ external, ◌ running, · queued | | todo |
| Stale tag | "Status is never color-only" | dashed warning outline, clock icon and the word "stale" beside the result chip (`lvs`; a history row), pins 7, 13, 14 | | todo |
| "Open layout differs" banner (Q-TAPEOUT-54) | info banner (◆ shape plus text) with one action | "The open layout differs from the signed-off file…" with Export and run; results not marked stale, pin 5 | | todo |
| No-KLayout banner | warning banner (▲ shape plus text) | "klayout not found. 2 deck items need a desktop with KLayout: …", naming `signoff.klayout_path` and attach, pin 6 | | todo |
| Details pane | inspector of the M3 DRC board: sections with caps headings, `dl` key/value rows | item header (id, result chip, severity and waivable, duration), Messages, Markers grouped by rule with `#k` and µm coordinates in mono, Evidence files, Fingerprint, pin 8 | | todo |
| Marker selection on the canvas | canvas keeps the dark tokens in both themes; overlay owned by the panel, not the DRC overlay | ember marker with a dashed focus box and a canvas tag (`magic-drc #2`, rule, size); waived marker with the ◆ info shape; legend chip with the run id and top cell, pin 4 | | todo |
| Waive and Attach actions | secondary buttons; disabled controls kept in place with the reason | Waive marker #k…, Waive item…, Attach… (disabled with a tooltip outside KLayout deck items), pin 8 | | todo |
| Waive dialog | dialog frame of the M2/M10 dialogs; segmented control; required field | `Item`, `Scope` (Marker / Whole item), `Rule`, `Marker` geometry in dbu, `Reason` with byte count and author, `Command` preview, Cancel and Waive, pin 10 | | todo |
| Waive refusal | error callout (■ shape plus text); disabled primary kept in place | profile `tinytapeout-sky130`, item `boundary`, refusal text, Reason and Waive disabled, Close, pin 11 | | todo |
| Attach dialog | dialog frame; mono file field with Choose…; command preview | `Item`, `Report`, `Command` (`signoff attach …`), Cancel and Attach, pin 12 | | todo |
| Attach outcomes | callouts with shape plus text (● accepted, ◆ matched, ■ refused) | accepted by sidecar input SHA-256; accepted "matched by top cell and size"; refused with the reason (item stays not run), pin 12 | | todo |
| Run history | list rows of the managers; ids in mono; danger button for Delete | runs newest first with profile, state chips (not ready, incomplete, ready + stale), latest marked; Open, Open report folder, Delete…, pin 13 | | todo |
| Stale item and lapsed waiver details | warning callout with action; struck-through lapsed chip | `lvs` stale callout with what changed and Re-run item; `off-grid` fail with "◆ waiver lapsed" and the kept waiver, pin 14 | | todo |
| Console echo | "Scripting and PDK screens": console with stdout, stderr and errors kept apart | `signoff run`, `signoff waive`, refused waive (■), `signoff attach` lines with results; ▲ no-KLayout warning, pin 15 | | todo |
| Window > Sign-off | "Scripting and PDK screens": Magic's wrapper menus (native on macOS, in the window on Linux) | Window menu with Sign-off highlighted (shield icon), pin 3 | | todo |
| DRC panel Sign-off row | M3 DRC board row, now enabled (was disabled with an M13 chip) | the row with chevron, "■ not ready · 4 blocking" chip and Open, pin 3 | | todo |

The run ids, hashes, file sizes, waiver ids, rule names, coordinates and message texts on the board are illustrative; the texts SHELL shows are the constants the core workstreams define (the refusal text is WAIVE's, the no-KLayout text KLAYOUT's, the banner text the view model's).

## Design-system follow-up

`hefesto-design-system` "Screen patterns follow the reference mockups" lists the main screens; the scenario "New screen" asks for a board and a bullet in that requirement before implementation. The board is added here; the bullet ("Sign-off screens: the Sign-off panel …") belongs to a spec outside this workstream and is reported as an open item for the round integration.

## Sign-off

- Board drawn: 2026-12-02 (DESIGN, round 1).
- Design review sign-off: signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: `Signoff.dc.html` rendered in a 1440 px WKWebView in both themes, 3680 px tall, nothing clipped; every D15 state in the table above is drawn: idle, running with per-item progress and Cancel, Window > Sign-off and the DRC panel row, the finished not-ready run beside the canvas with markers, banners, stale item, lapsed waiver and details pane, the waive dialog and the unwaivable refusal, the attach dialog with its three outcomes, the run history and the console echo). No board changes asked for. The panel itself is not built yet (section 16), so no screen was compared; SHELL may start section 16.
- Manual runs on Linux and macOS (section 16): todo (round R3, SHELL).
