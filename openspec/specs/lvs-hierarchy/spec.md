# LVS Hierarchical Comparison

## Purpose
Defines hierarchical LVS:
- building the bottom-up compare queue of matching cell pairs
- the per-pair comparison flow of the `lvs` command
- flattening unmatched or mismatched subcircuits
- pre-match flattening heuristics
- global-net conversion
- duplicate and shorted pins
- black boxes and placeholders
- pin matching between matched cells, with proxy pins and instance pin reordering
- deciding the final result

**Compatibility adaptation.** This capability is about netgen, not Magic. The classes in `docs/spec-conventions.md` apply relative to **netgen** (`RTimothyEdwards/netgen` @ `93dcda14d36349d0b0ca63168d3cbbab20fe2ece`, version 1.5.327):
- `exact`: identical queue, flattening decisions, pin correspondence and final result
- `behavioral`: same outcome
- `informative`: netgen detail
- `native`: cites `(Hefesto decision: docs/decisions/product.md#P-5)`

Traces use `(netgen ref: path/file.c:line)`. They are for traceability only (capability `hefesto-licensing`).

Other capabilities own related parts:
- per-pair graph matching: `lvs-comparison-algorithm`
- report text: `lvs-reports`

## Requirements

### Requirement: Compare queue construction
`compare hierarchical <cellA> <cellB>` SHALL discard any existing queue and build a new one as follows:
1. **Depth.** Let D be the greatest depth of subcircuit or module instances below either top cell. Recursive self-instances SHALL be ignored.
2. **Levels.** For each level L from D down to 1, visit every cell at depth L below circuit 1's top, then every cell at depth L below circuit 2's top, in instance order.
3. **Partner lookup.** For each visited cell c that is not yet matched, find its partner in the other netlist:
   a. A correspondence recorded by `equate classes` takes precedence.
   b. Otherwise the cell in the other netlist with the same class identity is used. This is skipped if that cell is already the `equate classes` partner of a different cell.

   A duplicate cell (`name[[k]]`) SHALL be looked up by its name without the suffix.
4. **Queueing.** If a partner exists, append the pair (circuit 1 cell first) to the queue and mark both cells matched. Otherwise leave c unmatched; it will be flattened.
5. **Top pair.** Append the top pair last and mark it matched.

`compare hierarchical` with no cell arguments SHALL pop the next pair, or return an empty result when the queue is empty. Both forms SHALL return `{cellA cellB}` for the pair to compare now.
Compatibility: exact
(netgen ref: base/netcmp.c:3614-3733, base/netcmp.c:3762-3872, tcltk/tclnetgen.c:2117-2200)

#### Scenario: Bottom-up order
- **GIVEN** `top` instances `mid`, and `mid` instances `inv`, in both netlists
- **WHEN** the queue is built
- **THEN** it SHALL be `(inv, inv)`, `(mid, mid)`, `(top, top)`

#### Scenario: Unpaired cell
- **GIVEN** layout `top` instances `filler_x`, which does not exist in the schematic
- **WHEN** the queue is built
- **THEN** no pair for `filler_x` SHALL be queued, and it SHALL be flattened when `top` is compared

### Requirement: Preparing a cell pair
Before comparing a popped pair, the engine SHALL do the following, in order:
1. Remove duplicate ports (Requirement "Duplicate and shorted pins").
2. In hierarchical mode, convert globals to ports in both cells (capability `lvs-setup-file`, Requirement "global and convert commands").
3. Check for black boxes.
   - If one cell has contents and the other is an empty placeholder, print `Circuit 2 cell <c> is a black box; will not flatten Circuit 1` (or the mirror) and skip steps 4–5. With `netgen-compat` ON the line SHALL NOT be printed when one cell of the pair was matched by an earlier `lvs` on the console's kept databases and the other was read by this run (NG-HIER-06's second run; R15-LVS-3).
   - If both are empty placeholders, print `Circuit 1 cell <a> and Circuit 2 cell <b> are black boxes.` and skip steps 4–5.
4. Flatten into each cell every direct subcircuit instance whose class is not matched. Each flattened class SHALL print `Flattening unmatched subcell <c> in circuit <parent> (<f>)(<n> instance[s])`.
5. Repeat pre-matching (Requirement "Pre-match flattening") while it changes anything. Before each repeat, print `Making another compare attempt.` (log) and `Flattened mismatched instances and attempting compare again.` (console), then flatten unmatched subcells again.
6. Run device reduction (capability `lvs-device-reduction`) and build the graph (capability `lvs-comparison-algorithm`).
7. Apply declared permutations.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:2212-2287, base/netcmp.c:3573-3612)

#### Scenario: Flatten unmatched child
- **GIVEN** layout `top` has 3 instances of `filler_x` with no partner class
- **WHEN** `top` is prepared
- **THEN** the log SHALL contain `Flattening unmatched subcell filler_x in circuit top (0)(3 instances)`

### Requirement: Pre-match flattening
For a pair (c1, c2), the engine SHALL count the instances of each class in c1 and in c2. Classes are paired by class identity; duplicates count under their base name. It SHALL then apply these heuristics:
1. **Both subcircuits.** For a class pair, both subcircuits, whose counts differ: flatten both if the counts of the class's own children then move toward agreement in every child class that already exists in both circuits.
2. **Subcircuit only in circuit 2**, or circuit 2's count larger: flatten it in c2 if that improves child-count agreement (the summed disagreement over the class and those of its child classes that exist in both circuits decreases; R15-LVS-6, NG-SET-10).
3. The mirror of case 2 for circuit 1.
4. Remove zero-valued devices (capability `lvs-device-reduction`).

Each flattening SHALL print `Flattening instances of <c> in cell <p> (<f>) makes a better match`. Placeholder (black-box) cells SHALL never be flattened.

A condition over the children of a class holds when the class has no children: a class pair of empty subcircuits (a `.SUBCKT` definition with no devices and no instances, which is not a placeholder) whose instance counts differ SHALL be flattened in both circuits under heuristic 1, circuit 1 first (NG-PROP-10, NG-SET-08).

The exact acceptance test is a heuristic. Hefesto SHALL make the same flatten decisions for every golden case (see Q-LVS-11).
Compatibility: behavioral
(netgen ref: base/flatten.c:1560-1960, base/flatten.c:2230-2404)

#### Scenario: Extra hierarchy level in layout
- **GIVEN** layout `top` has 2 instances of `pair`, each holding 2 `inv`, and schematic `top` has 4 `inv` directly
- **WHEN** `top` is pre-matched
- **THEN** `pair` SHALL be flattened in the layout and the `inv` counts SHALL then agree (4 = 4)

#### Scenario: Empty subcircuits with different counts
- **GIVEN** circuit 1 `top` with two instances of the empty subcircuit `r1` (ports `p n`, no devices) and circuit 2 `top` with one, and the pair `(r1, r1)` already compared
- **WHEN** `top` is prepared
- **THEN** the log SHALL contain `Flattening instances of r1 in cell top (0) makes a better match`, `Flattening instances of r1 in cell top (1) makes a better match` and `Making another compare attempt.`, the console SHALL show `Flattened mismatched instances and attempting compare again.`, and the new attempt SHALL log an empty line, `Cell top (0) disconnected node: a`, `Cell top (0) disconnected node: b`, `Cell top (1) disconnected node: a`, `Cell top (1) disconnected node: b` and the pin table with the rows `a` | `a` and `b` | `b` followed by `Cell pin lists are equivalent.` (NG-PROP-10)

### Requirement: Flattening semantics
Flattening an instance i of subcircuit s into parent p SHALL:
1. Replace i with copies of s's contents.
2. Name each copied instance `<i>/<name>` and each internal net `<i>/<net>`. `<i>` is the instance name; a leading `/` added by the SPICE reader is part of it.
3. Connect s's port nets to the parent nets on i's pins.
4. Evaluate s's property defaults and expressions: with `netgen-compat` OFF with i's parameters, then s's defaults; with `netgen-compat` ON with s's own defaults only, ignoring i's parameters (NG-HIER-13; R6-22). This holds for the `lvs` flow and for the setup `flatten` command alike (NG-HIER-18: after the setup line `flatten class`, a device `v='w*2'` called with `w=3` and default `w=1` compares as `v circuit1: 2` with `netgen-compat` ON).
5. Copy s's global nets into p. A net of s that is no port, no global net and that no pin of s's instances uses SHALL NOT be copied (R15-LVS-5, NG-SET-09).

Flattening SHALL never apply to:
- the cell itself
- cells marked by `flatten prohibit`
- cells listed with `-noflatten`
- placeholder cells

(See Requirement "Black boxes and flattening prohibitions".)
Compatibility: exact
(netgen ref: base/flatten.c:253-722, base/flatten.c:723-920)

#### Scenario: Flattened net names
- **GIVEN** instance `/x1` of `inv` with internal net `n1`
- **WHEN** it is flattened into `top`
- **THEN** `top` SHALL contain a net named `/x1/n1`

#### Scenario: Copied expressions per mode
- **GIVEN** subcircuit `res` with default `w=1` holding `R1 a b 'w*2'`, instanced in `top` as `X1 a b res w=5`
- **WHEN** `X1` is flattened, by `lvs` or by the setup command `flatten {top 0}`
- **THEN** the copied resistor's value SHALL be `2` with `netgen-compat` ON and `10` with `netgen-compat` OFF (R6-22)

### Requirement: Duplicate and shorted pins
Before comparison, and before any pin matching, the engine SHALL examine every pair of ports of a cell that share a net:
- **Equal names (duplicate pin).** All but the first SHALL be removed from the cell and from every instance, and the corresponding parent nets merged. The engine SHALL print `Duplicate pin <p> in cell <c> (<f>)` (console).
- **Different names (shorted pins).** Both ports SHALL stay, SHALL be declared permutable, and `Pins <a> and <b> are shorted in cell <c> (<f>)` SHALL be printed (console), `<a>` being the later of the two ports in the cell's port order and `<b>` the earlier (NG-HIER-07: ports `A Y1 Y2` give `Pins Y2 and Y1`; NG-HIER-17: ports `A Y2 Y1` give `Pins Y1 and Y2`).

Ports that lost all connections through flattening SHALL be removed from the cell and all instances when pin matching marks them (cleanup).
Compatibility: exact
(netgen ref: base/flatten.c:1180-1320, base/flatten.c:1320-1560)

#### Scenario: Shorted outputs
- **GIVEN** cell `buf2` has ports `Y1` and `Y2` on the same net
- **WHEN** it is prepared
- **THEN** `Y1` and `Y2` SHALL be permutable, and neither SHALL be removed

#### Scenario: Ports shorted by a zero-valued removal
- **GIVEN** circuit 1 cell `buf` with ports `A Y1 Y2`, whose zero-valued `R2` between `Y1` and `Y2` is removed during pre-matching
- **WHEN** the next compare attempt prepares `buf`
- **THEN** the console SHALL show `Pins Y2 and Y1 are shorted in cell buf (0)`, both ports SHALL stay, and the parent's net report SHALL show them as one permutable group, `  buf/(Y1|Y2) = 2` (NG-HIER-07)

### Requirement: lvs per-pair flow
For each pair popped from the queue, the `lvs` command SHALL run `run converge` and then act on the result as stated below, with its log output in the order of the items below. The top pair is the last pair; when it is popped, the queue is empty.

**Outcome.**
- If `verify equivalent` is false, the pair is *not equivalent*.
- Otherwise the command SHALL run `run resolve`, and the pair's outcome u is the result of `verify unique` after it:
  - **u = 0** (symmetries remain): log `   Networks match locally but not globally.`, `   Probably connections are swapped.` and `   Check the end of logfile <log> for implicated nodes.`, then run `verify nodes`.
  - **u = −3 or u = −4**: record the pair in the property-error list.

**Mismatched pair.** A pair is mismatched when it is not equivalent, or when u is 0, −2 or −4. A mismatched pair that is not the top pair SHALL be handled as follows:
- If neither cell is in the no-flatten list, the pair is to be flattened (item "Flattening").
- Otherwise log `  Continuing with black-boxed subcircuits <a> <b>`, add `<a>(<f1>)` and `<b>(<f2>)` to the failed-subcell list, and prohibit flattening of both cells. The pair is then *black-boxed*.

**Pin matching.** Pin matching (Requirement "Pin matching") SHALL run for the top pair, for every equivalent pair whose u is not 0, and for every black-boxed pair. It SHALL be forced when u = −1 (black box) and for a black-boxed pair, and not forced otherwise. If its result is ≥ 0, the command SHALL run `equate classes` on the pair. Then:
- A result of 0 on the top pair SHALL count as a top-level pin mismatch (Requirement "Final result").
- Any other result ≥ 0 SHALL cancel the flattening of the pair.

**Flattening.** A pair that is still to be flattened SHALL log `  Flattening non-matched subcircuits <a> <b>` and flatten all instances of `<a>` in netlist 1 and of `<b>` in netlist 2 (`flatten class`).

The command SHALL then pop the next pair, and stop when the queue is empty.

After the last pair, the final result SHALL be determined by Requirement "Final result".
Compatibility: exact
(netgen ref: tcltk/netgen.tcl.in:552-703)

#### Scenario: Mismatched subcell flattened
- **GIVEN** cell `nand2` differs between the netlists, and `top` instances it
- **WHEN** `lvs` processes `(nand2, nand2)`
- **THEN** the log SHALL contain `  Flattening non-matched subcircuits nand2 nand2`, and `top` SHALL then be compared with `nand2` flattened in both

#### Scenario: No-flatten list
- **GIVEN** `-noflatten={nand2}` and the same mismatch
- **WHEN** `lvs` runs
- **THEN** the log SHALL contain `  Continuing with black-boxed subcircuits nand2 nand2`, and the final result SHALL report `Subcell(s) failed matching.`

#### Scenario: Mismatched top pair
- **GIVEN** circuit 1 `top` connects both inputs `A` and `B` of its instance of `sub` to net `a`, and circuit 2 `top` connects them to its ports `a` and `b`, with `sub` matching
- **WHEN** `lvs` processes the top pair
- **THEN** the log SHALL contain, in order, the summary with `Number of nets: 2 **Mismatch**` | `Number of nets: 3 **Mismatch**`, the net report, `Netlists do not match.`, `Port matching may fail to disambiguate symmetries.`, the pin table with the rows `a` | `a`, `y` | `y` and `(no pin, node is a)` | `b`, `Cell pin lists for top and top altered to match.`, `Device classes top and top are equivalent.`, an empty line and `Final result: Top level cell failed pin matching.` (NG-PIN-05)

### Requirement: Pin matching
`equate [-list] [-force] pins [<cellA> <cellB>]` SHALL match the ports of two compared cells. It then reorders circuit 2's ports, and the pins of every circuit-2 instance, to circuit 1's port order.

**No ports.** If neither cell has ports, the result SHALL be 2 and the engine SHALL print `Cells have no pins;  pin matching not needed.`

**Matching rules.** Otherwise the engine SHALL print the pin table (capability `lvs-reports`) and apply these rules in order:
1. **By net class.** For each port net of circuit 1 that sits in a matched net class, its circuit-2 partner net SHALL be found. A circuit-2 port on that net with the same name, or else the first port on that net, SHALL be paired. If no port on it has the same name, the row SHALL show `<name2> **Mismatch**` and the result becomes 0. A circuit-1 port whose partner net has no port SHALL show `(no pin, node is <net2>)` and the result becomes 0. In a pair that is not equivalent, the classes that the net mismatch report lists SHALL also give partners, in both `netgen-compat` modes: the k-th circuit-1 net of such a class (in vertex order) SHALL take the k-th circuit-2 net of the class as its partner net, and a circuit-2 net past the circuit-1 nets of its class SHALL name the class's first circuit-1 net in rule 3's `(no pin, node is <net>)` row (NG-PIN-02, NG-PIN-05; R13-LVS-3).
2. **By name, for still-unpaired circuit-1 ports.** The comparison SHALL:
   - ignore a trailing `!`
   - ignore a leading `\`
   - treat a `proxy` prefix as matching a disconnected pin
   - for placeholders, treat a size-1 array `a[0]` as equal to `a`

   Ports with equal names SHALL be paired when any of these holds:
   - both are disconnected
   - both cells are placeholders
   - no partition exists (forced mode)
   - both nets connect only to ports (shorted ports), with the correspondence kept consistent
   - they are members of permutable pairs whose partners sit on the same nets
3. **Unpaired circuit-2 ports.**
   - A port with real connections SHALL be appended to the order. A proxy port `proxy<name>` SHALL be added to circuit 1 and to every instance of it, `<name>` being the circuit-2 port's name. The result becomes 0.
   - A port that reaches no device pin and was not emptied by flattening SHALL show the row `(no matching pin)` | `<name>`; on a pair that is not the top pair the result stays 1 (NG-PIN-03), and with `netgen-compat` ON also on a top pair whose two cells hold no instance (NG-PIN-04; R15-LVS-4).
   - A port whose net became empty after flattening SHALL be marked for removal. On the top pair this also makes the result 0.
4. **Unpaired circuit-1 ports.**
   - A still-connected port SHALL get a proxy port in circuit 2, named `proxy` followed by the circuit-1 port's name. Where netgen has no port name to use there, it appends a random number instead; Hefesto SHALL draw that number from the seeded generator of Q-LVS-4 and write it in decimal, in both `netgen-compat` modes.
   - A disconnected port SHALL be removed, its row shown as `<name>` versus `(no matching pin)`. With `netgen-compat` ON, when this removes every port of the cell, its instances, left without pins, SHALL be removed from their parents (NG-SET-09; R15-LVS-5).

With `netgen-compat` ON a circuit-2 pin paired by rule 2 with its trailing `!` ignored SHALL be shown in its row without the `!` (NG-PIN-04: `VDD` | `VDD` for `VDD!`; R15-LVS-4).

**Port connection errors.** When every port matched (result 1), (see Q-LVS-23 and Q-LVS-24) any net class whose port counts differ SHALL print `Port connection errors found:` and then, for each net in that class, `    <net> (<f>)` or `    <net> (<f>) (no port)`.

**Results and messages.**

| Result | Message |
|---|---|
| 1 | `Cell pin lists are equivalent.` |
| 0 | `Cell pin lists for <a> and <b> altered to match.` |

netgen also defines the results −1 and −2 (`Cell pin lists for <a> and <b> do not match.` and `Attempt to match empty cell to non-empty cell.`), but never returns them (see Q-LVS-17).

**Forced mode.** `-force` SHALL match pins by name alone, ignoring the partition. `lvs` uses it for black boxes and for cells it continues past.

**Unpaired circuit-2 pins of cells without devices.** On every matching path (forced or not, with or without a partition), with `netgen-compat` ON each circuit-2 pin that pairs with no circuit-1 pin SHALL be listed twice as `(no matching pin)` | `<pin>` when each of the two cells is a placeholder or holds no instance (no device and no unflattened subcircuit call; a cell whose only instances are subcircuit calls lists its pins once, row R9-CORE-2, proposed), as netgen 1.5.327 lists it: a forced placeholder pair (NG-PIN-10: `C` twice; R8-4) and two defined cells without devices matched by name without a partition (NG-SET-09: `x` and `y` twice each; R8-13, approved 2026-12-02). With `netgen-compat` OFF each is listed once. An unpaired circuit-1 pin is listed once in both modes (NG-PIN-10: `B` | `(no matching pin)`); a cell that holds a device lists its unpaired pins once in both modes (NG-PIN-03).

**Empty pin table (R13-LVS-4).** With `netgen-compat` ON, for a pair that is not equivalent whose circuit 1 has more nets than circuit 2 (the subcircuit summary's `Number of nets`), the pin table SHALL be printed with its title and header only (no rows and no closing divider), the result SHALL be 1 (`Cell pin lists are equivalent.`) and no port SHALL change (NG-REP-04, NG-REP-07, NG-RED-03). With it OFF the rules above apply.

**Placeholders.** When no partition exists and black-boxing is off, if either cell is a placeholder, both SHALL be marked placeholders and `Warning: Equate pins:  cell <c> is a placeholder, treated as a black box.` SHALL be printed to the log once for each of the two cells that is a placeholder (its flag set before this marking), circuit 1's cell first, each line naming its own cell, also when the two cells have the same name (NG-PDK-01 prints the line twice for each pair of black boxes), in both `netgen-compat` modes (R6-19). A pair that `lvs` black-boxes (it continues past it) is marked placeholders first, so it writes two lines.

**Proxy nets.** The new parent net of a proxy pin (`lvs-reports` "Pin table") SHALL be named `dummy_<n>`, n being the instance's pin count with the new pin, that is the proxy pin's position (NG-PIN-08 and NG-PIN-09: `dummy_3` on a third pin; NG-PIN-10: `dummy_4` on a fourth; R14-LVS-3); when the parent already has a net of that name, n SHALL be the next number that names no net, in both `netgen-compat` modes (R6-23).
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:3115-3205, base/netcmp.c:7344-7480, base/netcmp.c:7483-7620, base/netcmp.c:7636-8525)

#### Scenario: Reordered ports
- **GIVEN** layout `inv` ports `Y A VDD VSS` and schematic `inv` ports `A Y VSS VDD`, matching uniquely
- **WHEN** pins are matched
- **THEN** the result SHALL be 1, and every schematic instance of `inv` SHALL have its pins reordered to `Y A VDD VSS`

#### Scenario: Missing pin at top
- **GIVEN** the schematic top has port `EN` that the layout top lacks, and EN is connected in the schematic
- **WHEN** pins are matched on the top pair
- **THEN** the table SHALL show `(no matching pin)` against `EN`, the result SHALL be 0, and the final result SHALL be `Top level cell failed pin matching.`

#### Scenario: Unconnected extra pin of a subcell
- **GIVEN** circuit 1 `sub` with ports `A Y`, circuit 2 `sub` with ports `A Y B`, where `B` reaches no device pin, and the same resistor between `A` and `Y` in both
- **WHEN** `lvs` compares `(sub, sub)`
- **THEN** the log SHALL contain `Netlists match uniquely with port errors.`, the pin table rows `A` | `A`, `Y` | `Y` and `(no matching pin)` | `B`, and `Cell pin lists are equivalent.` (NG-PIN-03)

#### Scenario: Placeholder warning for each cell
- **GIVEN** both circuits call the undefined subcircuit `sky130_fd_pr__nfet_01v8`, so both hold a placeholder of that name
- **WHEN** `lvs` reaches that pair
- **THEN** the log SHALL contain `Circuit 1 cell sky130_fd_pr__nfet_01v8 and Circuit 2 cell sky130_fd_pr__nfet_01v8 are black boxes.` followed by the line `Warning: Equate pins:  cell sky130_fd_pr__nfet_01v8 is a placeholder, treated as a black box.` twice (NG-PDK-01)

#### Scenario: Placeholder warning only for the placeholder cell
- **GIVEN** pin matching without a partition, black-boxing off, circuit 1's cell `bb` with contents and circuit 2's cell `bb_ph` a placeholder
- **WHEN** the pins are matched, in either `netgen-compat` mode
- **THEN** the log SHALL contain `Warning: Equate pins:  cell bb_ph is a placeholder, treated as a black box.` once and no such line for `bb`, and both cells SHALL be marked placeholders (R6-19)

#### Scenario: Proxy net name already taken
- **GIVEN** circuit 1's `top` with a net `dummy_3`, whose instance of a two-port `sub` gets a proxy pin (its third pin)
- **WHEN** pin matching adds the proxy pin's parent net
- **THEN** the new net SHALL be `dummy_4` and the pin table SHALL show `(no pin, node is dummy_4)` (R6-23, R14-LVS-3)

#### Scenario: Unpaired circuit-2 pin of a placeholder pair, netgen-compat ON
- **GIVEN** placeholder cells `sub` with ports `A B Y` in circuit 1 and `Y C A` in circuit 2, matched by name
- **WHEN** the pins are matched with `netgen-compat` ON
- **THEN** the pin table SHALL hold the row `(no matching pin)` | `C` twice and the row `B` | `(no matching pin)` once (NG-PIN-10, R8-4)

#### Scenario: Unpaired circuit-2 pin of a placeholder pair, netgen-compat OFF
- **GIVEN** the same placeholder cells
- **WHEN** the pins are matched with `netgen-compat` OFF
- **THEN** the pin table SHALL hold the row `(no matching pin)` | `C` once and the row `B` | `(no matching pin)` once (R8-4)

#### Scenario: Unpaired pins of empty cells matched without a partition
- **GIVEN** circuit 1's defined cell `blk` with ports `p q` and no devices, circuit 2's defined cell `blk2` with ports `x y` and no devices, neither a placeholder, matched by name without `-force` and without a partition (NG-SET-09)
- **WHEN** the pins are matched
- **THEN** with `netgen-compat` ON the pin table SHALL list `(no matching pin)` | `x` twice and `(no matching pin)` | `y` twice, and `p` | `(no matching pin)` and `q` | `(no matching pin)` once each; with `netgen-compat` OFF each row SHALL be listed once (R8-13)

### Requirement: Black boxes and flattening prohibitions
A cell SHALL be treated as a black box when any of these holds:
- its class is module
- it was created as a placeholder for an undefined subcircuit
- `model blackbox on` (or `lvs … -blackbox`) is in effect and the subcircuit is empty

Black boxes SHALL be compared only by their pins, matched by name with `-force`.

`flatten prohibit` and the `lvs` option `-noflatten=<list|file>` SHALL keep a cell from ever being flattened. A file argument is read line by line, and lines whose first element is `#` are ignored. Names are matched as anchored regular expressions against each netlist's cell list. When a prohibited pair fails to match, it SHALL be recorded as a failed subcell instead of being flattened.

**`-noflatten` syntax.** The value after `-noflatten=` SHALL name a file when a file of that name exists, and SHALL otherwise be a list, read after removing enclosing double quotes or braces. A file SHALL be read line by line, each line split as a Tcl list; a line whose first word is exactly `#` SHALL be skipped, and a `#` anywhere else is part of a name (`#note` is a name). The names of a file SHALL be added to the list built so far; a list value SHALL replace it, so the order of repeated options matters. Each name SHALL be matched as the regular expression `^<name>$`, case-sensitive and with its special characters taken as regular-expression syntax, against each netlist's cell list separately. Which cells an entry prohibits depends on the mode (R6-8, read with R6-21):
- With `netgen-compat` ON, an entry that names no cell exactly and matches cells only as a pattern SHALL end the run with `LVS-HIER-007` and the text `No such cell or bad file number!` (NG-HIER-10). Otherwise, in each netlist only the first matching cell in the netlist's cell read order (Q-LVS-2; netgen uses its hash order, which Hefesto does not copy) SHALL be prohibited. When a mismatched pair is checked against the list (Requirement "lvs per-pair flow"), its cell names SHALL be compared with the entries as plain strings, so an entry can prohibit flattening up front and still not match at that check.
- With `netgen-compat` OFF, every cell that the anchored pattern matches SHALL be prohibited, in each netlist, and the per-pair check SHALL use the same anchored pattern match (NG-HIER-12 confirms the anchoring).
Compatibility: exact
(netgen ref: tcltk/netgen.tcl.in:376-418, tcltk/netgen.tcl.in:480-490, tcltk/tclnetgen.c:1060-1070)

#### Scenario: Analog macro black box
- **GIVEN** both netlists contain an empty subcircuit `adc` and `-blackbox` is given
- **WHEN** `lvs` runs
- **THEN** `adc` SHALL be compared only by pin names, and its contents SHALL never be compared

#### Scenario: Comment lines of a no-flatten file
- **GIVEN** a file `keep.txt` with the lines `# cells to keep`, `nand2 nor2` and `#note`
- **WHEN** `lvs … -noflatten=keep.txt` reads it
- **THEN** the list SHALL be `nand2`, `nor2` and `#note`, and the first line SHALL add nothing

#### Scenario: A pattern entry per mode
- **GIVEN** both netlists define `sram_a` and then `sram_b` and no cell named `sram.*`, and `lvs … -noflatten=sram.*`
- **WHEN** `lvs` runs
- **THEN** with `netgen-compat` ON the run SHALL end with `LVS-HIER-007` `No such cell or bad file number!` (R6-21); with `netgen-compat` OFF both `sram_a` and `sram_b` SHALL be prohibited from flattening in both netlists, and a mismatched pair `sram_b` SHALL be recorded as a failed subcell (R6-8)

#### Scenario: First match in read order with netgen-compat ON
- **GIVEN** a netlist that defines `axb` and then `a.b`, and `lvs … -noflatten=a.b`
- **WHEN** `lvs` runs with `netgen-compat` ON
- **THEN** only `axb`, the first cell in read order that `^a.b$` matches, SHALL be prohibited, and a mismatched pair `a.b` SHALL match the entry at the per-pair check, compared as a plain string (R6-8)

### Requirement: Final result
After the queue is exhausted, the `lvs` command SHALL log `\nFinal result: ` and then:
- If a top-level pin mismatch or a failed subcell occurred: `Subcell(s) failed matching.` (if any subcell failed), then `Top level cell failed pin matching.` (if the top pair's pin result was 0).
- Otherwise the output of `verify only` on the top pair (capability `lvs-comparison-algorithm`).

When the top pair holds no devices in either circuit, `verify only` finds no partition, and the line SHALL be `Verify:  cell <c> has no elements and/or nodes.  Not checked.` with no `.` line after it, where `<c>` is the file name of circuit 2's netlist as given to `lvs` (NG-PROP-10: `input/b.spice`; NG-SET-08: `input/schem.spice`), also when the files are given in the other order (NG-HIER-14: `input/a.spice`) and when another netlist was read before `lvs` (NG-HIER-15: `input/b.spice`, not the file read first).

Then:
- If any pairs had property errors: `\nThe following cells had property errors:\n ` followed by their circuit-1 names joined by `\n `, then `\n`.
- If any subcells failed: `\nThe following subcells failed to match:\n ` followed by the `<name>(<f>)` entries joined the same way.

The console SHALL receive `LVS Done.`
Compatibility: exact
(netgen ref: tcltk/netgen.tcl.in:704-725)

#### Scenario: Clean result
- **GIVEN** every pair matches uniquely and has no property errors
- **WHEN** `lvs` finishes
- **THEN** the log SHALL end with `Final result: Circuits match uniquely.`, a line `.`, and nothing else

#### Scenario: Top pair without devices
- **GIVEN** `lvs {input/a.spice top} {input/b.spice top} …` where pre-matching flattens every instance of `top` away in both circuits
- **WHEN** `lvs` finishes
- **THEN** the log SHALL end with `Final result: Verify:  cell input/b.spice has no elements and/or nodes.  Not checked.` (NG-PROP-10)

### Requirement: Hierarchy depth limit
Building the compare queue and flattening SHALL traverse the hierarchy without recursion, using an explicit stack. A hierarchy deeper than 256 levels SHALL stop the run with a diagnostic that names the deepest cell, and the run SHALL be classified as an input error. This SHALL hold in both `netgen-compat` modes. The limit SHALL be a setting that can be lowered, and SHALL NOT be raised above 512.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5, docs/decisions/cross-cutting.md#X-2) (See Q-LVS-36.)

#### Scenario: Recursive subcircuit
- **GIVEN** a netlist in which subcircuit `a` instantiates `b` and `b` instantiates `a`
- **WHEN** it is compared
- **THEN** the run SHALL stop with the hierarchy-depth diagnostic, and the process SHALL keep running

#### Scenario: Flattening stops at the device limit
- **GIVEN** a netlist of 30 subcircuits, each holding two instances of the next, compared against a flat circuit
- **WHEN** flattening during the run would leave more than 50 million device instances in one cell (the device limit of `lvs-netlist-input` "Input limits", Q-LVS-36, lowerable only)
- **THEN** nothing more SHALL be flattened, the run SHALL stop with `LVS-HIER-006` and be classified as an input error, in both `netgen-compat` modes, and a cancel request SHALL be seen at the next flattening round
