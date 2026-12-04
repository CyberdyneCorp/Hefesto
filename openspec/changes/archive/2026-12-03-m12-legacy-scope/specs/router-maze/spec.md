## MODIFIED Requirements

### Requirement: Derived search quantities
Before each route the engine SHALL compute:
- For a route layer: `effWidth = width`; for each type u with `spacing >= 0`: `bloatBot(u) = width + spacing(u) - 1`, `bloatTop(u) = spacing(u)`; otherwise both -1.
- For a route contact: `effWidth = max(width, width(layer1), width(layer2))`; for each type u, its own pair `(width + spacing(u) - 1, spacing(u))` (or `(-1,-1)` when `spacing(u) < 0`) and both layers' pairs are computed the same way and `bloatBot(u)`, `bloatTop(u)` are the component-wise maxima of the three pairs.
- `contextRadius` = max `bloatBot(u)` over all active route types and all u (start value 0).
- Max walk length AUTOMATIC → `2 * contextRadius`.
- Bounds increment AUTOMATIC → `30 * min over active layers (width + spacing(layer, its own type))`, or 100 if no layer is active. A layer whose pitch (width + own spacing) is 0 or less, such as a type without DRC width and spacing rules, is left out of the minimum in both `magic-compat` settings, and the value is 100 when no active layer has a positive pitch (Q-LEGACY-146): Magic takes the pitch 0, so its increment is 0, every lazy generation covers a point and the coverage loop of an extension never ends.
- Bounding rectangle `B`: the bounds hint expanded by `2*contextRadius` on every side, or else the whole representable plane shrunk on every side by `3 * (maxSpacing + maxWidth + 2)`, where the maxima are over all route types of the style (active or not) and all spacing entries.
- In both `magic-compat` settings a route type's width, length and spacings above 2^25 (33554432) are taken as 2^25, so these quantities (bloats, `2 * contextRadius`, `30 * pitch` and the plane's shrink) fit an int: a rescale saturates a width or spacing at the largest int, and Magic's int arithmetic then overflows (undefined behavior). No real design rule comes near the cap.

Enumeration orders (these determine tie-breaking everywhere below):
- *Layer order*, *contact order* and *type order* = the order of the `layer` / `contact` statements in the style (style copies made for `iroute` preserve it).
- *Active layer order* and *active type order* = the REVERSE of the layer / type order, restricted to active entries.
- *Contacts of a layer* = the contacts naming that layer, in REVERSE contact order, including inactive ones (callers skip inactive contacts where stated).

Compatibility: exact
(Magic ref: mzrouter/mzSubrs.c:60-270, mzrouter/mzTech.c:455-495, mzrouter/mzTech.c:1170-1205, mzrouter/mzMain.c:280-370)
(See Q-LEGACY-146.)

#### Scenario: Bounds increment
- **GIVEN** active layers with (width, self-spacing) of (3,3) and (4,4)
- **WHEN** a route starts with bounds increment AUTOMATIC
- **THEN** the bounds increment is 180

#### Scenario: Bounds increment with a route layer of pitch 0
- **GIVEN** active layers with (width, self-spacing) of (3,3) and (3,4), and a third active layer with width 0 and no spacing rule (the derived sky130A style's metalrdl), in either `magic-compat` setting
- **WHEN** a route starts with bounds increment AUTOMATIC
- **THEN** the bounds increment is 180, not 0 (used as 1), and a route across a block of rows with two terminals far apart completes after a bounded number of lazy generations, with the path and cost of the same route with the increment set to 180

#### Scenario: Derived quantities near the int limit
- **GIVEN** an active route layer with width 2147483645 and every spacing 2147483645, in either `magic-compat` setting
- **WHEN** a route starts with bounds increment and max walk length AUTOMATIC
- **THEN** width and spacings are taken as 2^25, the bounds increment is 30 * 2^26 and the max walk length 2 * (2^26 - 1), not values from an overflowed pitch or radius

#### Scenario: Contact bloat
- **GIVEN** contact width 4 with spacing(contact, metal1) = 2, layer metal1 width 3 with spacing(metal1, metal1) = 3, layer metal2 width 3 with spacing(metal2, metal1) = -1
- **WHEN** derived quantities are computed
- **THEN** for u = metal1 the contact has `bloatBot = max(4+2-1, 3+3-1, -1) = 5` and `bloatTop = max(2, 3, -1) = 3`

#### Scenario: Active order is reversed
- **GIVEN** a style declaring `layer m2 ...` then `layer m1 ...`, both active
- **WHEN** the active layer order is formed
- **THEN** metal1 is visited before metal2
