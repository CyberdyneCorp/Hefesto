# LVS Device Reduction

## Purpose
Defines how devices are reduced before and during LVS comparison:
- combining parallel devices into one device with several property records
- combining series devices into one device
- permutable pins and the effect of `permute` on matching
- the per-class settings that allow combination
- removing zero-valued shorting devices
- how merged-device counts are reported

**Compatibility adaptation.** This capability is about netgen, not Magic. The classes in `docs/spec-conventions.md` apply relative to **netgen** (`RTimothyEdwards/netgen` @ `93dcda14d36349d0b0ca63168d3cbbab20fe2ece`, version 1.5.327):
- `exact`: identical reduced netlist and messages
- `behavioral`: same effect on match results
- `informative`: netgen detail
- `native`: cites `(Hefesto decision: docs/decisions/product.md#P-5)`

Traces use `(netgen ref: path/file.c:line)`. They are for traceability only (capability `hefesto-licensing`).

Other capabilities own related parts:
- reconciling the combined property records: `lvs-property-matching`
- the commands that change these settings: `lvs-setup-file`

## Requirements

### Requirement: Combination flags
Every device class SHALL have two combination settings:
- **parallel-allowed.** It defaults to true for every class, including subcircuit and module classes. A class defined while `property parallel none` is in force SHALL start with it false.
- **series-allowed.** It defaults to false. `property default` sets it to true for resistor, capacitor and inductor classes, and `property <c> series …` can set it on any class.

Every property of interest SHALL have a merge rule: any combination of parallel-add, parallel-par, parallel-critical, series-add, series-par and series-critical. Two legacy "critical" settings are also accepted. "add" and "par" are mutually exclusive within one direction.
Compatibility: exact
(netgen ref: base/objlist.h:95-120, base/objlist.h:236-240, base/netgen.c:54-55, base/netgen.c:1315)

#### Scenario: Subcircuits merge in parallel by default
- **GIVEN** two instances of subcircuit `buf` with identical connections
- **WHEN** reduction runs with default settings
- **THEN** they SHALL be combined into one `buf` device with two property records

### Requirement: Reduction schedule
Before the comparison graph of a cell pair is built (capability `lvs-comparison-algorithm`), each circuit's cell SHALL be reduced on its own, alternating parallel passes and series phases:
- Reduction SHALL start with one parallel pass, followed by a series phase.
- A series phase is a sequence of series passes that ends with the first pass that merges nothing.
- When a series phase merges nothing at all, reduction SHALL end.
- Otherwise another parallel pass SHALL follow. When that parallel pass merges nothing, reduction SHALL end; otherwise another series phase follows. (Only the first parallel pass never ends reduction.)

If either circuit was modified, the engine SHALL print `Circuit was modified by parallel/series device merging.`, then `New circuit summary:`, then each circuit's contents (console only).
Compatibility: exact
(netgen ref: base/netcmp.c:2565-2578, base/netcmp.c:3992-4002)

#### Scenario: Series then parallel
- **GIVEN** two chains of two series resistors each, connected in parallel between the same nets
- **WHEN** reduction runs with `property default`
- **THEN** the series passes SHALL reduce each chain to one device, and the following parallel pass SHALL combine the two chains into one device

### Requirement: Parallel combination
A parallel pass SHALL combine devices of the same class that have identical pin connections. Only classes with parallel-allowed SHALL take part.

**Identical connections.** Two devices of the same class SHALL have identical pin connections when, pin by pin in pin order, both pins are on the same net. For this test, every no-connect net SHALL count as one and the same net (each pin is still compared with the pin at the same position) when all of these hold:
- "open" mode is on (the default; `property parallel open`)
- the cell is not a top cell
- the net is connected to exactly one pin in the whole cell (a no-connect)
- the net is not a port of the cell (a port counts as a connection, so a port's net is never a no-connect)

Such a net SHALL be treated as a no-connect net of the cell. Treating every no-connect as one net can combine devices whose open pins are unrelated (see Q-LVS-26).

**Permutations.** If the class has permutable pins, a device SHALL also have identical connections with an earlier device when the two are identical after the nets of the class's first declared permutable pair are exchanged on one of them. Only the first declared pair is used (see Q-LVS-9).

**Merging.** When a device has identical connections with an earlier device:
1. The later device SHALL be removed.
2. The earlier device SHALL keep its own property records, followed by the later device's records.
3. A device that had no property record SHALL contribute one record `{M = 1}` (integer) in its place.
4. Group markers (`_tag`, Requirement "Series combination"). When the later device brought property records of its own, markers SHALL be added before its records are joined, in this order:
   - if any record of the earlier device carries a `_tag`, a `_tag` with value `(` SHALL be inserted at the front of the earlier device's first record;
   - then, if any record of the later device carries a `_tag`, a `_tag` with value `(` SHALL be inserted at the front of the later device's first record, and, if the earlier device's records carry a `_tag`, a `_tag` with value `)` SHALL be inserted at the front of the earlier device's first record.

   No marker SHALL be added when neither device's records carry a `_tag`, or when the later device had no property record (step 3). A record can therefore hold more than one `_tag`; the topology string (capability `lvs-property-matching`, Requirement "Series/parallel network reconciliation") takes every `_tag` value of a record in order, front first.

Property values SHALL NOT be part of the test of identical connections. Devices with different properties are combined, and their records are reconciled at property-matching time.

**Message.** Each pass that merges n > 0 devices of cell c in netlist f SHALL print `Class <c> (<f>):  Merged <n> parallel devices.`
Compatibility: exact
(netgen ref: base/netgen.c:3200-3530)

#### Scenario: Two fingers
- **GIVEN** non-top cell `cell` in file 0 has `M1 y a vss vss nfet W=1` and `M2 y a vss vss nfet W=1`
- **WHEN** a parallel pass runs
- **THEN** one nfet device with two property records `{W=1}`, `{W=1}` SHALL remain, and `Class cell (0):  Merged 1 parallel devices.` SHALL be printed

#### Scenario: Permuted parallel
- **GIVEN** source/drain are permutable and `M1 a g b x nfet`, `M2 b g a x nfet`
- **WHEN** a parallel pass runs
- **THEN** M1 and M2 SHALL be combined

#### Scenario: Port net is not a no-connect
- **GIVEN** non-top cell `cell` with port `P`, devices `M1 y a vss P nfet` and `M2 y a vss n1 nfet`, where `P` and `n1` each reach exactly one device pin, and "open" mode on
- **WHEN** a parallel pass runs
- **THEN** M1 and M2 SHALL NOT be combined, because `P` is a port and only `n1` is a no-connect

#### Scenario: Parallel merge of series groups adds group markers
- **GIVEN** two resistors of a class with parallel and series allowed, each the result of an earlier series merge, so the earlier one has records `{value=1k}`, `{_tag=+, value=1k}` and the later one `{value=2k}`, `{_tag=+, value=2k}`
- **WHEN** a parallel pass merges them
- **THEN** the remaining device SHALL have the records `{_tag=), _tag=(, value=1k}`, `{_tag=+, value=1k}`, `{_tag=(, value=2k}`, `{_tag=+, value=2k}`, in that order

#### Scenario: Parallel merge without series markers adds none
- **GIVEN** `M1 y a vss vss nfet W=1` and `M2 y a vss vss nfet W=2` in a non-top cell
- **WHEN** a parallel pass merges them
- **THEN** the records SHALL be `{W=1}`, `{W=2}`, with no `_tag`

#### Scenario: Group left open
- **GIVEN** an earlier resistor with the single record `{value=1k}` and no `_tag`, and a later resistor that is the result of an earlier series merge, with records `{value=2k}` and `{_tag=+, value=3k}`
- **WHEN** a parallel pass merges them
- **THEN** the remaining device SHALL have the records `{value=1k}`, `{_tag=(, value=2k}`, `{_tag=+, value=3k}`: the later device's group is opened, no `)` is added, and the group stays open at the end of the record list

### Requirement: Series combination
A series pass SHALL find each net n that meets all of these conditions:
- n is connected to exactly two device pins.
- Both pins belong to devices of the same class, and that class has series-allowed.
- Each pin is the first or second pin of its device.
- n is not a port of the cell.
- All other pins (third and later) of the two devices connect to the same nets, pairwise in order.
- The two devices are distinct.

The two devices SHALL be merged:
1. The pin of the first device on n SHALL be reconnected to the far net of the second device.
2. The second device and net n SHALL be removed.
3. The second device's property records SHALL be appended to the first device's records.

**Topology marker.** Before the second device's records are appended, its records SHALL be marked with the string property `_tag`, in this order:
1. A second device with no property record SHALL contribute one record that holds only `_tag` = `+` (no `M`).
2. Otherwise only its first record is marked: when that record has a `_tag`, `S` SHALL be prepended to the value of its first `_tag`; when it has none, a `_tag` = `+` SHALL be inserted at the front of that record. Its later records SHALL NOT be marked.
3. Then, for each `(` in the `_tag` values of the first device's records that no `)` there closes (counting every `(` as +1 and every `)` as −1), a `_tag` = `)` SHALL be inserted at the front of the second device's first record.

The marked records SHALL then be appended after the first device's records.

**Chains.** Within one pass, a merged device SHALL take part in later merges of the same pass in place of the two devices it replaced, so a chain of series devices can reduce to one device in one pass. A net whose two pins come to be on one device through earlier merges of the pass SHALL NOT be merged.

**Message.** Each pass that merges n > 0 devices SHALL print `Class <c> (<f>):  Merged <n> series devices.`
Compatibility: exact
(netgen ref: base/netgen.c:3531-3790)

#### Scenario: Resistor chain
- **GIVEN** `R1 a m 1k` and `R2 m b 2k`, with series allowed on `r` and m not a port
- **WHEN** a series pass runs
- **THEN** one resistor from a to b SHALL remain, with records `{value=1k}` and `{_tag=+, value=2k}`, and net m SHALL be removed

#### Scenario: Port blocks series merge
- **GIVEN** the same resistors, but m is a port of the cell
- **WHEN** a series pass runs
- **THEN** nothing SHALL be merged

#### Scenario: Device without records joins a series merge
- **GIVEN** `R1 a m 1k` and `R2 m b` (no value, no property record), with series allowed on `r` and m not a port
- **WHEN** a series pass runs
- **THEN** one resistor SHALL remain with records `{value=1k}` and `{_tag=+}`, and the second record SHALL hold no `M`

#### Scenario: Only the first record of the second device is marked
- **GIVEN** a series pass where the second device already has records `{_tag=+, value=1k}` and `{value=2k}`
- **WHEN** it is merged into the first device
- **THEN** the appended records SHALL be `{_tag=S+, value=1k}` and `{value=2k}`

### Requirement: Permutable pins in matching
The pins of a permutable pair SHALL be interchangeable during graph matching (capability `lvs-comparison-algorithm`, Requirement "Class identity and pin labels").

**Missing pin.** If a declared pin name does not exist on an instance, the engine SHALL print `Class <c> does not have pin <p>.` and stop applying permutations.

**Shorted ports.** A subcircuit with two different-named ports on the same net SHALL get those ports declared permutable automatically, with the message `Pins <a> and <b> are shorted in cell <c> (<f>)` (console only).
Compatibility: exact
(netgen ref: base/netcmp.c:7017-7085, base/flatten.c:1215-1240)

#### Scenario: Swapped source and drain
- **GIVEN** `permute default`, layout `M1 out g gnd b nfet` and schematic `M1 gnd g out b nfet`
- **WHEN** they are compared
- **THEN** the netlists SHALL match uniquely

### Requirement: Zero-valued device removal
During pre-match of a cell pair, the engine SHALL look at each device class of circuit 1 whose instance count differs between the circuits and that is a resistor, voltage source or current source. The same check SHALL be applied to circuit 2.

For each such device, if a property `value` or `length` is zero, the device SHALL be removed and its two terminal nets merged. "Zero" means the string `0`, the integer 0, or the double 0.0.

**Surviving net.** When exactly one of the two terminal nets is a port of the cell, the merged net SHALL be that port's net (its name and port position stay). When neither is a port, the merged net SHALL be the net of the device's first terminal (pin 0). When both nets are ports, the merged net SHALL be the one whose port comes first in the cell's port order (R3-7 h).

**Port-to-port devices in circuit 2 (R4-4).** With `netgen-compat` ON, a device in circuit 2 that is not a current source and connects two ports of a cell that is not the top of the compare queue SHALL be kept: it is neither removed nor warned about, as in netgen 1.5.327, so the device counts can differ with circuit order. With `netgen-compat` OFF the circuit-1 rule SHALL apply to circuit 2 as well: the warning below is printed and the device is removed.

**Only the zero-valued device is removed (R6-25).** A removal SHALL remove that device only; the cell's other devices and nets SHALL stay, and the compare attempt that follows SHALL treat the cell like any other, in both `netgen-compat` modes. In NG-HIER-07 netgen 1.5.327 leaves circuit 1's `buf` with no devices after removing its zero-valued resistor (no summary for the second attempt, the pins paired by name, `Y1` and `Y2` shorted); that `comp.out` is a decision deviation.

**Current sources.** A zero-valued current source SHALL be treated as an open: it SHALL be removed, with the removal message below, but its two terminal nets SHALL NOT be merged (R3-7 h).

When the cell is not the top of the compare queue and the class is not a current source, and the device connects two ports, the engine SHALL first print `Warning: zero-valued device connects port <p> to another port;  pin matching may be affected.`, where `<p>` is the port whose net does not survive the merge (paragraph "Surviving net"; NG-HIER-07).

Each removal SHALL print `Removing zero-valued device <class> from cell <c> (<f>) makes a better match`, where `<class>` is the device class name, not the instance name.
Compatibility: exact
(netgen ref: base/flatten.c:1968-2230)

#### Scenario: Zero-ohm jumper
- **GIVEN** the schematic has `R1 a b 0` and the layout has nets a and b as one net
- **WHEN** the cells are pre-matched
- **THEN** R1 SHALL be removed, a and b SHALL be merged, and the device counts SHALL then agree

#### Scenario: Port net survives the removal
- **GIVEN** non-top cell `c` with port `OUT`, a resistor count that differs from the other circuit, and `R1 n1 OUT 0` where `n1` is not a port
- **WHEN** the cells are pre-matched
- **THEN** R1 SHALL be removed and the merged net SHALL be the port `OUT`

#### Scenario: First terminal's net survives between internal nets
- **GIVEN** the same cell with `R2 n2 n3 0`, where neither `n2` nor `n3` is a port
- **WHEN** the cells are pre-matched
- **THEN** R2 SHALL be removed and the merged net SHALL be `n2`

#### Scenario: Both nets are ports
- **GIVEN** circuit 1's top cell `c` with ports `A B OUT` in that order, a resistor count that differs from circuit 2, and `R3 OUT A 0`
- **WHEN** the cells are pre-matched
- **THEN** R3 SHALL be removed and the merged net SHALL be `A`, whose port comes first

#### Scenario: Zero-valued current source is an open
- **GIVEN** a current-source count that differs between the circuits and `I1 n4 n5 0` in circuit 1
- **WHEN** the cells are pre-matched
- **THEN** `Removing zero-valued device isrc from cell <c> (<f>) makes a better match` SHALL be printed, I1 SHALL be removed, and `n4` and `n5` SHALL stay two nets

#### Scenario: Warning names the dropped port
- **GIVEN** circuit 1 cell `buf`, not the top of the compare queue, with ports `A Y1 Y2`, `R1 A Y1 1k` and `R2 Y1 Y2 0`, and circuit 2 cell `buf` with only `R1 A Y1 1k`
- **WHEN** the cells are pre-matched
- **THEN** the log SHALL contain `Warning: zero-valued device connects port Y2 to another port;  pin matching may be affected.`, `Removing zero-valued device r from cell buf (0) makes a better match` and `Making another compare attempt.`, and the merged net SHALL be the port `Y1`, which comes first in port order (NG-HIER-07)

#### Scenario: Other devices stay after the removal
- **GIVEN** the cells of scenario "Warning names the dropped port"
- **WHEN** the second compare attempt of `buf` runs, with `netgen-compat` ON or OFF
- **THEN** circuit 1's `buf` SHALL still hold `R1`, the attempt SHALL log the subcircuit summary of `buf` with `r (1)` in both columns, and `buf` SHALL match; NG-HIER-07's `comp.out`, where netgen's `buf` lost every device, is a decision deviation (R6-25)

#### Scenario: Port-to-port device in circuit 2 per mode
- **GIVEN** circuit 1 cell `buf`, not the top of the compare queue, with ports `A Y1 Y2` and only `R1 A Y1 1k`, and circuit 2 cell `buf` with the same ports, `R1 A Y1 1k` and `R2 Y1 Y2 0`
- **WHEN** the cells are pre-matched
- **THEN** with `netgen-compat` ON `R2` SHALL be kept, with no warning and no removal line; with `netgen-compat` OFF the log SHALL contain `Warning: zero-valued device connects port Y2 to another port;  pin matching may be affected.` and `Removing zero-valued device r from cell buf (1) makes a better match`, and the merged net SHALL be the port `Y1` (R4-4)

### Requirement: Merged-device counts in the summary
In the subcircuit summary, each class entry SHALL show the number of devices after reduction (C). It SHALL also show the total multiplicity before reduction (M), which is the sum over property records of their integer `M` value, counting a record with no `M` as 1. When M = C the entry SHALL read `<class> (<C>)`; otherwise it SHALL read `<class> (<M>-><C>)`.
Compatibility: exact
(netgen ref: base/netcmp.c:3220-3265, base/netcmp.c:3396-3420)

#### Scenario: Four fingers merged
- **GIVEN** four parallel nfet instances reduced to one device
- **WHEN** the summary is printed
- **THEN** the entry SHALL read `nfet (4->1)`

### Requirement: Reduction preserves pin order and names
Reduction SHALL NOT change any cell's port list or the port order of surviving instances. Net names of surviving nets SHALL be unchanged. In layout-to-layout navigation, the surviving device of a parallel or series group SHALL be the first one in instance order. Hefesto SHALL keep the list of combined instance names so that cross-probing can highlight every original device (capability `lvs-command`).
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Cross-probe merged fingers
- **GIVEN** four fingers merged into one nfet device in the layout circuit
- **WHEN** the user selects that device in the LVS result browser
- **THEN** all four layout transistors SHALL be highlighted

### Requirement: Reduction cost
Series and parallel reduction of a cell with `n` devices SHALL take O(n log n) time and O(n) additional memory, and SHALL check the run's cancellation at least every 65 536 devices. The result SHALL NOT depend on the order of the devices in the input.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5) (See Q-LVS-35.)

#### Scenario: Many parallel fingers
- **GIVEN** a cell with 1 000 000 identical parallel transistors between the same four nets
- **WHEN** reduction runs
- **THEN** it SHALL produce one device with a merged count of 1 000 000, and it SHALL complete within the `lvs-bench` limit of capability `hefesto-performance`
