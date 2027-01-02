# M13 fill and density UI conformance

How the M13 fill and density desktop screens (the Fill & Density panel opened from Tapeout > Fill & Density…, the per-layer density heat map, the dimmed fill overlay and the "No fill over" instance menu item) match the forge design system (`openspec/specs/hefesto-design-system/spec.md`) and their reference board `docs/design/mockups/FillDensity.dc.html` (`openspec/changes/m13-tapeout-fill/design.md` D10, D11, D14). Same format and rules as [m10-plot-route-ui-conformance.md](m10-plot-route-ui-conformance.md) and [m10-3d-ui-conformance.md](m10-3d-ui-conformance.md).

Every row names one element of the board, the `tapeout-fill-and-density` requirement it serves, the `hefesto-design-system` pattern it follows, its pin on the board, and the SHELL task that builds it. SHELL (tasks 10.2–10.4, round 3) fills in "Shell" and moves "Status" on; where Raven cannot match the board, the shell does the closest faithful thing and the gap is recorded here. If SHELL finds an element missing from the board, DESIGN draws it first and the row says so. Layer colors come from the display styles, never from theme tokens.

Owner: DESIGN (task 10.1: the board, the tables below and the board review); SHELL fills in "Shell" and "Status" in 10.2–10.4 and records the manual runs on Linux and macOS (task 10.3). Status values: **planned** (on the board, not built), then as in the M10 records **done** (seen in a capture of the product app and matching the board), **partial** (built, gap recorded), **todo** (started, not finished). Nothing is claimed from code reading alone.

## Board (DESIGN, task 10.1)

Drawn on 2026-12-02 (M13 fill round 1, branch `m13-fill-round1-design`) in the M2–M10 board format: the shared forge token `<style>` block copied from the M10 boards (dark and light themes through `data-theme` on the root), the 1.6 px stroke icon set (plus `i-heat`, `i-fill` and `i-file` drawn in the same style), numbered annotation pins and "Notes for SHELL", every control naming the command it issues. No shell code is part of 10.1.

| Board | File | States drawn |
|---|---|---|
| Fill & Density | `FillDensity.dc.html` (1440 × 3460) | panel idle (sky130A) with recipe, clamp, GDS layers, layers, keep tiles, command rows and the report location; the recipe picker for sky130, gf180mcu and IHP with the PDK default; fill and density running with progress and Cancel; the fill status chip (none, current, stale) with the stale tooltip and banner; sky130 results (reference and true-window values, POLY informational, merged versus unmerged note, failing windows, report files); IHP results with imported KLayout deck values next to native ones; the MET3 heat map with legend, bounds, failing windows outlined, a selected window and the Reference / True window toggle; the POLY heat map without bounds; the fill overlay on and off; the "No fill over" instance context menu; the Tapeout and View menu entries; the iPad-width note |

Renders in `docs/images/ui/` (`m13-fill-density.png`, `-light`) are not made yet: they are made with the board review (see "Sign-off"). The board was checked by rendering it in headless Chromium at 1440 × 3460 in both themes.

**Task 10.2, 2026-12-31.** The headless part of the panel is built and unit tested without a toolkit: `src/shell/desktop/src/fill_density_model.{hpp,cpp}` (recipe, options, commands, status chip, rule rows, windows, selection to zoom) and `fill_density_job.{hpp,cpp}` (runs on the command queue, progress, Cancel); tests in `tests/unit/shell/fill_density_model_test.cpp` (`hefesto_shell_fill_tests`, built with the desktop off too). Nothing is drawn yet, so the "Shell" and "Status" columns stay empty until the panel of task 10.3.

## Fill & Density panel (D14; tasks 10.2 and 10.3)

| Component | Requirement (`tapeout-fill-and-density`) | Spec pattern (`hefesto-design-system`) | Board element (`FillDensity.dc.html`) | SHELL task | Shell | Status |
|---|---|---|---|---|---|---|
| Panel frame | Fill and density commands | "Screen patterns follow the reference mockups": dock panels of the M4 managers with undock and close | "Fill & Density" panel with the fill icon, status chip, undock and close; Fill and Density sections, pin 1 | 10.3 | | planned |
| Recipe picker | Fill recipe registry; Fill recipe and rule-set data | dropdown input of the M4 boards; names in JetBrains Mono | Recipe dropdown `sky130-fill · PDK default` with its kind, style, tech, tile and halo; the open list per PDK (sky130-fill / sky130-fill-extent; gf180mcu-native default / gf180mcu-metfill; IHP native lattice) with the "PDK default" badge, pins 1–2 | 10.2 (model), 10.3 | | planned |
| gf180mcu metfill layers note | Fill recipe registry (Q-TAPEOUT-6) | "Status is never color-only": ▲ with text | picker note: `difffill`/`polyfill` warn ▲ TAPEOUT-FILLGEN-010, pin 2 | 10.3 | | planned |
| Clamp option | Fill recipe registry; sky130 tiled fill generation (Q-TAPEOUT-4) | segmented control of the M2–M10 boards | `Clamp` reference / extent; `extent` selects `sky130-fill-extent`; the ▲ TAPEOUT-FILLGEN-004 off-origin note, pin 3 | 10.2, 10.3 | | planned |
| GDS layers option | Fill recipe registry (Q-TAPEOUT-9) | segmented control | `GDS layers` x/99 / x/28 with the remap list; issues `fillgen run -gds_layers` (Q-TAPEOUT-79), pin 3 | 10.2, 10.3 | | planned |
| Layers and Keep tile files | Fill recipe registry; In-process execution on every platform (Q-TAPEOUT-47) | dropdown; check box | `Layers` "All fill layers (8)"; `Keep tile files` `-keep`; output and fill cell names, pin 1 | 10.3 | | planned |
| Command rows | Fill and density commands (Q-TAPEOUT-44) | "Typography": commands in JetBrains Mono | `fillgen run -recipe sky130-fill`, `density check`, pin 1 | 10.2, 10.3 | | planned |
| Generate fill, Clear fill, Check density | Fill output and regeneration; Fill and density commands | primary (ember) for the main action, ghost and secondary for the rest | footer buttons of the two sections, pin 1 | 10.3 | | planned |
| Density rule set and boundary note | Density rule sets; Density boundary selection | dropdown; hint text in text-tertiary | `Rule set` "sky130 · check_density + precheck"; boundary order note, pin 1 | 10.2, 10.3 | | planned |
| Report location note | Density report (Q-TAPEOUT-50) | file paths in JetBrains Mono | `<project>/tapeout/density/<top>.json`, `.txt`, `.check_density.log`; `-o` override, pin 4 | 10.3 | | planned |
| Running card and Cancel | In-process execution on every platform | long-running card of the M4/M10 boards (progress, Running chip, danger Cancel) | "Generating fill" (tile k of n) and "Checking density" (tile row k of n) with Cancel; ◆ TAPEOUT-FILLGEN-006 note, pin 5 | 10.2 (job), 10.3 | | planned |
| Fill status chip | Fill staleness (Q-TAPEOUT-48); Fill output and regeneration | "Status is never color-only": ◆ / ● / ▲ with text | ◆ No fill, ● Fill current, ▲ Fill stale in the panel header, pin 6 | 10.2, 10.3 | | planned |
| Stale tooltip | Fill staleness | popover of the M3 DRC status chip | "Fill stale · ▲ TAPEOUT-FILLGEN-008" with the stored and current `HEFESTO_FILL_DIGEST` (shortened), pin 6 | 10.3 | | planned |
| Stale banner | Fill staleness; Fill output and regeneration | warning banner (▲ icon plus text) with primary action | "Fill is stale…" with Regenerate fill and Check density, pin 6 | 10.3 | | planned |
| Results header | Density boundary selection; Density report | panel header row; ■ error chip | boundary source and size in mono; "■ 2 rules fail"; Rules / Windows tabs; Heat map button, pin 7 | 10.2, 10.3 | | planned |
| Rule table | Density rule sets; Density report | list rows of the managers; values in JetBrains Mono; ● / ■ / ◆ results | Rule, Scope, Value, Bound, Result rows for FOM, POLY, LI1–MET5, `m2.pd.1d`, `m4.pd.1d`, pin 7 | 10.2, 10.3 | | planned |
| Reference and true-window values | sky130 stepped density check; Density report (Q-TAPEOUT-5) | mono values with text-tertiary labels | MET3 `0.312 ref · 0.318 true`, pin 7 | 10.2, 10.3 | | planned |
| POLY informational | sky130 stepped density check (Q-TAPEOUT-16) | ◆ info with text | POLY row with bound "—" and "◆ informational", "No limit in check_density", pin 7 | 10.2, 10.3 | | planned |
| Unmerged note | Density rule sets (Q-TAPEOUT-10) | ▲ warning line with text | `m4.pd.1d` "▲ unmerged sum 0.607 would fail (TAPEOUT-DENSITY-006); merged area decides", pin 7 | 10.2, 10.3 | | planned |
| "native (not sign-off)" tag | KLayout density decks (Q-TAPEOUT-51) | neutral chip | tag on the precheck `.pd.1d` rows (sky130) and on the Native column (IHP), pins 7 and 9 | 10.2, 10.3 | | planned |
| Failing windows list | Density report ("Navigate to failing window"); sky130 stepped density check (Q-TAPEOUT-5) | list rows with the selected row outlined in ember; ■ / ▲ with text | MET3 windows: tile, ■ reference, true window, ▲ Δ ≥ 0.001; selected row with Zoom; verdict note, pin 8 | 10.2, 10.3 | | planned |
| Report files row | Density report (Q-TAPEOUT-50) | ghost button; paths in JetBrains Mono | `tapeout/density/chip.json`, `chip.txt`, `chip.check_density.log` with Reveal, pin 7 | 10.3 | | planned |
| Imported KLayout values | KLayout density decks (Q-TAPEOUT-51) | two value columns; ◆ info chip naming the source | IHP rule table with Native and KLayout deck (imported) columns, "◆ KLayout density.drc imported from the sign-off checklist run…", "not in run", ▲ for differences ≥ 0.001, Open sign-off checklist…, pin 9 | 10.2, 10.3 | | planned |

## Canvas overlays (D14; task 10.4)

| Component | Requirement (`tapeout-fill-and-density`) | Spec pattern (`hefesto-design-system`) | Board element (`FillDensity.dc.html`) | SHELL task | Shell | Status |
|---|---|---|---|---|---|---|
| Heat map toolbar | Density report | canvas toolbar of the M2 boards; segmented control | Heat map label, layer picker (MET3), Reference / True window toggle (sky130 only), hide button, pin 10 | 10.4 | | planned |
| Heat map cells | Density report; Window coverage measurement | "Layer colors come from the PDK, not the theme": no layer-like hue, no ember on the canvas | one cell per window at its step origin, a lightness scale from surface-2 to the icon token (see open item 2), pin 10 | 10.4 | | planned |
| Legend with bounds | Density report; Density rule sets | "Typography": values in JetBrains Mono | gradient 0.00–1.00 with "min 0.35" and "max 0.60" lines; failing and selected swatches, pin 10 | 10.4 | | planned |
| Failing windows outlined | Density report | "Status is never color-only": ■ with the outline in the legend | danger-red outline on each failing cell, ■ "fails bound" in the legend, pin 10 | 10.4 | | planned |
| Selected window and value popover | Density report ("Navigate to failing window"); sky130 stepped density check (Q-TAPEOUT-5) | white selection outline; popover of the M3 `drc why` | white outline on window (14, 9); popover with reference, true window, ▲ differ, ■ below min, window corners in µm, pin 10 | 10.2, 10.4 | | planned |
| POLY heat map without bounds | sky130 stepped density check (Q-TAPEOUT-16) | ◆ info chip | POLY map with no bound lines and no outlines; "◆ informational · no bounds", pin 11 | 10.4 | | planned |
| Fill overlay on and off | Fill output and regeneration | "Layer colors come from the PDK, not the theme": layer colors dimmed by opacity | Show fill toggle; fill cell dimmed (on, default) and hidden (off), pin 12 | 10.4 | | planned |
| "No fill over" context menu | Fill blockage and protected regions (Q-TAPEOUT-49); Fill and density commands | context menu of the M4 boards; check item | instance `amp1` selected; menu with "No fill over" checked; `fillgen nofill add amp1`; `HEFESTO_NOFILL` note; ◆ No fill over chip; no fill inside the instance box, pin 13 | 10.3 | | planned |

## Menus and iPadOS (D14; task 10.3)

| Component | Requirement (`tapeout-fill-and-density`) | Spec pattern (`hefesto-design-system`) | Board element (`FillDensity.dc.html`) | SHELL task | Shell | Status |
|---|---|---|---|---|---|---|
| Tapeout > Fill & Density… | Fill and density commands | "Scripting and PDK screens": wrapper menus, native on macOS and in the window on Linux | Tapeout menu with Fill & Density… highlighted; created if absent, pin 14 | 10.3 | | planned |
| View > Fill overlay | Fill output and regeneration | check item of the M4 menus | View menu check item bound to Show fill, pin 14 | 10.3, 10.4 | | planned |
| iPad-width note | In-process execution on every platform; KLayout density decks ("IHP native density on iPadOS"); Fill and density input limits | "iPad editor" pattern (M14) | sidebar sheet and bottom sheet below 700 pt, no KLayout on iPadOS, every KLayout-defined rule native and not signed off, 10,000,000 fill-shape cap, pin 15 | 10.2 (view models only) | | planned |

## Open items for the round integration

1. Resolved by Q-TAPEOUT-79 (a), approved 2026-12-02: "Fill and density commands" now has `fillgen run -gds_layers x99|x28` (and `hefesto-cli --fill -gds_layers`), so the panel's x/99 / x/28 segment issues that flag; its default comes from the recipe or the shuttle profile. The board note says so.
2. `hefesto-design-system` has no heat-map (sequential) scale token. The board uses a lightness ramp from surface-2 (#20242B) to the icon token (#C9CED6), so no hue can be mistaken for a layer and the white selection stays distinct. A token row in "Color tokens and themes" belongs to the design-system owner.
3. Resolved: task 3.2 fixed the IHP recipe id as `ihp-native` in `assets/tapeout/fill/ihp.json`, and the board uses it.
4. `hefesto-design-system` "Screen patterns follow the reference mockups" needs a bullet for this screen (scenario "New screen"): "Fill and density: a Tapeout > Fill & Density… panel (recipe and options, run and cancel, fill status, rule results with failing windows and imported KLayout values), a per-layer density heat map and a dimmed fill overlay". That spec is outside this workstream.

## Sign-off

- Board drawn: 2026-12-02 (DESIGN, round 1).
- [x] Design review sign-off: signed off 2026-12-04 by the user (delegated; checked on the user's M3 Pro: `FillDensity.dc.html` rendered in a 1440 px WKWebView in both themes, 3460 px tall, nothing clipped; every state in the tables above is drawn: the idle panel (sky130A) with recipe, clamp, GDS layers, layers, keep tiles, the two command rows and the report location; the recipe picker for sky130, gf180mcu and IHP with the PDK default badges and the metfill note; fill and density running with progress and Cancel; the status chip (No fill, Fill current, Fill stale) with the stale tooltip and banner; the sky130 results with reference and true-window values, POLY informational, the unmerged note and the "native (not sign-off)" tags; the MET3 failing windows with the selected row; the IHP table with imported KLayout values; the MET3 heat map with legend, bounds, outlined failing windows and the value popover; the POLY heat map without bounds; the fill overlay on and off; the "No fill over" context menu; the Tapeout and View menus and the iPad-width note). No board changes asked for. The panel is not built yet (10.2–10.4), so no screen was compared; SHELL may start 10.3 and 10.4. The PNG renders (`docs/images/ui/m13-fill-density.png`, `-light`) are still to be made.
- [ ] Manual runs on Linux and macOS (task 10.3): todo (round 3, SHELL).
