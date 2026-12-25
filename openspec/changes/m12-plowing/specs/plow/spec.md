## MODIFIED Requirements

### Requirement: plow command
The `plow` command SHALL take a first argument matched case-insensitively as a unique prefix of: `boundary`, `help`, `horizon`, `jogs`, `selection`, `straighten`, `noboundary`, `nojogs`, `nostraighten`; if it matches none it is parsed as a Manhattan direction name (`north`, `south`, `east`, `west`, `up`, `down`, `left`, `right` and their accepted abbreviations), transformed from root to edit-cell orientation, meaning "plow in that direction". Behaviour:

| Form | Effect / output |
|---|---|
| `plow` *dir* `[layers]` | Plow the box (see "Box plow initial edges"); `layers` default `*,l,subcell,space`. Prints `Reduced plow size to stay within the boundary.` if a boundary limited it and moves the box accordingly. |
| `plow boundary` | Set the plow boundary to the box (one boundary at a time). |
| `plow noboundary` | Remove the boundary. |
| `plow horizon [n]` | Set (if n given) and print the jog horizon: `Jog horizon set to %d units.` or `Jog horizon set to infinity.` |
| `plow jogs` | Horizon = 0, prints `Jog insertion re-enabled (horizon 0).` |
| `plow nojogs` | Horizon = infinity, prints `Jog insertion disabled.` |
| `plow straighten` / `nostraighten` | Enable/disable automatic straightening after each plow; prints `Jogs will be straightened after each plow.` / `Jogs will not be straightened automatically.` |
| `plow selection [dir [amount]]` | Plow the selection (see "Selection plow"). |
| `plow help` | Prints `Plow commands have the form "plow option",`, `where option is one of:`, an empty line, one line per option (two spaces, the option, a tab and its description, in the order of the first sentence; `selection [direction [amount]]` is followed by a newline, two tabs and `plow the selection`), an empty line, then `Option may also be any Manhattan direction, which` / `causes the plow to be moved in that direction.` |

`n` of `plow horizon` is parsed as a relative x distance in the current units (capability `cmd-coordinates-and-units`) and is limited as in "Plow input limits"; a negative value is stored and acts as 0. The window and edit-cell checks run only for a direction, `boundary`, `noboundary` and `selection`; `help`, `horizon`, `jogs`, `nojogs`, `straighten` and `nostraighten` work without a window. The argument count is checked for `boundary`, `noboundary`, `jogs` and `nojogs` (exactly one argument), `horizon` (one or two) and a direction (at most two); `help`, `straighten`, `nostraighten` and `selection` ignore extra arguments.

Defaults: horizon 0 (edges are never extended, so jogs are inserted freely), straightening off, no boundary. Infinity is the integer `2^30 - 4`. Errors, all on standard error:
- no argument: `  Type "plow help" for help.`;
- ambiguous option: `Ambiguous plowing option: "%s"` then `  Type "plow help" for help.`;
- invalid option or direction: `"%s" isn't a valid plow option.  Type "plow help" for help.` (one line);
- wrong argument count: `Wrong number of arguments to %s option.` then, with `magic-compat` ON, `Type ":plow help" for help.` and, with it OFF, `Type "plow help" for help.` (see Q-LEGACY-60);
- no window: `Point to a window first`; no edit cell: `There is no edit cell!`.

A plow, with its straightening pass, is one undo step (see "Plow interruption and undo").

Compatibility: behavioral
(Magic ref: plow/PlowCmd.c:84-330, plow/PlowMain.c:55-62)

#### Scenario: Disable jogs
- **WHEN** `plow nojogs` is executed
- **THEN** `Jog insertion disabled.` is printed and subsequent plows extend every moving edge to its natural jog (see "Jog horizon extension")

#### Scenario: Ambiguous option
- **WHEN** `plow no` is executed
- **THEN** `Ambiguous plowing option: "no"` is reported, followed by `  Type "plow help" for help.`

#### Scenario: Wrong argument count with magic-compat ON
- **GIVEN** `magic-compat` is ON
- **WHEN** `plow jogs 3` is executed
- **THEN** `Wrong number of arguments to jogs option.` and `Type ":plow help" for help.` are reported and the horizon is unchanged

#### Scenario: Wrong argument count with magic-compat OFF
- **GIVEN** `magic-compat` is OFF
- **WHEN** `plow jogs 3` is executed
- **THEN** `Wrong number of arguments to jogs option.` and `Type "plow help" for help.` are reported

#### Scenario: Invalid option on one line
- **WHEN** `plow bogus` is executed
- **THEN** the single line `"bogus" isn't a valid plow option.  Type "plow help" for help.` is reported

#### Scenario: Horizon without a window
- **GIVEN** no layout window is open
- **WHEN** `plow horizon 10` is executed
- **THEN** `Jog horizon set to 10 units.` is printed

### Requirement: Plowing rules derived from DRC
While the DRC section is read, plowing SHALL derive width and spacing rule tables indexed by (LHS type, RHS type) from `width`, `spacing`, `edge` and `edge4way` statements only; every other DRC statement, and these statements with a field count outside width 4, spacing 6, edge/edge4way 8–9, are ignored by plowing. Let `P(X)` be the plane on which all types of set X lie (contacts mapped to their image on that plane; the statement is ignored if there is none) and `T(p)` all types of plane p.

- `width types d`: p = P(types); for every i in `T(p) \ types` and every j in `types` on the same plane as i: rule in `W[i][j]` with distance d, `OK = types`, `LT = T(p) \ types`, check plane p, flags {width}.
- `spacing A B d touching_ok`: only if P(A) = P(B) = p. Let `R = T(p) \ (A ∪ B)`. For i in A and j in R (i ≠ j, same plane): rule in `S[i][j]` with `OK = T(p) \ B`, `LT = T(p) ∩ (A ∪ B)`, no flags; unless A = B, also for i in B and j in R: `OK = T(p) \ A`, same `LT`.
- `spacing A B d touching_illegal`: `R = complement(A)`, `R' = complement(B)`. For i in A, j in R (i ≠ j, same plane), one rule per plane q of P(B), with check plane q, `OK = T(q) \ B`, no flags, and outline types `LT = T(q) ∩ B` with `magic-compat` ON or `LT = T(q) ∩ A` with it OFF (see Q-LEGACY-101); unless A = B, for i in B, j in R', one rule per plane q of P(A) with `OK = T(q) \ A`, `LT = T(q) ∩ B`.
- `edge A B dist OK C cdist [plane]` and `edge4way ...`: requires P(A) = P(B); `d = max(dist, cdist)`; `p0 = P(C)`; check plane `pc` = the named plane if given, else `p0`; `OKset` = the image of OK; the origin flag `o` is {edge} for `edge` and {edge4way} for `edge4way`. For i in A, j in B: `S[i][j]` with `OK = OKset`, `LT = T(p0) \ C`, check plane `pc`, flags `o`. If `B ≠ C`, for i in A, j in C an extra rule in `S[i][j]` with `OK = OKset`, `LT = T(p0) \ B`, check plane `pc`, flags `o ∪ {penumbra-only}`. For `edge4way` additionally, for every i in `T(pc) \ OKset` and j in `OKset`: `S[i][j]` with `LT = {i}`, `OK = T(p0) \ A`, check plane `p0`, flags `o ∪ {edge-back}`.
- The origin flags (edge, edge4way, edge-back) do not change how a rule is applied; they take part in the equality test below and in the `*plow techshow` dump (see Q-LEGACY-61).
- New rules are prepended to their bin, so a bin lists rules in reverse order of creation.
- After the DRC section, each bin is reduced: scanning candidates from the head, a candidate is deleted when another rule still in the bin has distance >= its distance, equal flags (all five flags), equal check plane, equal `LT`, and `OK` that is a subset of the candidate's `OK` (of two identical rules the earlier one in the list is deleted). `maxDist[t]` is then computed.
- When the grid is rescaled by n/d, rule distances are scaled with remainder tracking so that repeated scaling is reversible (distance rounded up when not exact).

Compatibility: exact
(Magic ref: plow/PlowTech.c:180-640, plow/PlowTech.c:643-766, plow/PlowTech.c:898-998, plow/plowInt.h:197-202)

#### Scenario: Width rule bin
- **GIVEN** the DRC rule `width metal1 3` on a plane holding only space, metal1 and m2contact
- **WHEN** plowing rules are derived
- **THEN** bin (space, metal1) contains a width rule of distance 3 whose ok-types are {metal1} and whose outline types are {space, m2contact}

#### Scenario: Duplicate rules collapse
- **GIVEN** `spacing metal1 metal1 3 touching_ok` appearing twice
- **WHEN** the bins are reduced
- **THEN** bin (metal1, space) contains exactly one spacing rule of distance 3

#### Scenario: Edge rule kept beside an equal spacing rule
- **GIVEN** a `spacing` rule and an `edge` rule that derive rules with the same distance, check plane, outline types and ok-types in one bin
- **WHEN** the bins are reduced
- **THEN** both rules stay, because their flags differ

### Requirement: Box plow initial edges
Plowing the box in direction D SHALL treat the box side opposite to D as the plow and sweep it to the side in direction D. In the canonical frame let the box be `B = [bx0, bx1] × [by0, by1]`; if `bx0 = bx1` nothing happens. Let `R = [bx0 - 1, bx1] × [by0, by1]`. The working planes are loaded with R expanded by H on every side. The *plow distance* used for clamping is `bx1 - (bx0 - 1)`, i.e. the box width plus 1, with `magic-compat` ON, and the box width `bx1 - bx0` with it OFF (see Q-LEGACY-98). Initial edges, all flagged *initial*:

- On every paint plane, an initial shadow search of R with transparent set = the complement of the layer set queues each reported edge with `newx = bx1`. With the default layers (all paint types and space) every type is opaque, so for each y only the first type change at `bx0 <= x < bx1` is queued.
- If `subcell` is in the layer set, for every use whose bounding box U overlaps B: if `U.xbot < bx0` and `U.xtop >= bx1` it is not moved; else if `U.xbot < bx0` it is dragged by its front, `move = bx1 - U.xtop`; otherwise it is pushed, `move = bx1 - U.xbot`. Its cell edge is queued with `newx = U.xtop + move`.

Compatibility: exact
(Magic ref: plow/PlowMain.c:491-556, plow/PlowMain.c:660-800, plow/PlowMain.c:1425-1520, plow/PlowSearch.c:293-422)

#### Scenario: Plow right across a wire
- **GIVEN** a metal1 rectangle (10,0)-(13,20) in an otherwise empty cell, DRC `width metal1 3`, and the box (5,0)-(20,20)
- **WHEN** `plow right` is executed
- **THEN** the initial edge space|metal1 at x = 10 is queued with newx 20, the umbra width rule queues the edge at x = 13 with `20 + min(3, 13 - 10) = 23`, and the metal1 rectangle becomes (20,0)-(23,20)

#### Scenario: Plow distance by mode
- **GIVEN** the box (5,0)-(20,20)
- **WHEN** a box plow is started
- **THEN** the plow distance is 16 with `magic-compat` ON and 15 with it OFF

### Requirement: Edge processing
The main loop SHALL pop edges as specified and, for each edge E with `newx > x` that is not skipped by the boundary check ("Plow boundary"), process it:

```
if E is a cell edge:
    m = E.newx - E.x
    if m > move(use)            (an unset move compares as below)
        move(use) = m; changed ∪= rect(E) ∪ (use bbox translated by m)
        apply the cell rule ("Cell rules")
    return
if every right-side tile along E already has trail >= E.newx: return
if jogHorizon > 0: extend E ("Jog horizon extension")
changed ∪= [E.x, E.newx] × [E.ybot, E.ytop]
apply the search rules in table order ("Plow search rules")
move E ("Working representation and final geometry")
```

An unset move compares as 4 with `magic-compat` ON (Magic's sentinel truncated to an integer on 64-bit hosts) and as 0 with it OFF (see Q-LEGACY-97). The session's interrupt flag is polled before each popped edge ("Plow interruption and undo").

When the queue is empty, the changed area (canonical frame) is grown by 1 on every side and written back ("Result write-back"); nothing is written if it is empty.

Compatibility: exact
(Magic ref: plow/PlowMain.c:1521-1650, plow/PlowMain.c:558-660)

#### Scenario: Edge with no remaining work
- **GIVEN** an edge whose right-side tile already has trail 25 and a popped copy with newx 22
- **WHEN** it is processed
- **THEN** no rule is applied and the geometry is unchanged

#### Scenario: Small first cell move by mode
- **GIVEN** a use with bbox (10,0)-(20,10), not yet moved, and the box (5,0)-(14,10)
- **WHEN** `plow right` is executed
- **THEN** with `magic-compat` ON the use's cell edge (move 4) is not applied and the use stays at x 10, and with it OFF the use moves by 4

### Requirement: Cell rules
Subcell uses SHALL be moved as rigid units:

- **Find cells (rule 24)**: for each use U overlapping `[E.x - 1, E.newx + H] × [E.ybot - H, E.ytop + H]`: if `U.xbot <= E.x`, `m = E.newx - E.x` (dragged); else `m = E.newx + min(U.xbot - E.x, H) - U.xbot` (pushed, keeping H or the smaller original gap). Queue U's cell edge with `newx = U.xtop + m` when U's move is smaller than m; with `magic-compat` ON a use whose move is unset is never queued here, and with it OFF an unset move counts as 0 (see Q-LEGACY-97).
- **Cell rule** (when a cell edge E of use U is processed and U moves by m): on every paint plane, (a) every tile T overlapping `[U.xbot - 1, U.xtop + H] × [E.ybot - H, E.ytop + H]` is dragged: if `left(T) <= U.xbot - 1`, atomize `[right(T), right(T) + m]` unless `lead(T) >= U.xtop + H` or `lead(T) >= right(T) + m`; otherwise atomize `[left(T), left(T) + m]` unless `trail(T) >= left(T) + m`; the y-range is the tile's clipped to the search area; (b) a forward shadow search of `[E.x - 1, E.newx + H] × [E.ybot - H, E.ytop + H]` with no transparent types queues each edge F with `newx = E.newx + min(F.x - E.x, H)` when larger than F's trail. Then (c) uses overlapping `[U.xbot - 1, E.newx + H] × [E.ybot - H, E.ytop + H]` are handled as in "find cells".

Compatibility: exact
(Magic ref: plow/PlowRules2.c:856-1104, plow/PlowMain.c:1540-1580)

#### Scenario: Cell pushed by the plow (verify against Magic)
- **GIVEN** a subcell use with bbox (10,0)-(20,10) and the box (5,0)-(15,10)
- **WHEN** `plow right` is executed
- **THEN** the use is queued with move 5 and is translated by +5 in x

#### Scenario: Paint pushes an unmoved cell only with magic-compat OFF
- **GIVEN** a metal1 wire (2,0)-(5,10), a use with bbox (8,0)-(18,10) not crossed by the box, and the box (0,0)-(4,10)
- **WHEN** `plow right` moves the wire into the use's halo
- **THEN** with `magic-compat` ON the use stays where it is, and with it OFF the use is pushed so that the wire keeps its original gap to it

### Requirement: Plow search rules
For each processed paint edge E (LHS l, RHS r) the following rules SHALL be applied in exactly this order, each only when l is in its LHS set and r in its RHS set; the rule list each rule receives is in the last column (`Wreal` = the real-width list of "Real width", `Wmin = W[l][r]`, `S = S[l][r]`):

| # | Rule | LHS set | RHS set | Rules |
|---|---|---|---|---|
| 1 | Clear umbra | all | all but space | none |
| 2 | Umbra width | LHS of any width bin | RHS of any width bin | Wreal |
| 3 | Umbra spacing | LHS of any spacing bin | RHS of any spacing bin | S |
| 4 | Top penumbra width | as 2 | as 2 | Wreal |
| 5 | Top penumbra spacing | as 3 | as 3 | S |
| 6 | Bottom penumbra width | as 2 | as 2 | Wreal |
| 7 | Bottom penumbra spacing | as 3 | as 3 | S |
| 8 | Top fixed-RHS penumbra | all | fixed | runs only if S is empty |
| 9 | Bottom fixed-RHS penumbra | all | fixed | runs only if S is empty |
| 10 | Top width slivers | as 2 | as 2 | Wmin |
| 11 | Top spacing slivers | as 3 | as 3 | S |
| 12 | Bottom width slivers | as 2 | as 2 | Wmin |
| 13 | Bottom spacing slivers | as 3 | as 3 | S |
| 14 | Inside slivers | not fixed | not fixed | none |
| 15 | Top illegal edges | all | all | none |
| 16 | Bottom illegal edges | all | all | none |
| 17 | Top covering | covered | all | none |
| 18 | Bottom covering | covered | all | none |
| 19 | LHS fixed | fixed | all | none |
| 20 | RHS fixed | all | fixed | none |
| 21 | Drag stubs | neither drag nor space | drag | none |
| 22 | LHS contact | contact | all | none |
| 23 | RHS contact | all | contact | none |
| 24 | Find cells | all | all | none |

A rule whose list is empty does nothing. Unless stated otherwise, impacted edges are queued with the **impact formula**: for an edge F reported by a search on behalf of E with rule distance d (0 for rules without a list),

```
newx(F) = E.newx + min(d, F.x - E.x)
queue F only if newx(F) > F.newx (the trail of F's right tile)
```

so existing separations smaller than d are preserved, never increased. With `magic-compat` ON the penumbra-only flag is honoured only by the inside-sliver rule; with it OFF the umbra width and umbra spacing rules (2 and 3) also skip rules flagged penumbra-only, and the other rules are unchanged (see Q-LEGACY-100).

Compatibility: exact
(Magic ref: plow/PlowMain.c:2045-2200, plow/PlowMain.c:1652-1743, plow/PlowRules1.c:1005-1028)

#### Scenario: Spacing preserved, not increased
- **GIVEN** DRC `spacing metal1 metal1 3 touching_ok`, metal1 boxes A=(0,0)-(3,10) and B=(5,0)-(8,10) (existing separation 2), and A's right edge moving from x=3 to x=10
- **WHEN** the umbra spacing rule is applied
- **THEN** B's left edge is queued with `newx = 10 + min(3, 5 - 3) = 12`

#### Scenario: Penumbra-only rule in the umbra by mode
- **GIVEN** an `edge` rule whose corner types differ from its right types, so that its bin holds a penumbra-only rule of distance 4, and material of the rule's right type 2 units right of a moving edge, inside the umbra
- **WHEN** the umbra spacing rule is applied
- **THEN** with `magic-compat` ON the material's edge is queued by the penumbra-only rule, and with it OFF that rule does not queue it

### Requirement: Inside sliver rule
Rule 14 SHALL apply only to edges flagged initial whose height `h = E.ytop - E.ybot` is less than H. Top case: enumerate, in tile-enumeration order, the tiles of the one-unit strip `[E.x - 1, E.newx] × [E.ytop, E.ytop + 1]`:

```
t0 = none
for each tile T:
  if t0 = none:
      t0 = type(T); X = [E.x, min(E.newx, lead(T))]
      if lead(T) >= E.newx: scan(t0); stop
  elif type(T) = t0:
      X.xtop = max(X.xtop, min(E.newx, lead(T))); if lead(T) >= E.newx: scan(t0); stop
  else:
      t1 = type(T)
      if (l ≠ space and r ≠ space) or t0 covered or t1 covered or t0 ≠ l or t1 ≠ r:
          scan(t0); stop
      scan(t0); X = [X.xtop, E.newx]; scan(t1); stop
scan(t): for each rule ρ in S[t][l], then in W[t][l], skipping penumbra-only rules and rules with d(ρ) <= h:
      Y = [E.ytop - d(ρ), E.ybot]
      for each tile T' not of OK(ρ) overlapping X × Y on ρ's check plane, in tile-enumeration order:
          if left(T') >= X.xbot: atomize [left(T'), E.newx] × ([bottom(T'), top(T')] ∩ Y)
```

With `magic-compat` ON the search of `scan` uses ORIGINAL tile coordinates, as written. With it OFF it uses final coordinates: T' qualifies when `[trail(T'), lead(T')] × [bottom(T'), top(T')]` overlaps `X × Y`, and the test is `trail(T') >= X.xbot`; the atomized area is unchanged (see Q-LEGACY-102).

The bottom case uses the strip `[E.x - 1, E.newx] × [E.ybot - 1, E.ybot]` and `Y = [E.ytop, E.ybot + d(ρ)]`.

Compatibility: exact
(Magic ref: plow/PlowRules3.c:70-401)

#### Scenario: Tall initial edge is exempt
- **GIVEN** H = 6 and an initial edge of height 10
- **WHEN** the inside sliver rule is considered
- **THEN** it does nothing

#### Scenario: Moved tile seen only with magic-compat OFF
- **GIVEN** a short initial edge whose sliver search area `X × Y` holds no tile in original coordinates but a tile whose recorded trail has already moved it into `X × Y`
- **WHEN** the inside sliver rule scans
- **THEN** with `magic-compat` ON nothing is atomized, and with it OFF the tile's area up to `E.newx` is atomized

### Requirement: Jog horizon extension
When the jog horizon h is greater than 0 (including infinity), each processed paint edge E SHALL, before its rules are applied, be extended to the nearest natural jog of its LHS outline within h:

```
hTop = E.ytop + h; hBot = E.ybot - h
# upward
yb = y = E.ytop; L = tile at (E.x - 1, E.ytop); changedTop = none
while right(L) = E.x and type(L) = E.ltype and bottom(L) < hTop:
    y = top(L)
    if changedTop is none: for the right neighbours R of L with top(R) > yb, top to bottom:
        if type(R) ≠ E.rtype: changedTop = bottom(R)
    L = tile above L at its left side; yb = y
newTop = E.ytop
if E.ytop < y <= hTop: newTop = y; E.ytop = changedTop if set else y
# downward
yt = y = E.ybot; R = tile at (E.x, E.ybot - 1); changedBot = none
while left(R) = E.x and top(R) > hBot:
    y = bottom(R)
    if changedBot is none and type(R) ≠ E.rtype: changedBot = top(R)
    for the left neighbours L of R with bottom(L) < yt, bottom to top: if type(L) ≠ E.ltype: y = top(L)
    if y > bottom(R): break
    R = tile below R at its left side; yt = y
newBot = E.ybot
if hBot <= y < E.ybot: newBot = y; E.ybot = changedBot if set else y
atomize [E.x, E.newx] × [E.ytop, newTop] and [E.x, E.newx] × [newBot, E.ybot] when nonempty
```

With `magic-compat` ON a straight boundary whose last LHS tile ends exactly at `hTop` is therefore extended to `hTop` without a jog there. With it OFF an end of E is extended only when its walk stopped at a real jog of the LHS outline (the next tile does not continue the boundary: it is not at `E.x` or not of `E.ltype`, or a left neighbour of another type ends the downward walk); a walk stopped only by the horizon leaves that end unextended (see Q-LEGACY-103).

Compatibility: exact
(Magic ref: plow/PlowMain.c:1140-1320)

#### Scenario: Whole wire moves with a large horizon
- **GIVEN** a lone metal1 wire `(10,-20)-(13,30)`, `plow horizon 50`, and the box (5,0)-(20,10)
- **WHEN** `plow right` is executed
- **THEN** the initial edge y 0..10 is extended to y -20..30 and the whole wire becomes (20,-20)-(23,30)

#### Scenario: Default horizon inserts a jog
- **GIVEN** the same wire with horizon 0
- **WHEN** `plow right` is executed with the box (5,0)-(20,10)
- **THEN** the part y 0..10 moves to x 20..23 while the parts beyond the penumbra pieces stay at x 10..13

#### Scenario: Horizon on a tile boundary by mode
- **GIVEN** a metal1 wire whose LHS boundary is straight from y 0 to y 40 but split into tiles at y 20 by material on its right, an edge y 0..10, and `plow horizon 10`
- **WHEN** the edge is extended upward
- **THEN** with `magic-compat` ON it is extended to y 20, and with it OFF its top end stays at y 10

### Requirement: Result write-back
After propagation the edit cell SHALL be updated from the working planes, in this order, using the changed area C grown by 1 and mapped back to edit-cell coordinates (C'):

1. The cell is marked modified (new timestamp).
2. Every use whose move is set and non-zero is translated by its move in the plow direction (east +x, west −x, north +y, south −y). With `magic-compat` OFF a locked use with a non-zero move stops the write-back first (see "Locked cell uses in plowing").
3. Labels: for each label of the edit cell whose type is not space and whose rectangle touches C', search the working plane of its type over the label rectangle (canonical frame) grown by 1 for tiles of exactly the label's type; for each such tile T, `adjust = lead(T) - label.xtop` if `label.xtop = right(T)`, else `trail(T) - label.xbot`; the label is translated by the largest positive adjust (unchanged if none).
4. Paint: on every paint plane, C' is erased; then every non-space working tile overlapping C (grown) is painted in full as `[trail, lead] × [bottom, top]`, mapped back, on every plane of its type.
5. Label adjustment: every label touching C' is re-attached to the paint now under it, as after any paint change (capability `layout-labels`, label adjustment after paint changes; its messages print only at the verbosity that prints them elsewhere). Windows are redrawn over C' (with the labels when any label moved).
6. DRC is re-run over C'; if straightening is enabled, C' is then straightened in the plow direction.

Compatibility: exact
(Magic ref: plow/PlowMain.c:558-660, plow/PlowYank.c:353-570, database/DBlabel.c:648-830)

#### Scenario: Label on a moved wire
- **GIVEN** a point label of type metal1 at (11,5) on metal1 `(10,0)-(13,20)` and the box plow of "Box plow initial edges"
- **WHEN** the plow completes
- **THEN** the tile's trail is 20, the adjust is `20 - 11 = 9`, and the label is at (20,5)

#### Scenario: Label left on space is re-attached
- **GIVEN** a label of type metal1 over a metal1 piece that the plow moves away while the label's rectangle is not moved (its type's tiles are outside its search area)
- **WHEN** the write-back completes
- **THEN** the label is re-attached by label adjustment to the paint now under it, as after an erase

### Requirement: Selection plow
`plow selection` SHALL plow the selected paint and cells of the edit cell as if each selected piece were itself a plow, in direction `dir` by `amount` (default 1 unit) when given; without arguments the displacement is from the box lower-left to the cursor point, using the larger-magnitude axis (ties choose the x axis: `|dy| <= |dx|`) and its sign. `amount` is parsed as a relative distance in the current units along the axis of `dir`. With `magic-compat` ON the direction (given or derived) is used in edit-cell coordinates without mapping it from the root; with it OFF it is mapped from root to edit-cell orientation as the box plow's is (see Q-LEGACY-55); in both modes the box moves in the root direction. Initial edges (canonical frame, distance δ, paint edges flagged initial): for each selected paint rectangle `[x0, x1] × [y0, y1]` of type t, on t's home plane, a forward shadow search of `[x0 - 1, x0 + δ] × [y0, y1]` with no transparent types queues the reported edges with `newx = x0 + δ`, and a forward shadow search of `[x1 - 1, x1 + δ] × [y0, y1]` with transparent set {t} queues them with `newx = x1 + δ`; each selected use gets a cell edge with `newx = U.xtop + δ` (not flagged initial). The working planes are loaded with the selection's bounding box extended by δ to the right and by H on all sides; the plow distance for clamping is δ. Requirements and errors: the box must be in a window containing the selection (`"plow selection" uses the box lower-left corner as a place to pick up the selection for plowing, but the box isn't in a window containing the selection`, printed on four lines) and the point must be over the edit cell (`"plow selection" uses the point as the place to plow the selection, but the point doesn't point to the edit cell.`, printed on three lines). After plowing, the box is translated by the (possibly reduced) displacement and the selection is cleared; if a boundary reduced the distance, `Reduced distance to stay in the boundary.` is printed. A distance <= 0 or a selection without edit-cell material does nothing.

Compatibility: behavioral
(Magic ref: plow/PlowCmd.c:210-300, plow/PlowMain.c:438-470, plow/PlowMain.c:828-1140)

#### Scenario: Default distance
- **WHEN** `plow selection right` is executed
- **THEN** the selection is plowed 1 unit to the right and the box moves right by 1

#### Scenario: Selection plow in a rotated edit cell (verify against Magic)
- **GIVEN** a subcell placed rotated by 90° in the root and edited in place, with a selected metal1 wire in it
- **WHEN** `plow selection right 4` is executed
- **THEN** with `magic-compat` ON the wire moves 4 units along the edit cell's own +x axis (up in the root), and with it OFF it moves 4 units right in the root; in both modes the box moves right by 4

### Requirement: Plow boundary
When a boundary rectangle Bd (canonical frame) is set for the edit cell, every popped edge E SHALL be checked before processing and the overshoot recorded:

```
if E.x < Bd.xbot:                          delta = max(E.newx, Bd.xbot) - E.x   (magic-compat ON)
                                           delta = E.newx - E.x                 (magic-compat OFF; Q-LEGACY-99)
elif E.newx > Bd.xtop:                     delta = E.newx - max(E.x, Bd.xtop); skip E if E.x > Bd.xtop
elif E.ytop > Bd.ytop or E.ybot < Bd.ybot: delta = E.newx - E.x
else:                                      delta = 0
tooFar = max(tooFar, delta)
```

Skipped edges are not processed, so their effects do not propagate. When the queue is empty and `tooFar > 0`, the box plow's far side is reduced by tooFar (`bx1 -= tooFar`), or the selection distance by tooFar, and the whole plow is recomputed from the original layout; this repeats until a pass ends with `tooFar = 0` (a box plow whose width becomes 0 does nothing). The user is informed as in "plow command". The boundary is displayed as a dotted highlight in windows of its root cell. Straightening ignores the boundary.

Compatibility: exact
(Magic ref: plow/PlowMain.c:189-330, plow/PlowMain.c:1364-1420, plow/PlowMain.c:760-800, plow/PlowMain.c:960-975)

#### Scenario: Plow reduced by boundary
- **GIVEN** `width metal1 3`, `spacing metal1 metal1 3 touching_ok`, boundary (0,0)-(28,20), metal1 A `(10,0)-(13,20)` and B `(24,0)-(27,20)`, and the box (5,0)-(20,20)
- **WHEN** `plow right` is executed
- **THEN** the first pass moves A to 20..23, B's left edge to `23 + 3 = 26` and B's right edge to 29, giving tooFar = 1; the plow is redone with the box (5,0)-(19,20), yielding A (19,0)-(22,20) and B (25,0)-(28,20), and `Reduced plow size to stay within the boundary.` is printed

#### Scenario: Edge left of the boundary by mode
- **GIVEN** a boundary with `Bd.xbot = 10` and a popped edge at x = 2 with newx 5
- **WHEN** the edge is checked
- **THEN** its overshoot is 8 with `magic-compat` ON and 3 with it OFF

### Requirement: Straightening
`straighten <dir>` SHALL remove jogs inside the box area A (canonical frame for `dir`) on working planes loaded with A expanded by H, with the jog horizon forced to 0 and boundary checking disabled, using a recording propagation: impacted edges are never queued; any impacted edge other than the allowed ones makes the current attempt fail.

```
for every paint plane: processJog(edge at x = A.xtop, y A.ybot..A.ytop)
while the queue is not empty: processJog(pop the rightmost edge)
processJog(E):
   Q0 = [A.xbot, E.x] × [E.ybot, E.ytop]
   repeat: backward shadow search of Q0 with transparent {space}, calling tryJog(F) for each
           material|space edge F, restarting after every eliminated jog, until a search eliminates none
   backward shadow search of Q0 with transparent = all but space; queue each space|material edge (newx = x)
tryJog(F):  L = F.ltype
   top: trace the outline of {L} from (F.x, F.ytop) heading north (N, W, E segments);
        stop when the outside tile is not space; west → code NW, stop;
        north → point = segment top, code N (if beyond A.ytop: point.y = A.ytop, stop);
        east → point = segment end, code NE (if at/beyond A.xtop: point.x = A.xtop, stop);
               then code NEN if the next direction is north, NES if south, stop
   bottom: trace the outline of the complement from (F.x, F.ybot) heading south (S, W, E segments);
        stop when the inside tile is not space; symmetric codes with A.ybot, and with
        next direction north → NES, south → NEN
   reject unless both codes ≠ N and at least one is NEN
   reject if (top = NES and top.x <= bot.x) or (bot = NES and bot.x <= top.x)
   G = F with y from bot.y to top.y, newx = max(top.x, bot.x) if either code is NW else min(top.x, bot.x)
   reject unless G lies inside A
   apply all search rules to G; reject if any edge other than a sub-piece of G (same plane and x) moved
   w = leftward real width of {L} from G (bounded by A)
   Q = [G.x - w - 1, G.x] × [G.ybot, G.ytop], plus w above unless top = NW and w below unless bot = NW
   reject unless Q lies inside A
   allowed = edges at x = G.x - w within Q (shifted right by 1), space on the left, L on the right
   backward shadow search of Q with transparent {L}: for each space|L edge K: K.newx = G.newx - w;
       apply all search rules to K; reject if anything other than G's pieces or allowed edges moved
   success: paint L over [G.x, G.newx] × [G.ybot, G.ytop]; erase [K.x, K.newx] × K's y-range for every K
```

The changed area is then erased in the edit cell (paint planes only) and repainted from the working planes, and DRC is re-run. Labels: with `magic-compat` ON they are not moved and not re-attached; with it OFF labels touching the changed area are moved by the label rule of "Result write-back" (step 3) and then re-attached by label adjustment (see Q-LEGACY-104). Errors: `Point to a window first`, `Usage: straighten manhattan-direction` (wrong argument count or a name that is not a Manhattan direction), `There is no edit cell!`, `The box is not in a window over the edit cell.`. Automatic straightening after a plow uses the plow's written-back area and direction. The session's interrupt flag is polled before each attempt ("Plow interruption and undo"). Non-Manhattan paint in the working area is handled as in "Plowing limitations".

Compatibility: exact
(Magic ref: plow/PlowCmd.c:330-385, plow/PlowMain.c:332-436, plow/PlowJogs.c:100-618)

#### Scenario: Straighten a single jog (verify against Magic)
- **GIVEN** a metal1 wire with a 2-unit jog and free space around it
- **WHEN** `straighten left` is executed with the box over the jog
- **THEN** the jog is removed by pulling the offset segment left, provided no other material is forced to move

#### Scenario: Label on a straightened segment by mode
- **GIVEN** a metal1 label on the offset segment of a jogged wire that `straighten left` straightens
- **WHEN** the straightening completes
- **THEN** with `magic-compat` ON the label stays at its old position, and with it OFF it moves with the segment

### Requirement: Incremental loading of the working planes
Magic loads only part of the edit cell into the working planes and grows the loaded area on demand (when a rule's area plus a margin reaches the loaded boundary the loaded area grows by half its size on the touching sides, clipped to the cell's bounding box). Hefesto SHALL produce the same geometry as if the whole edit cell had been loaded, and loads the whole edit cell (its bounding box grown by H) in both `magic-compat` modes. If a golden capture shows Magic's partial loading changing a result, Hefesto emulates Magic's loading with `magic-compat` ON only (see Q-LEGACY-105).

Compatibility: informative
(Magic ref: plow/PlowYank.c:107-350, plow/PlowMain.c:2170-2200)

#### Scenario: Far material still constrains the plow
- **GIVEN** a chain of metal1 wires at minimum spacing extending far beyond the initially loaded area
- **WHEN** the first wire is plowed
- **THEN** every wire in the chain moves as if the whole cell had been loaded

### Requirement: Plowing limitations
Hefesto SHALL reproduce these documented limitations rather than silently improving them: plowing operates only on the edit cell's paint and its direct subcell uses (subcell contents are never modified); existing design-rule violations are preserved (spacing is never increased beyond the original separation); edges cannot move farther than the plow distance; labels move with the paint they are attached to (plow; straighten only with `magic-compat` OFF, see "Straightening"); only `width`, `spacing`, `edge` and `edge4way` rules constrain a plow, so other DRC rules (for example `surround`, `overhang`, `area`) may be violated by the result and are reported by the DRC re-run.

Non-Manhattan (split) paint: a plow or straighten whose working area holds non-Manhattan paint SHALL fail with `PLOW-SPLIT-001` (`plow: non-Manhattan paint in the plowed area is not supported; nothing was changed`) and change nothing, in both modes, unless the capture of LEG-PL-08 shows Magic keeping every triangle intact, in which case Magic's handling is specified here from the capture and replicated in both modes (see Q-LEGACY-50).

Compatibility: behavioral
(Magic ref: plow/PlowRules1.c:1005-1028, plow/PlowQueue.c:170-180, plow/TODO)

#### Scenario: Existing violation preserved
- **GIVEN** two metal1 boxes 1 unit apart while the rule requires 3
- **WHEN** the left box is plowed right by 4
- **THEN** the right box moves by 4 and their separation remains 1

#### Scenario: Non-Manhattan paint refused
- **GIVEN** a metal1 triangle inside the area a box plow would load, and no `Verified` line on Q-LEGACY-50 that selects replication
- **WHEN** `plow right` is executed
- **THEN** `PLOW-SPLIT-001` is reported and the cell is unchanged

### Requirement: Plow diagnostics
The wizard command `*plow techshow [file]` SHALL print the derived rule tables, to the file when one is named (created or truncated; a file that cannot be opened is reported with the system's message and nothing is written) and to standard output otherwise. The text is: an empty line, an empty line, `------------ Width Rules ------------`, then for each non-empty bin of the width table in (LHS type, RHS type) order by type number, an empty line, `<LHS long name> -- <RHS long name>:` and, for each rule of the bin in list order, the four lines `\tDISTANCE=<d>, PLANE=<plane long name>, FLAGS=` followed by ` Width`, ` PenumbraOnly`, ` Edge`, ` Edge4way`, ` EdgeBack` for each flag set (in that order), `\tLTYPES = <type list>`, `\tOKTYPES = <type list>`, `\t-------------------------------`; then the same for `Spacing Rules`. Type lists are printed as Magic's mask printer prints them. Every other `*plow` subcommand and the random plow tester are developer diagnostics and SHALL report that they are not available (see Q-LEGACY-59).

Compatibility: exact (techshow); informative (other subcommands)
(Magic ref: plow/PlowTest.c:100-130, plow/PlowTest.c:246-261, plow/PlowTech.c:983-1045, plow/PlowRandom.c, plow/PlowCmd.c:385-403)

#### Scenario: Rule tables of scmos
- **GIVEN** the scmos technology
- **WHEN** `*plow techshow rules.txt` is executed
- **THEN** `rules.txt` equals the file Magic writes for the same command

#### Scenario: Diagnostics have no compatibility obligation
- **WHEN** `*plow shadow metal1` (any subcommand other than `techshow`) is executed
- **THEN** Hefesto reports that the subcommand is not available, prints no Magic debugging output, and changes nothing

## ADDED Requirements

### Requirement: Plow input limits
Hefesto SHALL keep every plow computation inside the usable coordinate range, in both `magic-compat` modes: a jog horizon above `2^30 - 4` is stored as infinity (and printed as `Jog horizon set to infinity.`); a box plow, selection plow or straighten whose loaded area (the area to load grown by H, plus the distance for a selection plow) or whose plowed result would leave `[-(2^30 - 4), 2^30 - 4]` on either axis SHALL fail with `PLOW-LIMIT-001` (`plow: the plowed area would leave the usable coordinate range`) before anything changes. Negative horizons are kept and act as 0. Every working-plane and queue allocation is bounded by the loaded area, so a plow never allocates more than its loaded tiles and edges require.

Compatibility: native
(Hefesto decision: docs/decisions/open-questions/LEGACY.md#Q-LEGACY-56)

#### Scenario: Huge horizon clamped
- **WHEN** `plow horizon 2000000000` is executed
- **THEN** `Jog horizon set to infinity.` is printed and a later plow computes no sum outside the integer range

#### Scenario: Selection distance beyond the plane
- **GIVEN** a selected wire at x 0
- **WHEN** `plow selection right 1073741823` is executed
- **THEN** `PLOW-LIMIT-001` is reported and the cell is unchanged

### Requirement: Locked cell uses in plowing
With `magic-compat` ON plowing SHALL move locked subcell uses like any other use. With it OFF, when the result of a box plow or selection plow would move a locked use of the edit cell, the command SHALL fail with `PLOW-LOCK-001` (`plow: the plow would move locked cell use <use id>; nothing was changed`), naming the first such use in use-id order, and change nothing (see Q-LEGACY-57).

Compatibility: behavioral
(Magic ref: database/database.h.in:496-499, plow/PlowMain.c:558-600)

#### Scenario: Locked use moved with magic-compat ON
- **GIVEN** `magic-compat` ON and a locked use whose bounding box the box overlaps
- **WHEN** `plow right` is executed
- **THEN** the use moves as an unlocked use would

#### Scenario: Locked use refused with magic-compat OFF
- **GIVEN** `magic-compat` OFF and the same layout
- **WHEN** `plow right` is executed
- **THEN** `PLOW-LOCK-001` names the use and the cell is unchanged

### Requirement: Plow interruption and undo
A plow (with its straightening pass) and a `straighten` SHALL each be one undo step. The session's interrupt flag SHALL be polled before each popped edge of a plow and before each jog attempt of a straightening; an interrupted plow or `straighten` changes nothing, an interrupt during the straightening pass after a plow keeps the plow and drops the pass, and the command ends with `[Interrupted]` (capability `ui-command-dispatch`). The same holds in both `magic-compat` modes (see Q-LEGACY-58).

Compatibility: behavioral
(Magic ref: plow/PlowMain.c:567-568, plow/PlowMain.c:628, plow/PlowMain.c:769, plow/PlowMain.c:941)

#### Scenario: Undo restores the layout
- **GIVEN** a plow that moved paint, a cell use and a label, followed by its straightening pass
- **WHEN** `undo` is executed once
- **THEN** the cell's paint, uses and labels equal those before the plow

#### Scenario: Interrupted plow changes nothing
- **WHEN** the interrupt is raised while a plow is propagating edges
- **THEN** the cell is unchanged and `[Interrupted]` is printed

### Requirement: Technologies without plowing types
Plowing SHALL use a technology's `plowing` section as it is, even when it marks no type fixed, covered or drag (only contacts are then fixed). With `magic-compat` OFF, the first plow or `straighten` of a session in such a technology SHALL print the note `PLOW-TECH-002` (`plow: this technology's plowing section marks no type fixed, covered or drag; devices may be stretched`) once; with it ON nothing is printed (see Q-LEGACY-62).

Compatibility: behavioral
(Magic ref: plow/PlowTech.c:769-895)

#### Scenario: Note on a PDK with an empty plowing section
- **GIVEN** `magic-compat` OFF and sky130A, whose `plowing` section is empty
- **WHEN** two plows are executed in one session
- **THEN** the note is printed before the first plow only, and both plows run
