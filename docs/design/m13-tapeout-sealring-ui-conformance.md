# M13 seal ring UI conformance

How the M13 Seal Ring dialog (Tapeout > Seal Ring…) matches requirement "Seal Ring dialog" of `openspec/specs/tapeout-seal-ring/spec.md`, the forge design system (`openspec/specs/hefesto-design-system/spec.md`) and its reference board `docs/design/mockups/SealRing.dc.html` (`openspec/changes/m13-tapeout-sealring/design.md` D10; Q-TAPEOUT-40, Q-TAPEOUT-41). Same format and rules as [m10-plot-route-ui-conformance.md](m10-plot-route-ui-conformance.md).

Every row names one clause of the requirement or one D10 state and the board state that shows it, by its numbered pin. SHELL (tasks 11.x, round 3) fills in "Screenshot" (a capture of the product app, path under `docs/images/ui/`) and "Status"; where the toolkit cannot match the board, the shell does the closest faithful thing and the gap is recorded here. If SHELL finds an element missing from the board, DESIGN draws it first and the row says so. Layer colors come from the display styles, never from theme tokens.

Owner: DESIGN (task 10.1: the board, the tables below and the board review); SHELL fills in "Screenshot" and "Status". Status values as in the M10 records: **done** (seen in a capture of the product app and matching the board), **partial** (built, gap recorded), **todo** (not built yet). Nothing is claimed from code reading alone.

## Board (DESIGN, task 10.1)

Drawn on 2026-12-02 (M13 round 1, branch `m13-sealring-round1-design`) in the M2–M4 board format: the shared forge token `<style>` block copied from the M10 boards (dark and light themes through `data-theme` on the root; the preview canvas keeps the dark canvas tokens in both themes), the 1.6 px stroke icon set plus one ring glyph, numbered annotation pins and "Notes for SHELL", every control naming the command it issues. No shell code is part of 10.1.

| Board | File | Pins and states drawn |
|---|---|---|
| Seal Ring dialog | `SealRing.dc.html` (1440 × 2660) | 1 sky130 valid with the live preview; 2 IHP non-square with extra separation, Wrap on and the conditional "Magic cell assembly" row; 3 gf180mcu wafer.space slot; 4 invalid size and limit violation with Generate disabled; 5 outputs exist, "Replace?"; 6 program supplies its ring (Tiny Tapeout); 7 running with Cancel, and the preview cancelled on edit; 8 console echo; 9 Tapeout menu; 10 iPadOS note |

The board was rendered at 1440 px in both themes with a WKWebView snapshot (macOS WebKit) and checked by eye; renders in `docs/images/ui/` (`m13-seal-ring.png`, `-light`) are made with the board review (see "Design review sign-off").

## Requirement "Seal Ring dialog" (spec clauses)

| # | Clause (`tapeout-seal-ring`, "Seal Ring dialog") | Board state (`SealRing.dc.html`) | Screenshot | Status |
|---|---|---|---|---|
| R1 | The desktop app provides "Tapeout > Seal Ring…" | pin 9: Tapeout menu with Seal Ring… highlighted (Fill & Density… from m13-tapeout-fill beside it) | | |
| R2 | Recipe: the loaded technology's recipes | pins 1–4: Recipe dropdown (`sky130A`, `ihp-sg13g2`, `gf180mcuD`) with the kind under it; pin 6 disabled | | |
| R3 | The die or chip width and height | pin 1 Chip size 2000 × 1000; pin 2 Padframe size; pin 3 Project size; pin 4 invalid values | | |
| R4 | `outer` (sky130) | pins 1 and 4: "Outer edge (`-outer`)" check box, sky130 only | | |
| R5 | Extra separation (ihp-sg13g2) | pin 2: Extra separation field, 0 to 1000 µm (D13), with `separation = 10.8 + 2·E` | | |
| R6 | "Use chip boundary" fills the size from the current top cell's boundary | pins 1–3: Use chip boundary button (FIXED_BBOX, else bounding box); pin 2: sizes taken from the boundary while Wrap is on | | |
| R7 | The output folder | pins 1–4: Output folder field with Choose…; pin 10: the iPadOS document folder | | |
| R8 | "Wrap chip after generating" | pin 1 off; pin 2 on (the dialog issues `sealring wrap ihp-sg13g2`, button "Generate and wrap") | | |
| R9 | Preview: ring outer and inner outline, corner cells and slot pitch over the chip outline, to scale | pin 1: whole ring to scale (2012 × 1012 µm, 78 × 38 slots) plus the magnified lower-left corner (6 µm band, corner cell, 25 µm slot pitch, chip outline); pins 2, 3: IHP and gf180mcu previews (no slots) | | |
| R10 | Preview updated as fields change | pin 7: “Preview while typing” (200 → 2000); pin 4: last valid ring kept with ▲ “Preview stale” | | |
| R11 | Invalid or off-grid sizes shown next to their field with the nearest valid size offered | pin 4: ■ `TAPEOUT-SEALRING-003` under the field with “Use 1000.005”; ■ `TAPEOUT-SEALRING-040` with “Use 49988” | | |
| R12 | "Generate" disabled until they are fixed | pin 4: Generate disabled, footer “Generate is disabled until every field is valid” | | |
| R13 | The dialog issues only `sealring` commands | pins 1–5: the Command row shows the exact line (`sealring generate …`, `sealring wrap …`, `… -force`) | | |
| R14 | Commands echoed in the console | pin 8: console transcript with results, ■ `TAPEOUT-SEALRING-020`, ▲ `[Interrupted]`, `sealring wrap`, `sealring find` | | |
| R15 | When an output exists, ask whether to replace it before issuing the command with `-force` | pin 5: “Replace the existing ring files?” listing the three sky130 outputs, Replace (danger) issues `… -force` | | |
| R16 | When the program profile supplies its own ring, show that and offer no generation | pin 6: “The Tiny Tapeout program supplies the seal ring”, only Close; `TAPEOUT-SEALRING-030` named | | |
| R17 | The preview is computed off the UI thread | pins 1–4: “Computed off the UI thread” under the preview; pin 7: worker computation cancelled and restarted | | |
| R18 | The preview does not write files | pins 1–4: “writes no file” under the preview; note 1 | | |
| S1 | Scenario “Preview follows the size”: sky130A, W = H = 1000, W → 2000 shows a 2012 × 1012 µm ring and writes no file | pin 1 (W = 2000, H = 1000, outer 2012 × 1012 µm) and pin 7 (the edit) | | |
| S2 | Scenario “Tiny Tapeout program”: the dialog states that the program supplies the ring, and “Generate” is unavailable | pin 6 | | |
| L1 | “Seal ring input limits”: the preview is cancellable and a newer edit cancels the one in progress (Q-TAPEOUT-41) | pin 7 | | |
| L2 | “Seal ring input limits”: over 50 000 µm per side fails with `TAPEOUT-SEALRING-040` | pin 4 (H = 60000) | | |
| C1 | “Magic cell assembly” only where Q-TAPEOUT-13 made the PCell the default (`-magic`) | pin 2: dashed conditional row, labelled as conditional; absent otherwise | | |

## Design D10 states

| D10 state | Board state (`SealRing.dc.html`) | Screenshot | Status |
|---|---|---|---|
| sky130 valid (with live preview) | pin 1 | | |
| IHP non-square | pin 2 | | |
| gf180mcu wafer.space | pin 3 (3880 × 5070 project, 3932 × 5122 µm die, ring 26 µm from the profile, `GUARD_RING_MK` 167/5) | | |
| Invalid size (nearest valid size) | pin 4 | | |
| Outputs exist (“Replace?”, then `-force`) | pin 5 | | |
| Program supplies ring | pin 6 | | |
| Running with Cancel (progress through the job host; preview cancelled on edit) | pin 7 | | |
| Console echo | pin 8 | | |
| Tapeout menu | pin 9 | | |
| iPadOS note (folder field becomes the document's folder and the share sheet) | pin 10 | | |

## Components (design-system patterns)

| Component | Spec pattern (`hefesto-design-system`) | Board element | Shell | Status |
|---|---|---|---|---|
| Dialog frame | "Spacing, radius, elevation…": popover elevation, 8 px radius; desktop density 28–32 px controls | pins 1–4, 6: title bar with the ring glyph and Close, body, footer with Cancel and Generate (ember primary) | | |
| Size and separation fields | numbers in JetBrains Mono; inline validation with ■ shape plus text (“Status is never color-only”) | pins 1–4 | | |
| Preview canvas | the layout canvas keeps the dark tokens in both themes | pins 1–4: whole ring, magnified corner, legend, ● current / ▲ stale chip | | |
| Conditional row | later or conditional controls marked, not hidden silently | pin 2: dashed accent box with the Q-TAPEOUT-13 condition | | |
| Replace confirmation | M2 prompt dialogs (`cmd::PromptHost`), danger button for the destructive choice | pin 5 | | |
| Program statement | ◆ info panel of the M4 boards | pin 6 | | |
| Progress and Cancel | long-running card of the M4/M10 boards | pin 7 | | |
| Console echo | "Scripting and PDK screens": stdout, results and errors kept apart, shape plus color | pin 8 | | |
| Tapeout menu | Hefesto-native menu (native on macOS, in the window on Linux) | pin 9 | | |

## Shell status (round 2, 2026-12-06)

The dialog's view model is built (`src/shell/desktop/src/sealring_dialog_model.{hpp,cpp}`, task 11.1) and tested headless (`tests/unit/shell/sealring_dialog_test.cpp`): the state behind R2–R8, R10–R13, R15, R16, S1, S2, L1 and L2. The Raven dialog, its preview canvas and the Tapeout menu entry (task 11.2) are not built, so every Screenshot and Status cell above stays empty and no GUI check is recorded; they move to round 3. With "Wrap chip after generating" the model issues one `sealring wrap <recipe>` (Q-TAPEOUT-74, approved with the board's drawing), so the first open point below is settled.

## Open points for later rounds

- “Wrap chip after generating” (pin 2): `sealring wrap` generates the ring itself from the top cell's boundary and has no `-dir`, so the board shows the dialog issuing a single `sealring wrap <recipe>` with the size taken from the boundary, not `generate` followed by `wrap` (which would hit `TAPEOUT-SEALRING-020` on the files `generate` just wrote). This is reported as a proposed decision for the round; SHELL follows its outcome.
- The diagnostic texts on the board are illustrative; the exact texts are those CMD writes in `docs/diagnostics/codes/tapeout.md`.
- `hefesto-design-system` "Screen patterns follow the reference mockups" needs a bullet for this screen (scenario "New screen"); that file is outside this workstream and is reported as an open item for the round integration.

## Design review sign-off

- Board drawn: 2026-12-02 (DESIGN, round 1).
- Design review sign-off: signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: `SealRing.dc.html` rendered in a 1440 px WKWebView in both themes, 2660 px tall, nothing clipped; every D10 state drawn: sky130 with the live preview, IHP non-square with the conditional "Magic cell assembly" row, gf180mcu wafer.space, invalid size with the nearest valid size and Generate disabled, "Replace?" with `-force`, the Tiny Tapeout program statement, running with Cancel and the cancelled preview, the console echo, the Tapeout menu and the iPadOS note). No board changes asked for. The dialog itself is not built yet (11.x), so no screen was compared; SHELL may start 11.x.
- Manual runs on Linux and macOS (SHELL, round 3):
