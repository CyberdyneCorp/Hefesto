# M13 fill and density UI conformance

How the M13 fill and density desktop screens match the forge design system (`openspec/specs/hefesto-design-system/spec.md`) and their reference board `docs/design/mockups/FillDensity.dc.html` (`openspec/changes/m13-tapeout-fill/design.md` D10, D11, D14). The screens are the Fill & Density panel opened from Tapeout > Fill & Density…, the per-layer density heat map, the dimmed fill overlay and the "No fill over" instance menu item. The format and rules are those of [m13-tapeout-sealring-ui-conformance.md](m13-tapeout-sealring-ui-conformance.md) and [m10-plot-route-ui-conformance.md](m10-plot-route-ui-conformance.md).

Every row names one element of the board, its numbered pin on the board, the `tapeout-fill-and-density` requirement it serves and the view-model field that SHELL binds it to. The fields belong to the headless view model `fill_density_model` (task 10.2); the names are proposed here, and SHELL may rename them, recording the new name in this table. Where Raven cannot match the board, the shell does the closest faithful thing and the gap is recorded here. If SHELL finds an element missing from the board, DESIGN draws it first and the row says so. Layer colors come from the display styles, never from theme tokens.

Owner: DESIGN (task 10.1: the board and the tables below). SHELL (tasks 10.2 to 10.4, round 3) moves "Status" on and records the manual runs on Linux and macOS (task 10.3). Status values: **board only** (drawn, not built), then, as in the M10 records, **done** (seen in a capture of the product app and matching the board), **partial** (built, gap recorded) and **todo** (started, not finished). Nothing is claimed from code reading alone.

## Board (DESIGN, task 10.1)

Drawn on 2026-12-02 in the M2 to M10 board format. It uses the shared forge token `<style>` block copied from the M10 boards, with dark and light themes through `data-theme` on the root. Icons are the 1.6 px stroke set, plus `i-heat`, `i-fill` and `i-file` drawn in the same style. The board has numbered annotation pins and "Notes for SHELL", and every control names the command it issues. No shell code is part of 10.1.

| Board | File | Pins and states drawn |
|---|---|---|
| Fill & Density | `FillDensity.dc.html` (1440 × 3460) | 1 panel idle (sky130A): recipe, clamp, GDS layers, layers, keep tiles, command rows, buttons, rule set and boundary note; 2 recipe picker for sky130, gf180mcu and IHP with the PDK default; 3 clamp and GDS-layer options; 4 report location; 5 fill and density running with per-tile progress and Cancel; 6 fill status chip (none, current, stale), stale tooltip and banner; 7 sky130 results with the rule table; 8 failing windows list; 9 IHP results with imported KLayout values next to native ones; 10 MET3 heat map; 11 POLY heat map without bounds; 12 fill overlay on and off; 13 "No fill over" instance context menu; 14 Tapeout and View menu entries; 15 iPad-width note |

Renders in `docs/images/ui/` (`m13-fill-density.png`, `-light`) are made at the board review (see "Sign-off").

## Fill & Density panel (D14; tasks 10.2 and 10.3)

| Element | Board pin | Requirement (`tapeout-fill-and-density`) | View-model field (`fill_density_model`) | Status |
|---|---|---|---|---|
| Panel frame: fill icon, status chip, undock, close; Fill and Density sections | 1 | Fill and density commands | `visible`, `docked` | board only |
| Recipe picker with kind, style, tech, tile, halo; per-PDK list with the "PDK default" badge | 1, 2 | Fill recipe registry; Fill recipe and rule-set data | `recipes[]` (`id`, `kind`, `is_default`, `origin`), `recipe_id` | board only |
| gf180mcu metfill note: `difffill`/`polyfill` warn ▲ TAPEOUT-FILLGEN-010 | 2 | gf180mcu metfill style (Q-TAPEOUT-6) | `recipe_notes[]` | board only |
| Clamp option `reference` / `extent`, with the ▲ TAPEOUT-FILLGEN-004 off-origin note | 3 | sky130 tiled fill generation (Q-TAPEOUT-4) | `clamp`, `off_origin_warning` | board only |
| GDS layers option x/99 / x/28 with the remap list | 3 | Fill recipe registry (Q-TAPEOUT-9) | `gds_layers` | board only |
| Layers ("All fill layers (8)") and "Keep tile files" (`-keep`); output and fill cell names | 1 | Fill recipe registry; In-process execution on every platform (Q-TAPEOUT-47) | `layers[]`, `keep_tiles`, `output_dir` | board only |
| Command rows `fillgen run -recipe sky130-fill`, `density check` | 1 | Fill and density commands (Q-TAPEOUT-44) | `fill_command`, `density_command` | board only |
| Generate fill (primary), Clear fill, Check density | 1 | Fill output and regeneration; Fill and density commands | `can_generate`, `can_clear`, `can_check` | board only |
| Density rule set picker and boundary order note | 1 | Density rule sets; Density boundary selection | `rule_sets[]`, `rule_set_id` | board only |
| Report location `<project>/tapeout/density/<top>.json`, `.txt`, `.check_density.log`; `-o` override | 4 | Density report (Q-TAPEOUT-50) | `report_paths[]` | board only |
| Running card: "Generating fill" (tile k of n), "Checking density" (tile row k of n), progress bar, Running chip, Cancel; ◆ TAPEOUT-FILLGEN-006 note | 5 | In-process execution on every platform | `run_state` (`idle`, `running`, `cancelling`, `done`), `progress_done`, `progress_total`, `can_cancel` | board only |
| Fill status chip ◆ No fill / ● Fill current / ▲ Fill stale | 6 | Fill staleness (Q-TAPEOUT-48) | `fill_status` (`none`, `current`, `stale`) | board only |
| Stale tooltip "Fill stale · ▲ TAPEOUT-FILLGEN-008" with stored and current `HEFESTO_FILL_DIGEST` | 6 | Fill staleness | `stored_digest`, `current_digest` | board only |
| Stale banner with Regenerate fill and Check density | 6 | Fill staleness; Fill output and regeneration | `fill_status`, `can_generate`, `can_check` | board only |
| Results header: boundary source and size, "■ 2 rules fail", Rules / Windows tabs, Heat map button | 7 | Density boundary selection; Density report | `boundary_source`, `boundary`, `failing_rule_count`, `results_tab` | board only |
| Rule table: Rule, Scope, Value, Bound, Result (● pass / ■ fail / ◆ info) | 7 | Density rule sets; Density report | `rules[]` (`id`, `layer`, `scope`, `value`, `min`, `max`, `pass`) | board only |
| Reference and true-window values (MET3 `0.312 ref · 0.318 true`) | 7 | sky130 stepped density check; Density report (Q-TAPEOUT-5) | `rules[].reference_value`, `rules[].true_window_value` | board only |
| POLY row: bound "—", "◆ informational" | 7 | sky130 stepped density check (Q-TAPEOUT-16) | `rules[].informational` | board only |
| Unmerged note "▲ unmerged sum would fail (TAPEOUT-DENSITY-006); merged area decides" | 7 | Density rule sets (Q-TAPEOUT-10) | `rules[].unmerged_value` | board only |
| "native (not sign-off)" tag on KLayout-defined rules | 7, 9 | KLayout density decks (Q-TAPEOUT-51) | `rules[].native_not_signoff` | board only |
| Failing windows list: tile, reference value, true-window value, ▲ Δ ≥ 0.001; selected row with Zoom | 8 | Density report ("Navigate to failing window"); sky130 stepped density check (Q-TAPEOUT-5) | `windows[]` (`rect`, `value`, `true_window`, `differs`, `pass`), `selected_window` | board only |
| Report files row with Reveal | 7 | Density report (Q-TAPEOUT-50) | `report_paths[]` | board only |
| Imported KLayout values: Native and "KLayout deck (imported)" columns, "not in run", ▲ for differences ≥ 0.001, Open sign-off checklist… | 9 | KLayout density decks (Q-TAPEOUT-51) | `rules[].imported_value`, `rules[].imported_source` | board only |

## Canvas overlays (D14; task 10.4)

| Element | Board pin | Requirement (`tapeout-fill-and-density`) | View-model field (`fill_density_model` / `fill_density_overlay`) | Status |
|---|---|---|---|---|
| Heat map toolbar: layer picker, Reference / True window toggle (sky130 only), hide | 10 | Density report | `heat_layer`, `heat_values` (`reference`, `true_window`), `heat_visible` | board only |
| Heat map cells: one per window at its step origin, sequential lightness scale (no layer-like hue) | 10 | Density report; Window coverage measurement | `heat_cells[]` (`rect`, `value`) | board only |
| Legend with sequential scale 0.00 to 1.00 and bound lines ("min 0.35", "max 0.60") | 10 | Density report; Density rule sets | `heat_min`, `heat_max` | board only |
| Failing windows outlined (■ "fails bound" in the legend) | 10 | Density report | `heat_cells[].fails` | board only |
| Selected window outline and value popover (reference, true window, ▲ differ, ■ below min, corners in µm) | 10 | Density report ("Navigate to failing window"); sky130 stepped density check (Q-TAPEOUT-5) | `selected_window` | board only |
| POLY heat map without bound lines or outlines; "◆ informational · no bounds" | 11 | sky130 stepped density check (Q-TAPEOUT-16) | `heat_min`, `heat_max` empty; `rules[].informational` | board only |
| Fill overlay on (dimmed, default) and off | 12 | Fill output and regeneration | `show_fill` | board only |
| Instance context menu "No fill over" (check item), `fillgen nofill add amp1`, `HEFESTO_NOFILL` note, ◆ No fill over chip | 13 | Fill blockage and protected regions (Q-TAPEOUT-49); Fill and density commands | `nofill_uses[]`, `nofill_checked` | board only |

## Menus and iPadOS (D14; task 10.3)

| Element | Board pin | Requirement (`tapeout-fill-and-density`) | View-model field | Status |
|---|---|---|---|---|
| Tapeout > Fill & Density… (Tapeout menu created if absent) | 14 | Fill and density commands | menu entry (`menu_bar_model`), opens `visible` | board only |
| View > Fill overlay check item | 14 | Fill output and regeneration | `show_fill` | board only |
| iPad-width note: sidebar sheet and bottom sheet below 700 pt; no KLayout on iPadOS, every KLayout-defined rule native and not signed off; 10,000,000 fill-shape cap | 15 | In-process execution on every platform; KLayout density decks ("IHP native density on iPadOS"); Fill and density input limits | `compact_layout`, `rules[].native_not_signoff` | board only |

## Open items for the round integration

1. `fillgen run` has no flag for `gds_layers` (spec "Fill and density commands" lists `-recipe`, `-keep` and `-o` only), so the panel's x/99 / x/28 segment has no console line to issue. The board draws the segment, and the notes say SHELL keeps it disabled unless the recipe or a shuttle profile sets it. A proposed row (add `fillgen run -gds_layers x99|x28`) is for the round integration to raise.
2. `hefesto-design-system` has no sequential (heat-map) scale token. The board uses a lightness ramp from surface-2 (#20242B) to the icon token (#C9CED6), so no hue can be mistaken for a layer and the white selection stays distinct. A token row in "Color tokens and themes" belongs to the design-system owner.
3. The IHP recipe id on the board (`ihp-sg13g2-native`) is illustrative; task 3.2 fixes the id in `assets/tapeout/fill/ihp.json`, and the board is updated to match.
4. `hefesto-design-system` "Screen patterns follow the reference mockups" needs a bullet for this screen (scenario "New screen"). That spec is outside this workstream.

## Sign-off

- Board drawn: 2026-12-02 (DESIGN, round 1).
- [ ] Design review sign-off (reviewer, date and any board changes asked for). Pending with the user: it is a personal item and is not recorded by an agent. SHELL starts 10.3 and 10.4 after it.
- [ ] Manual runs on Linux and macOS (task 10.3): todo (round 3, SHELL).
