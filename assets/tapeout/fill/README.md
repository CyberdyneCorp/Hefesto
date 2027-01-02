# Fill recipes and density rule sets

The bundled fill recipes and density rule sets of capability
tapeout-fill-and-density (requirements "Fill recipe registry", "Density
rule sets", "Fill recipe and rule-set data"; decisions Q-TAPEOUT-4..10,
-16, -45, -46, -52). One file per PDK family:

| File | Serves | Recipes | Rule sets |
|---|---|---|---|
| `sky130.json` | sky130A, sky130B | `sky130-fill` (default), `sky130-fill-extent` | `sky130-checkdensity` (default, exact), `sky130-precheck` |
| `gf180mcu.json` | gf180mcuA..D | `gf180mcu-native` (default), `gf180mcu-metfill` | `gf180mcu-precheck` |
| `ihp.json` | ihp-sg13g2, ihp-sg13cmos5l | `ihp-native` | `ihp-density` |

The build embeds these files in the core
(`src/core/src/tapeout/fill/recipe/sources.cmake`), so every platform,
iPadOS included, has them without an install path. A project file (setting
`tapeout.fill.recipes`) and a PDK pack's `libs.tech/hefesto/fill.json` come
first in the lookup; the first file that defines an id wins for that id.

Licence boundary (design D2): these files hold rule values only. Every rule
and every fill layer carries a source trace (file, pinned commit, rule or
key name, and lines where known). No deck or script code is copied. The
values come from:
- open_pdks (Apache-2.0): `generate_fill.py`, `check_density.py` and the
  `wafflefill`/`metfill` styles, read in the PDK data sets of
  `scripts/fetch_pdk.py` (open_pdks 5740c4a8; the scripts are pinned at
  c6df28c1 for the goldens);
- mpw_precheck 0941bdc1 (Apache-2.0): `met_min_ca_density.lydrc`,
  `gf180mcu_density.lydrc`;
- IHP-Open-PDK 5e6d592e (Apache-2.0): `density.drc`, `layers_def.drc` and
  `sg13g2_tech_default.json`.

`gf180mcu-precheck` holds the gf180mcu density deck's rules as
TAPEOUT-FILL-DEN-10 captured them (gf180mcu_fd_pv 6290c634; tasks.md 4.5):
global rules DCF.1b, DCF.1d, PL.8, M1.4–M5.4 and MT.3, and the region rule
DCF.1a, listed but not measured natively (Q-TAPEOUT-235). The deck has no
window rules (Q-TAPEOUT-7, Q-TAPEOUT-77), so `gf180mcu-native` fills each
100 µm window (Q-TAPEOUT-123) to the global minimum of its layer (COMP 0.25,
Poly2 0.14, Metal1–5 0.30).

## Format (schema 1)

JSON; unknown fields, a wrong `schema`, a missing required field, a wrong
type or a value out of range reject the whole file (`TAPEOUT-FILLGEN-002`,
or `TAPEOUT-DENSITY-002` for a path under `/rule_sets`). Lengths are in
micrometres and must be whole nanometres; sizes (tile, window, step,
lattice cell and pitch) are 1 µm to 100 mm, the halo is at most half the
tile, densities are 0 to 1. Limits (Q-TAPEOUT-46): 1 MiB per file, nesting
depth 64, 256 recipes and 1,024 rules per file, 64 fill layers per recipe.
`note` (a string) is allowed on the file, recipes, layers, rule sets and
rules.

```
{ "schema": 1, "family": <string>, "recipes": [<recipe>...], "rule_sets": [<rule set>...] }

recipe:     id, pdks[], default?, kind (magic-tiled-style | magic-paint-style | native),
            tech?, style? (required for magic-*), variant?, tile_um (magic-tiled-style), halo_um?,
            window_um, step_um (native), layers[<layer>], blockages[]?, x28_map[{from, to}]?,
            x28_source?, options?{clamp (reference | extent), gds_layers (x99 | x28), layers[],
            keep_tiles}, rule_set?, provisional?, source?
layer:      name, paint_type? (magic-paint-style), gds [layer, datatype], drawn?, target? (native),
            lattice? {cell_um, pitch_um, drawn_spacing_um?, source} (native), on_request?, source?
rule set:   id, pdks[], default?, kind (check-density | native), boundary[{name, gds}]?, rules[<rule>]
rule:       id, layer, scope (global | window | region), window_um, step_um (window), min?, max?,
            blocking? (default: true when a bound is given), exclusive? (default false: a value
            equal to a bound passes; true: it fails, Q-TAPEOUT-341), source, note?
source:     {file, ref, rule?, lines?}
```

A rule's `layer` is a density-style layer (`m1_all`) in a `check-density`
rule set, and GDS layers in a `native` one: `+` joins and `-` subtracts
`layer/datatype` terms; a datatype may be a list of ranges as in the deck
(`67/0-4,6-9,11-43,45-*`).
