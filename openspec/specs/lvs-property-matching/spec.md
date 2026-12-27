# LVS Property Matching

## Purpose
Defines how the properties of matched devices are compared:
- which properties are compared (properties of interest)
- value types and promotion between them
- tolerance rules for each type
- the implicit multiplier `M` and series count `S`
- pin-associated properties on permutable pins
- reconciling series/parallel networks of property records
- the property error report and how it affects the final result

**Compatibility adaptation.** This capability is about netgen, not Magic. The classes in `docs/spec-conventions.md` apply relative to **netgen** (`RTimothyEdwards/netgen` @ `93dcda14d36349d0b0ca63168d3cbbab20fe2ece`, version 1.5.327):
- `exact`: identical pass/fail decision for every compared property and identical report text
- `behavioral`: same pass/fail semantics
- `informative`: netgen detail
- `native`: cites `(Hefesto decision: docs/decisions/product.md#P-5)`

Traces use `(netgen ref: path/file.c:line)`. They are for traceability only (capability `hefesto-licensing`).

Other capabilities own related parts:
- how properties are declared: `lvs-setup-file`
- how property records are created by merging: `lvs-device-reduction`

## Requirements

### Requirement: Properties of interest
Only properties whose key is in the device class's property-definition table (its "properties of interest") SHALL be compared. Instance properties with other keys SHALL be ignored.

`M` and `S` SHALL always be compared, even when absent from the table, as integers with tolerance 0. A missing `M` or `S` SHALL count as 1.

Key equality SHALL follow the session's name-matching rule (capability `lvs-netlist-input`).
Compatibility: exact
(netgen ref: base/netcmp.c:5514-5650)

#### Scenario: Unlisted property ignored
- **GIVEN** nfet has properties of interest W and L, and the instances also carry `ad=1p` and `ad=2p`
- **WHEN** the devices are compared
- **THEN** no property error SHALL be reported for `ad`

### Requirement: Value types and promotion
Instance values SHALL start as strings. Each value SHALL be promoted toward the type of its definition, using these rules:

| From | To | Rule |
|---|---|---|
| string | integer | When the string is a number (capability `lvs-netlist-input`, Requirement "SI value parsing") whose value is integral |
| string | double or value | When the string is a number |
| double | integer | When the value is integral |
| integer | double | Always |
| integer or double | string | Printed with `%d` or `%g` |
| expression | any | First reduced to a number if possible |

A value that cannot be promoted SHALL keep its type.

A definition with string type and no default SHALL take the type and value of the first instance value compared against it.

**Target type.** When the two sides' definitions differ, both values SHALL be promoted to a single target type, chosen in this order of preference:
1. double from circuit 1
2. double from circuit 2
3. integer from circuit 1
4. integer from circuit 2
5. string from circuit 1
6. string from circuit 2
7. otherwise circuit 1's definition

If the promoted types still differ, the property SHALL be a mismatch, reported as the line ` <key> circuit1: <a>   <b>  (property type mismatch)` (R3-7 f): circuit 1's value, three spaces, circuit 2's value, two spaces and the note. Each value SHALL be printed as its own type prints it: a double with `%g`, an integer with `%d`, and an unresolved expression as `(unresolved expression)`. A string value SHALL be printed in double quotes: ` q circuit1: (unresolved expression)   "z"  (property type mismatch)` (NG-READ-14).
Compatibility: exact
(netgen ref: base/netgen.c:2193-2400, base/netcmp.c:5720-5810)

#### Scenario: SI string promoted
- **GIVEN** a W definition of type double, with W=`1u` in circuit 1 and W=`1e-6` in circuit 2
- **WHEN** compared
- **THEN** both SHALL become 1e-6 and SHALL match

#### Scenario: Type mismatch line
- **GIVEN** a subcircuit device `cdev` whose property `v` is the unresolved expression `nosuch*2` in circuit 1 and `2` in circuit 2
- **WHEN** the pair is compared and the property error report is written
- **THEN** it SHALL contain `cdev:1 vs. cdev:1:` followed by ` v circuit1: (unresolved expression)   2  (property type mismatch)` (NG-PROP-08)

### Requirement: Tolerance rules
For each compared key, with promoted values a (circuit 1) and b (circuit 2) and target definition tolerance t:

| Target type | Match condition | Mismatch report line |
|---|---|---|
| double or value | 2·\|a − b\| / (a + b) ≤ t, computed in double. If a + b = 0 and a = b, the ratio is not a number and SHALL count as a match (see Q-LVS-7). | ` <key> circuit1: <a %g>   circuit2: <b %g>   ` then `(delta=<100·ratio %.3g>%, cutoff=<100·t %.3g>%)` when a > 0 and b > 0 |
| integer | \|a − b\| ≤ t | ` <key> circuit1: <a>   circuit2: <b>   ` then `(delta=<\|a−b\|>, cutoff=<t>)` when a > 0 and b > 0 |
| string, n = round(t) | n = 0: names equal under the session matching rule.<br>n > 0: the first n characters equal case-insensitively. | n = 0: ` <key> circuit1: "<a>"   circuit2: "<b>"   (exact match req'd)`<br>n > 0: ` <key> circuit1: "<a>"   circuit2: "<b>"   (check to <n> chars.)` |
| expression | Always a mismatch | ` <key> (unresolved expressions.)` |

The first mismatch printed for a device pair SHALL be preceded by the line `<inst1> vs. <inst2>:`. Instance names SHALL be printed without a leading `/`.
Compatibility: exact
(netgen ref: base/netcmp.c:5810-5935)

#### Scenario: Width within tolerance
- **GIVEN** W tolerance 0.01, circuit 1 W=1.000e-6 and circuit 2 W=1.005e-6
- **WHEN** compared
- **THEN** the ratio 2·0.005/2.005 ≈ 0.00499 ≤ 0.01, so they SHALL match

#### Scenario: Length mismatch line
- **GIVEN** L tolerance 0.01, instances `M1` (L=0.15) and `M5` (L=0.18)
- **WHEN** compared with printing on
- **THEN** the report SHALL contain `M1 vs. M5:` and ` L circuit1: 0.15   circuit2: 0.18   (delta=18.2%, cutoff=1%)`

### Requirement: Missing properties
Within a single property record:
- A property of interest in circuit 1 with no same-key value in circuit 2 SHALL be a mismatch, reported as `Property <k> in circuit1 has no matching property in circuit2`. This does not apply to `M`/`S` equal to 1.
- The symmetric case SHALL be reported as `Property <k> in circuit2 has no matching property in circuit1`.

At the device level:
- If one device has no property records at all, it SHALL match only if every property-of-interest value on the other device is absent, or is `M`/`S` equal to 1.
- Otherwise the report SHALL be `Circuit 1 <cell> instance <inst> property "<k>" has no match in circuit 2.` (or the mirror for circuit 2), and the comparison SHALL count as a failure.
Compatibility: exact
(netgen ref: base/netcmp.c:5590-5715, base/netcmp.c:6208-6330)

#### Scenario: Missing multiplier is one
- **GIVEN** circuit 1 instance has `M=1` and circuit 2 instance has no `M`
- **WHEN** compared
- **THEN** they SHALL match

### Requirement: When properties are checked
Properties SHALL be checked for every device class that holds exactly one device from each circuit. The check SHALL run each time a match is verified: a pair that has passed SHALL not be checked again, and a pair that failed SHALL be checked again at each later verification (capability `lvs-comparison-algorithm`, Requirement "Match verification"). Checks made during verification SHALL print nothing; the report lines of this capability are written once, after the result.

Before comparing two devices, the engine SHALL check that pins connected to no-connect nets agree. If they disagree even after trying permutable alternatives, the report SHALL contain these three lines, and the pair SHALL count one mismatch:
- `  Parallelized instances disagree on pin connections.` With `netgen-compat` ON the lines that follow SHALL carry no `<i1> vs. <i2>:` header and SHALL name each pin by the net it connects to, as NG-PROP-12 and NG-PROP-18 print; with OFF they SHALL keep the header and name the class pin (R8-9).
- `    Circuit1 instance <i> pin <n> connections are tied together|no connects (<flag>)`
- `    Circuit2 instance <i> pin <n> connections are tied together|no connects (<flag>)`

`<flag>` SHALL be `0` with `tied together` and `1` with `no connects` (R3-7 d): a net that stands for the cell's no-connects carries the no-connect flag 1, and any other net carries 0. NG-PROP-18 shows both: `    Circuit1 instance nmos:1 pin x connections are tied together (0)` and `    Circuit2 instance nmos:1 pin n1 connections are no connects (1)`.

**Unmerged devices and circuit 1's flags (R16-LVS-1).** With `netgen-compat` ON a primitive device that no parallel merge combined SHALL also carry the no-connect flag on each pin whose net has one connection and is not a port, where reduction reads no-connects as one net (subcircuit calls are not flagged), and the check of a matched pair SHALL read circuit 1's flags: a circuit-1 pin that carries a flag disagrees when circuit 2's pin has another flag value, a pin without a flag counting 0 and printing as `tied together (0)`; a circuit-2 pin's flag alone is no disagreement. When circuit 2's device carries no flag, its line SHALL name the partner of circuit 1's pin in the class's first permutable pair (NG-PIN-09: `    Circuit1 instance r:2 pin n connections are no connects (1)` and `    Circuit2 instance r:2 pin Y connections are tied together (0)`); NG-PIN-08, where only circuit 2's net dangles, reports none. With `netgen-compat` OFF only merged devices carry flags and a pin disagrees when both devices carry different flags.

**Records after the run (R16-LVS-3).** With `netgen-compat` ON, when an `lvs` run ends, each device of an equivalent pair whose last property check combined several of its records into fewer SHALL keep the combined records (its first record without series markers, each compared key set to the combined value), whether the check passed or failed; a later `lvs` on the console's kept databases compares those records (NG-PROP-05: circuit 1's two `W=1u` fingers, combined with `{W add}`, are one `W=2u` device in the second run, which matches under `property default`). The run's own checks SHALL see the records reduction left. With `netgen-compat` OFF the records reduction left SHALL be kept, so each run combines them under its own setup.

Symmetric device classes SHALL use property matching only to break symmetries, never to report errors (capability `lvs-comparison-algorithm`, Requirement "Symmetry resolution").

**Report check.** The property-error result of the comparison SHALL be the one the checks made during verification remembered. After the result, the report SHALL check each matched pair again with printing on, and SHALL print only the failures that this check finds. A pair whose check failed during verification but passes in the report check SHALL leave the result `… with property errors.` and its cell in `The following cells had property errors:`, and SHALL print no line, not even `<i1> vs. <i2>:` (NG-RED-04 and NG-PROP-06 show such a result; why their verification-time checks fail is R6-4 and R6-5 of `docs/decisions/m9-decision-table.md`). The header `<i1> vs. <i2>:` SHALL be printed only just before the first detail line of a pair; the lines `Circuit <n> <cell> instance <inst> property "<k>" has no match in circuit <m>.` and `Circuit <n> parallel/series network does not match Circuit <m>` SHALL be printed without it.
Compatibility: exact
(netgen ref: base/netcmp.c:6037-6200, base/netcmp.c:6414-6450)

#### Scenario: Property error does not cause mismatch
- **GIVEN** an otherwise identical inverter pair where the nfet W differs by 50%
- **WHEN** compared
- **THEN** the result SHALL be "match uniquely with property errors", not "do not match"

#### Scenario: Pin connection flags
- **GIVEN** two parallel-merged devices whose pin `drain` is on the cell's no-connect net in circuit 1 and on an ordinary net in circuit 2, with no permutable alternative that agrees
- **WHEN** the pair is compared with printing on
- **THEN** the report SHALL contain `    Circuit1 instance <i> pin drain connections are no connects (1)` and `    Circuit2 instance <i> pin drain connections are tied together (0)`

#### Scenario: Dangling pin of an unmerged circuit-1 device
- **GIVEN** a cell `sub` with `R1 A Y 1k` and `R2 Y n 1k` (n dangling) in circuit 1 and `R1 A Y 1k` and `R2 Y C 1k` (port C) in circuit 2
- **WHEN** `lvs` compares them with `netgen-compat` ON
- **THEN** the log SHALL contain `Netlists match uniquely with port and property errors.`, `    Circuit1 instance r:2 pin n connections are no connects (1)` and `    Circuit2 instance r:2 pin Y connections are tied together (0)`, and with the circuits swapped no pin-connection line (NG-PIN-09, NG-PIN-08; R16-LVS-1)

#### Scenario: Combined records seen by a later run
- **GIVEN** circuit 1 with two parallel `nmos` fingers `W=1u` and circuit 2 with one `W=2u`, compared with `property {* nmos} parallel {W add} {L critical}`
- **WHEN** a second `lvs` on the console's kept databases compares them with `property default`
- **THEN** with `netgen-compat` ON the second summary SHALL list `nmos (1)` for circuit 1 and the result SHALL be `Circuits match uniquely.` with no property errors; with OFF it SHALL list `nmos (2->1)` (NG-PROP-05; R16-LVS-3)

#### Scenario: Failed pair checked at every verification
- **GIVEN** a pair whose `W` differs beyond tolerance and a comparison that verifies three times before its result
- **WHEN** the comparison finishes
- **THEN** the pair SHALL have been checked at each verification, and its ` W circuit1: …` line SHALL appear once in the report

#### Scenario: Property error result without detail lines
- **GIVEN** a matched pair whose property check fails during verification and passes when the report checks it again
- **WHEN** `lvs` reports the pair
- **THEN** the log SHALL contain `Netlists match uniquely with property errors.` and no `vs.` line for the pair, and the final result SHALL list the cell under `The following cells had property errors:`

### Requirement: Pin-associated properties
If a property of interest is associated with a pin (`property <c> associate {key pin}`) and that pin is permutable, the engine SHALL check whether the two devices connect the matched nets to swapped pins. If they do, the circuit-1 value of `key` SHALL be compared against the circuit-2 value of the other associated key whose pin is the swapped one. Example: compare `as` against `ad` when source and drain are swapped.

The report check (Requirement "When properties are checked") SHALL apply this swap in both `netgen-compat` modes. The checks made during verification depend on the mode (R6-4):
- With `netgen-compat` ON they SHALL NOT apply the swap: each associated key is compared with the same key of the partner. A pair whose circuit-2 device is flipped and whose associated values differ therefore fails during verification and passes the report check, so the result is `… with property errors.` with no detail line for the pair (NG-PROP-06). NG-PROP-16 and NG-PROP-17 agree: with the associations and no flip, a differing `AS` prints its detail line; with the flip and no association, the report check compares `AS` with `AS` and `AD` with `AD` and prints both lines.
- With `netgen-compat` OFF they SHALL apply the swap as the report check does, so that pair matches cleanly.
Compatibility: exact
(netgen ref: base/netcmp.c:5655-5700)

#### Scenario: Source/drain area swap
- **GIVEN** `as` is associated with source and `ad` with drain, with source/drain permutable, and the layout device is flipped relative to the schematic
- **WHEN** compared
- **THEN** layout `as` SHALL be compared with schematic `ad`

#### Scenario: Flipped device with associated areas per mode
- **GIVEN** `as` associated with source and `ad` with drain, `permute default`, circuit 1 `M1 d g s b nmos … AS=1p AD=2p` and circuit 2 `M1 s g d b nmos … AS=2p AD=1p`
- **WHEN** `lvs` compares the pair
- **THEN** with `netgen-compat` ON the log SHALL contain `Netlists match uniquely with property errors.` and no `vs.` line for the pair, and the final result SHALL list `top` under `The following cells had property errors:` (NG-PROP-06); with `netgen-compat` OFF the log SHALL contain `Netlists match uniquely.` and no property error (R6-4)

### Requirement: Series/parallel network reconciliation
When both devices of a pair have property records and either has more than one, the engine SHALL reconcile the two record lists before comparing them one-to-one.

**Topology string.** Each device's records form a string: for each record in order, its `_tag` value (if any) followed by `D`.
- A maximal run of `D` characters is a parallel group.
- A run of `D`s joined by `+D` is a series group.

**Reconciliation rounds.** Reconciliation SHALL proceed in rounds and end after a round that changes nothing. Each round SHALL do the following, in this order:
1. Remove group markers that no longer enclose series devices.
2. If both devices have fewer than 2 records, end reconciliation.
3. **Parallel step.** For the longest parallel group on each side (if longer than 1), merge records whose non-M properties match within tolerance by summing `M`.
   - If merging is impossible because of strict topology, and that side has the larger group, try reducing `S` instead (step 6 rule).
   - If anything changed, the round ends here and a new round starts.
4. Sort each such parallel group with the sort rule below.
5. **Series step.** For the longest series group on each side, merge by summing `S`, with the same fallback to `M`. If anything changed, the round ends here and a new round starts.
6. Sort each such series group with the sort rule below.

**Merging with comb.** When merging must also fold multiplicity ("comb"), the engine SHALL fold `M` (or `S`) into the additive properties and set the multiplier to 1:
- add-type values are multiplied by the multiplier
- par-type values are divided by it
- a property that is both critical and add-type or par-type in that direction SHALL be treated as critical only, and SHALL NOT be folded
- a record that has no add-type or par-type numeric value in that direction to absorb the multiplier SHALL keep its `M` (or `S`) unchanged, so a multiplier difference stays a difference

It SHALL then collapse two consecutive records when every property of interest that was not folded matches under Requirement "Tolerance rules" (a missing value takes its default, and an expression never matches), not only the critical values:
- add-type values are summed
- par-type values are combined as x·y/(x+y)
- the absorbed records are removed

**Sort rule.** Sort by the critical value with tolerance. Among values equal within tolerance, sort by a secondary key:

| Case | Secondary key |
|---|---|
| A critical property exists | additive value × multiplier, or par value ÷ multiplier |
| No critical property, but an additive property exists | Primary key is the additive value; secondary key is the multiplier |
| Neither | Primary key is the multiplier; secondary key is any other property |

Equality within tolerance SHALL use |a − b| ≤ t for integers and |a − b| / |a + b| ≤ t for reals. Two records whose primary values are equal within tolerance SHALL be ordered by the secondary key alone, even when their primary values differ exactly; the exact primary value SHALL NOT decide their order (R3-7 g). The sort SHALL be stable (see Q-LVS-8).

**Missing values.** A record missing a property takes the definition's default. For double-typed defaults, netgen uses a meaningless value instead of the definition's default (see Q-LVS-18).

**Retry.** If a one-to-one comparison of records then fails because of an `M` mismatch (or an `S` mismatch), both sides SHALL be folded to `M` = 1 (or `S` = 1) with comb, and compared again. A difference in record counts SHALL be reported as `Circuit 1 parallel/series network does not match Circuit 2` (or the mirror), followed by a dump of both networks, circuit 1's first (R3-7 e). Each network dump SHALL be:
- a header line `Circuit <n> instance <inst> network:`
- then, for each record in order: each `_tag` value alone on its own line, with no key and no indent, and each other property on its own line as `  <key> = <value>` (two spaces of indent), the value printed as its type prints it (a double with `%g`, an integer with `%d`, a string as its text); `M` and `S` SHALL be dumped like any other property when the record holds them, in the record's order

**Merged networks against a different topology (R6-3, R6-5).** When a merged resistor network and its partner cannot be paired record by record, the compared value depends on the mode:
- With `netgen-compat` ON the values SHALL be netgen's, as captured: against a partner that holds a single record, every record of the network is combined by the par rule, whatever its series and parallel grouping (NG-PROP-13: 1k in series with 2k ∥ 3k compares as 545.455; NG-PROP-14: 2k ∥ 3k in series with 1k, 545.455; NG-PROP-15: 1k ∥ 2k in series with 3k ∥ 6k, 500; NG-RED-07: two branches 1k + 1k and 1k + 2k in parallel, 285.714); against a partner that is itself a series chain, every record is summed (NG-HIER-08: records 1000, `+`2000, 1000 against the chain 1000, `+`1000 compare as 4000 against 2000). For shapes no capture shows, ON SHALL choose by the partner in the same way: the par rule over every record when the partner holds one record, the sum when the partner's records carry a series marker (R8-3). The partner is read before any record merge, and the sum is taken whatever the network's own grouping: a parallel pair against a chain is summed too (NG-PROP-19, -20: 3k ∥ 6k against 1k + 1k compares as 9000 against 2000, in either circuit; NG-PROP-21, -22: NG-HIER-08's network flat, in either record order, 4000; NG-PROP-23: two chains 1k + 1k and 1k + 3k, 2000 against 4000). In that sum a record with a multiplier `M` (or `S`) counts as `M` × `S` records in series, so a pair merged in parallel during reconciliation still adds both values (NG-HIER-08: its two 1k records merge to one record with `M` = 2, and 2 × 1000 + 2000 = 4000; row R9-CORE-1 for a record whose `M` was read from the netlist).
- With `netgen-compat` OFF each network SHALL be reduced electrically: each parallel group by its par rule, each series group by its add rule, innermost first (NG-HIER-08: 1000 + (2000 ∥ 1000) = 1666.67; NG-PROP-13: 2200; NG-RED-07: 2000 ∥ 3000 = 1200). The network SHALL be read from its markers before any record merge (R8-10): `M` and `S` folded into each record first; a record without a marker in parallel with the record before it; a series marker starting a new term of the branch; a group-open marker starting a new branch in parallel with the branches before it. Where two values can be neither joined by the direction's rule nor kept as equal, the reconciliation of netgen-compat ON SHALL be used for that pair.

**Networks that reduce to the partner's value under `property default` (R6-5).** With `netgen-compat` ON, NG-RED-04's network (two branches of two 1k resistors in series in parallel, against one 1k resistor) SHALL give netgen's result: the check made during verification fails and the report check passes, so the result is `Netlists match uniquely with property errors.` with no detail line (paragraph "Report check"); with one branch unequal (NG-RED-07) the report check fails too and prints ` value circuit1: 285.714   circuit2: 1000   (delta=111%, cutoff=1%)`, with no network dump. With `netgen-compat` OFF NG-RED-04's pair SHALL match without a property error.

**Completion.** When more than one round ran, the engine SHALL print `No more changes can be made to series/parallel networks.` (console only).
Compatibility: exact
(netgen ref: base/netcmp.c:4220-4640, base/netcmp.c:4640-4925, base/netcmp.c:4943-5420, base/netcmp.c:6200-6345)

#### Scenario: Fingers versus wide device
- **GIVEN** `property nfet parallel {w add} {l critical}`, layout nfet = 2 parallel records {W=1, L=0.15} and schematic nfet = 1 record {W=2, L=0.15, M=1}
- **WHEN** properties are compared
- **THEN** the layout records SHALL first merge to {W=1, L=0.15, M=2}, then (after the M mismatch) fold to {W=2, L=0.15, M=1}, and match

#### Scenario: Critical width is not folded (verify against netgen)
- **GIVEN** `property default`, which marks `w` as both parallel-add and parallel-critical, and the same two devices
- **WHEN** compared
- **THEN** W SHALL be treated as critical and not multiplied by M, so the pair SHALL report a property error

#### Scenario: Different finger counts with M
- **GIVEN** layout has 4 parallel records {W=0.5} and schematic has {W=0.5, M=4}
- **WHEN** compared
- **THEN** the layout SHALL reduce to {W=0.5, M=4} and match without a property error

#### Scenario: Multiplier kept without an additive property
- **GIVEN** `property res parallel {value critical}` with no add-type or par-type property, and a record {value=1k, M=2}
- **WHEN** the record is folded with comb
- **THEN** it SHALL stay {value=1k, M=2}

#### Scenario: Network dump
- **GIVEN** circuit 1 instance `r:1` with records `{value=1000}` and `{_tag=+, value=2000}` (doubles) and circuit 2 instance `r:1` with the single record `{value=3500}`, with no merge rule on `value`, so the record counts still differ after reconciliation
- **WHEN** the records are compared one to one
- **THEN** the report SHALL contain `Circuit 1 parallel/series network does not match Circuit 2`, then `Circuit 1 instance r:1 network:`, `  value = 1000`, `+`, `  value = 2000`, then `Circuit 2 instance r:1 network:` and `  value = 3500`, each on its own line

#### Scenario: Network dump with a multiplier
- **GIVEN** circuit 1 instance `r:1` with records `{value=1000, M=2}` (in that order) and `{_tag=+, value=2000}`, and circuit 2 instance `r:1` with the single record `{value=3500}`, the record counts still differing after reconciliation
- **WHEN** the records are compared one to one
- **THEN** the report SHALL contain `Circuit 1 instance r:1 network:`, `  value = 1000`, `  M = 2`, `+`, `  value = 2000`, `Circuit 2 instance r:1 network:` and `  value = 3500`, each on its own line

#### Scenario: Within-tolerance records ordered by the secondary key
- **GIVEN** `{l critical}` with tolerance 0.01 and `{w add}`, and two parallel records {L=1.000, W=2} and {L=1.005, W=1}
- **WHEN** the parallel group is sorted
- **THEN** {L=1.005, W=1} SHALL come first, because the L values are equal within tolerance and its secondary key W × M = 1 is smaller

#### Scenario: Collapse needs every unfolded value to match
- **GIVEN** `property nfet parallel {w add} {l critical}` with `nf` also a property of interest, and consecutive records {W=1, L=0.15, nf=1} and {W=1, L=0.15, nf=2}
- **WHEN** they are folded and collapsed
- **THEN** they SHALL NOT collapse, because `nf` differs

#### Scenario: Series merge after a parallel merge
- **GIVEN** circuit 1 `top` with an instance `X1` of `sub`, which holds `R1 a n1 1k` and `R2 n1 b 1k`, and circuit 2 `top` with `R1 a n1 1k`, `R2 n1 b 2k` and `R3 n1 b 1k`, no setup file
- **WHEN** `lvs` compares `top`
- **THEN** the log SHALL contain `Flattening unmatched subcell sub in circuit top (0)(1 instance)`, an empty line, `Class top (0):  Merged 1 series devices.`, `Class top (1):  Merged 1 parallel devices.`, `Class top (1):  Merged 1 series devices.`, the summary row `r (2->1)` | `r (3->1)`, `Netlists match uniquely with property errors.` and `sub:1/r:1 vs. r:1:`, followed with `netgen-compat` ON by ` value circuit1: 2000   circuit2: 4000   (delta=66.7%, cutoff=1%)` (NG-HIER-08) and with `netgen-compat` OFF by a `value` line comparing 2000 with 1666.67 (R6-3)

#### Scenario: Parallel pair against a series chain per mode
- **GIVEN** no setup file, circuit 1 `top` with `R1 a m 1k` and `R2 m b 1k`, and circuit 2 `top` with `R1 a b 3k` and `R2 a b 6k`
- **WHEN** `lvs` compares `top`
- **THEN** with `netgen-compat` ON the result SHALL be `Netlists match uniquely with property errors.` with ` value circuit1: 2000   circuit2: 9000   (delta=127%, cutoff=1%)` (NG-PROP-19, R8-3), and with `netgen-compat` OFF the pair SHALL match without a property error (3k ∥ 6k = 2000)

#### Scenario: Series and parallel network against one resistor
- **GIVEN** no setup file, circuit 1 `top` with `R1 a b 1k`, and circuit 2 `top` with `R1 a n1 1k`, `R2 n1 b 2k` and `R3 n1 b 3k`
- **WHEN** `lvs` compares `top`
- **THEN** the log SHALL contain `Class top (1):  Merged 1 parallel devices.`, `Class top (1):  Merged 1 series devices.`, the summary row `r (1)` | `r (3->1)`, `Netlists match uniquely with property errors.` and `r:1 vs. r:1:`, followed with `netgen-compat` ON by ` value circuit1: 1000   circuit2: 545.455   (delta=58.8%, cutoff=1%)` (NG-PROP-13) and with `netgen-compat` OFF by a `value` line comparing 1000 with 2200 (R6-3)

#### Scenario: Two parallel pairs in series against one resistor
- **GIVEN** no setup file, circuit 1 `top` with `R1 a b 1k`, and circuit 2 `top` with `R1 a n1 1k`, `R2 a n1 2k`, `R3 n1 b 3k` and `R4 n1 b 6k`
- **WHEN** `lvs` compares `top`
- **THEN** the log SHALL contain `Class top (1):  Merged 2 parallel devices.`, `Class top (1):  Merged 1 series devices.` and the summary row `r (1)` | `r (4->1)`; the compared circuit-2 value SHALL be 500 with `netgen-compat` ON (` value circuit1: 1000   circuit2: 500   (delta=66.7%, cutoff=1%)`, NG-PROP-15) and 2666.67 with `netgen-compat` OFF (R6-3)

#### Scenario: Two series branches in parallel under property default
- **GIVEN** setup `property default`, circuit 1 `top` with `R1 a m 1k`, `R2 m b 1k`, `R3 a n 1k` and `R4 n b 1k`, and circuit 2 `top` with `R1 a b 1k`
- **WHEN** `lvs` compares `top`
- **THEN** the log SHALL contain `Class top (0):  Merged 2 series devices.`, `Class top (0):  Merged 1 parallel devices.` and the summary row `r (4->1)` | `r (1)`; with `netgen-compat` ON it SHALL then contain `Netlists match uniquely with property errors.` and no `vs.` line (NG-RED-04), and with `netgen-compat` OFF `Netlists match uniquely.` and no property error (R6-5)

#### Scenario: Unequal branch under property default
- **GIVEN** setup `property default`, circuit 1 `top` with `R1 a m 1k`, `R2 m b 1k`, `R3 a n 1k` and `R4 n b 2k`, and circuit 2 `top` with `R1 a b 1k`
- **WHEN** `lvs` compares `top` with `netgen-compat` ON
- **THEN** the log SHALL contain `Class top (0):  Merged 2 series devices.`, `Class top (0):  Merged 1 parallel devices.`, the summary row `r (4->1)` | `r (1)`, `Netlists match uniquely with property errors.`, `r:1 vs. r:1:` and ` value circuit1: 285.714   circuit2: 1000   (delta=111%, cutoff=1%)`, and no network dump (NG-RED-07; R6-5)

### Requirement: Property error results
When any matched pair fails its property check, the comparison result SHALL become "unique with property errors" (verify `unique` = −3), or "port and property errors" (−4) when port errors also exist. In `lvs`, the cell pair SHALL be added to the list of cells with property errors. The final report SHALL end with:
- `The following cells had property errors:`
- the cell names, one per line, each prefixed by a space

(capability `lvs-reports`)

A failure to compare, meaning a class identity mismatch or a malformed record, SHALL set the property-error state to "failure". In netgen this state does not reach the `unique` result (see Q-LVS-10).
Compatibility: exact
(netgen ref: base/netcmp.c:6508-6526, tcltk/tclnetgen.c:2735-2745, tcltk/netgen.tcl.in:613-619, tcltk/netgen.tcl.in:716-718)

#### Scenario: Property error listed
- **GIVEN** cell `inv` matches with a W property error
- **WHEN** `lvs` finishes
- **THEN** the log SHALL end with `The following cells had property errors:` and ` inv`

### Requirement: Strict and relaxed topology
In relaxed topology mode (the default), records MAY have both `M` > 1 and `S` > 1. In strict mode, combination that would need both SHALL be refused. A refused combination that would otherwise have been possible SHALL cause a fallback to the other direction (see Requirement "Series/parallel network reconciliation").
Compatibility: exact
(netgen ref: base/netcmp.c:5028-5045, base/netcmp.c:5120-5130)

#### Scenario: Strict refuses
- **GIVEN** `property topology strict` and a record with S=2 among parallel records
- **WHEN** parallel merging is attempted
- **THEN** that merge SHALL NOT occur

### Requirement: Platform-independent property arithmetic
Property values SHALL be parsed into IEEE 754 binary64 with a locale-independent parser, and tolerance tests SHALL use binary64 arithmetic in the order the tolerance rules state. Values printed in reports SHALL be formatted by a locale-independent formatter. The same inputs SHALL give the same match decisions and the same report text on every supported platform.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5, docs/decisions/cross-cutting.md#X-1)

#### Scenario: Tolerance edge on two platforms
- **GIVEN** two resistors with `w=1.0` and `w=1.01` and a relative tolerance of `0.01`
- **WHEN** the comparison runs on Linux x86_64 and on macOS arm64
- **THEN** both runs SHALL make the same match decision and write the same property report text
