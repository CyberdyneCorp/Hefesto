# LVS Comparison Algorithm

## Purpose
Defines how two flat views of a cell pair (circuit 1 and circuit 2) are compared for graph isomorphism. It covers:
- the bipartite device/net graph
- the initial partition
- iterative hash refinement of device and net classes
- legality checks and convergence
- classification of the result: unique match, match with symmetries, port errors, or mismatch
- symmetry (automorphism) resolution by property, pin name, net name and arbitrary choice
- forced equivalences (`equate nodes`/`equate elements`)
- the `run` and `verify` commands

**Compatibility adaptation.** This capability is about netgen, not Magic. The classes in `docs/spec-conventions.md` apply relative to **netgen** (`RTimothyEdwards/netgen` @ `93dcda14d36349d0b0ca63168d3cbbab20fe2ece`, version 1.5.327):
- `exact`: identical classification and identical final partition
- `behavioral`: same result semantics
- `informative`: netgen internals that Hefesto MAY differ from
- `native`: cites `(Hefesto decision: docs/decisions/product.md#P-5)`

Traces use `(netgen ref: path/file.c:line)`. They are for traceability only (capability `hefesto-licensing`).

Other capabilities own related parts:
- device merging before graph construction: `lvs-device-reduction`
- property comparison: `lvs-property-matching`
- hierarchy, flattening and pin matching: `lvs-hierarchy`
- report text: `lvs-reports`

## Requirements

### Requirement: Comparison graph
For each compared cell, after device reduction, the engine SHALL build a bipartite graph:
- **Devices.** There SHALL be one device vertex per instance (primitive device, module or unflattened subcircuit) in the cell.
- **Nets.** There SHALL be one net vertex per net that at least one instance pin connects to. Nets connected to nothing, including unconnected ports, SHALL NOT be vertices.
- **Edges.** Each instance pin SHALL be an edge to its net.

The vertices of both circuits SHALL be partitioned together: one class can hold vertices of both circuits, and the circuit of every vertex is known. The vertex order SHALL be: devices of circuit 1, then devices of circuit 2, each in instance order; nets of circuit 1, then nets of circuit 2, each in increasing net number.

If circuit 1 or circuit 2 has no devices, the comparison SHALL stop with `Circuit <c> contains no devices.` If it has no nets, it SHALL stop with `Circuit <c> contains no nets.` `<c>` SHALL be the name of that circuit's cell, not the circuit number.
Compatibility: behavioral
(netgen ref: base/netcmp.c:2406-2612, base/netcmp.c:3905-3976)

#### Scenario: Unconnected port is not a net
- **GIVEN** cell `inv` with ports A, Y, VDD, VSS and a port `NC` connected to nothing
- **WHEN** its graph is built
- **THEN** it SHALL have 4 net vertices

#### Scenario: Empty circuit named by its cell
- **GIVEN** a pair whose circuit 2 is cell `empty_lay`, which has no instances
- **WHEN** the comparison starts
- **THEN** it SHALL stop with `Circuit empty_lay contains no devices.`

### Requirement: Class identity and pin labels
Every cell SHALL have a class identity. By default it is a 64-bit hash of its name, case-folded when matching is case-insensitive. `equate classes` can make two identities equal (capability `lvs-setup-file`).

Every device pin SHALL carry a pin label. Pin labels SHALL satisfy two rules:
1. Two pins of devices whose classes have the same identity, at the same pin position, SHALL have equal labels in both circuits.
2. Different pin positions of a class SHALL have different labels, except that pins declared permutable SHALL share one label.

When several permutation pairs chain together, all pins in the chain SHALL share one label. The shared label SHALL not depend on pin order.
Compatibility: behavioral
(netgen ref: base/netcmp.c:3448-3456, base/netcmp.c:7017-7080, base/objlist.c:386)

#### Scenario: Source and drain interchangeable
- **GIVEN** `permute default` and a 4-pin fet class
- **WHEN** pin labels are assigned
- **THEN** source and drain SHALL have equal labels, and gate and bulk SHALL have labels distinct from them and from each other

### Requirement: Initial partition
The initial partition SHALL be formed as follows:
1. Every device SHALL get the initial key of its class identity.
2. Every net SHALL get the initial key of its fanout, which is the number of device pins connected to it.
3. Devices SHALL be grouped by equal key, and nets SHALL be grouped by equal key, giving the initial device classes and net classes.

The device and net counts of the subcircuit summary SHALL be reported before the partition (see capability `lvs-reports`). The console-only summary also reports orphan nets; netgen prints that line with missing arguments (see Q-LVS-25). The partition SHALL then be checked for legality.
Compatibility: exact
(netgen ref: base/netcmp.c:3270-3552, base/netcmp.c:4036-4040)

#### Scenario: Fanout split
- **GIVEN** both circuits are an inverter with nets A (fanout 2), Y (2), VDD (2), VSS (2)
- **WHEN** the initial partition is formed
- **THEN** all 8 net vertices SHALL be in one net class, and the 2 + 2 devices SHALL be in two device classes (pmos, nmos)

### Requirement: Partition legality
A class SHALL be legal when it holds equally many vertices from circuit 1 and from circuit 2. Each time classes are re-formed, all illegal classes SHALL be combined into a single illegal class, which comes first in class order (the order in which classes are listed and visited). Whenever illegal classes are combined, the comparison SHALL enter the "bad match" condition. It stays in that condition until the comparison is reset, even if later rounds leave no illegal class.

A class of exactly two vertices from the same circuit SHALL be marked illegal during refinement.
Compatibility: exact
(netgen ref: base/netcmp.c:2775-2803, base/netcmp.c:2805-2897, base/netcmp.c:2899-3021, base/netcmp.c:4185-4205)

#### Scenario: Extra device
- **GIVEN** circuit 1 has 3 nmos and circuit 2 has 2 nmos
- **WHEN** the initial partition is checked
- **THEN** the nmos class SHALL be illegal and the bad-match condition SHALL be raised

### Requirement: Iterative refinement
Refinement SHALL proceed in rounds until convergence. In effect, a round separates the devices of a class whose pins reach different net classes, and then separates the nets of a class whose pins lead to different device classes, each pin weighted by its pin label. Precisely, in each round:
- **Labels.** Every device class and net class SHALL first receive a fresh pseudo-random label (Requirement "Pseudo-random labels").
- **Device keys.** The new key of a device d SHALL be its previous key ⊕ the sum, over the pins p of d that are on a net, of (label(p) ⊕ the label of the class of p's net). Device classes SHALL then be split so that two devices stay in one class only if their new keys are equal.
- **Net keys.** After the device classes are split, the new key of a net n SHALL be the sum, over the pins p on n, of (label(p) ⊕ the new key of p's device ⊕ the label of the class of p's device). Net classes SHALL then be split in the same way by the new net keys.

Arithmetic SHALL be unsigned 64-bit, with wrap-around addition and bitwise XOR (⊕).

**Which classes are split.** A class that already holds exactly one vertex from each circuit (a matched pair) SHALL NOT be re-split. The exception is exhaustive mode, where every class is re-split.

**Convergence.** A round SHALL report convergence when it creates no new device class and no new net class.

**`run converge`.** It SHALL do two things in order:
1. refine until convergence with exhaustive mode off
2. turn exhaustive mode on and refine until convergence again

The final partition SHALL be the coarsest equitable refinement consistent with the initial keys, up to hash collisions (see Q-LVS-4).

**Next to illegal classes, `netgen-compat` ON (rows R6-15, R15-LVS-1).** A pin whose neighbour is in an illegal class SHALL add nothing to a key or to the Q-LVS-4 signature, and a net's new key SHALL be its previous key (its fanout at the initial partition) ⊕ the sum above, as a device's is. The nets of a combined illegal class then stay apart by what told them apart before (NG-HIER-11: the nets B, Y and VDD form one mismatch class next to the illegal pmos class), and a class reached only through illegal classes is not split (NG-PIN-02, NG-REP-04, NG-RED-03). With `netgen-compat` OFF the rule above (the coarsest equitable refinement) applies.
Compatibility: exact
(netgen ref: base/netcmp.c:3023-3130, base/netcmp.c:4125-4213, tcltk/tclnetgen.c:2484-2500)

#### Scenario: Swapped connection detected
- **GIVEN** circuit 2 equals circuit 1 except that one NAND's two inputs are wired to the outputs of two different drivers
- **WHEN** refinement converges
- **THEN** the classes holding the affected nets and devices SHALL be illegal

### Requirement: Match verification
After refinement, verification SHALL return one of these results, applying the checks in order:
1. **−1 (mismatch).** If the bad-match condition is raised, or any device class or net class has unequal counts from the two circuits.
2. **Property check.** Each device class with exactly one vertex from each circuit SHALL be property-checked once (capability `lvs-property-matching`). A failed check SHALL be remembered as a property error of the comparison. A pair that passed SHALL not be checked again. A pair that failed SHALL be checked again at each later verification. A check made during verification SHALL print nothing: the property error lines of a pair are printed once, by the property error report after the result (capability `lvs-property-matching`), so checking a failed pair again adds no report lines.
3. **k > 0 (symmetries).** k is the number of classes (device plus net) that hold more than one vertex per circuit.
4. **−2 (port errors).** If k = 0 and any of these holds:
   - Some net class has different numbers of port nets from circuit 1 and circuit 2.
   - The cells have different numbers of ports (counting disconnected ports).
   - The counts are equal, but a disconnected port of circuit 1 has no same-named disconnected port in circuit 2.
5. **0 (unique match).** Otherwise.

The property outcome that the comparison remembers SHALL be one of three: no property errors, property errors found, or a property check that could not compare (Q-LVS-10).
Compatibility: exact
(netgen ref: base/netcmp.c:6491-6565)

#### Scenario: Symmetric parallel devices
- **GIVEN** two identical nmos devices in parallel in both circuits, with parallel combination disabled
- **WHEN** verification runs after convergence
- **THEN** the result SHALL be k > 0 (symmetries), not a mismatch

#### Scenario: Extra disconnected pin
- **GIVEN** circuit 1 has an extra port `TEST` connected to nothing
- **WHEN** verification runs and all classes are matched
- **THEN** the result SHALL be −2

#### Scenario: Failed pair checked again without repeated lines
- **GIVEN** a single nmos pair whose `W` differs by 5 % with tolerance 0.01, so its property check fails, and symmetry resolution runs further verifications before the result
- **WHEN** the comparison finishes
- **THEN** the pair SHALL be property-checked at each verification, and `comp.out` SHALL contain `Netlists match uniquely with property errors.` followed by `nmos:1 vs. nmos:1:` and ` W circuit1: 1e-06   circuit2: 1.05e-06   (delta=4.88%, cutoff=1%)` exactly once (NG-PROP-01)

### Requirement: Symmetry resolution
`run resolve` (the default `run` option) SHALL do the following:
1. Converge as `run converge` does.
2. Verify. If the result is k > 0, attempt these resolvers in order. Each stage runs only while symmetries remain.
   a. **By property** (prints `Resolving symmetries by property value.`). Within each symmetric device class, each set of devices whose properties match SHALL become a class of its own. Such a new class keeps equally many devices from each circuit; the surplus devices stay in the original class.
   b. **By pin name** (prints `Resolving symmetries by pin name.`). Within each symmetric net class, a circuit-1 net and a circuit-2 net with equal names, where at least one of them is a port, SHALL together become a class of their own.
   c. **By net name** (prints `Resolving symmetries by net name.`). The same as (b) but without the port condition.
   d. **Arbitrary.** Repeatedly take the first symmetric class in class order (device classes before net classes). Its last circuit-1 vertex and its last circuit-2 vertex, in vertex order, SHALL together become a class of their own. Converge, and continue while symmetries remain and no mismatch appears.

After each of a–c, the engine SHALL re-partition, enable exhaustive mode, refine until convergence or a mismatch appears, and verify again.

**Stage (a) with pin-connection flags (R16-LVS-2).** With `netgen-compat` ON, stage (a) SHALL take as reference the first circuit-1 device of the class not yet grouped; the other circuit-1 devices join its set when their property values match (pin-connection flags are not compared), and circuit 2's devices join it in class order up to the first that does not match, where a circuit-2 device matches when its values match and each of its pins that carries a pin-connection flag (capability `lvs-property-matching`, "When properties are checked") agrees with the reference's pin. With `netgen-compat` OFF every matching device of each circuit joins the set, as stated in (a) (NG-PIN-08: with ON circuit 2's second resistor, on a dangling net, ends the set after the first, so stage (a) pairs the first resistors and no `Resolving symmetries by pin name.` follows; R16-LVS-2).

**Messages.** After resolution:
- On −1: `Netlists do not match.`
- On −2: `Netlists match uniquely with port errors.`, or `Netlists match uniquely with port and property errors.` followed by the property report
- Otherwise: `Netlists match uniquely` or `Netlists match with <k> symmetry|symmetries`, followed by `.` or ` with property errors.` (the latter followed by the property report)

With `netgen-compat` ON, the message SHALL be chosen from the last verification made before the arbitrary stage (d): stage d breaks the symmetries that remain, but its own result SHALL NOT change the message. A pair whose symmetries only stage d resolves therefore prints `Netlists match with <k> symmetry|symmetries`, with the `<k>` of that earlier verification, and then verifies as a unique match (`verify unique` returns 1) (NG-ALG-04). With `netgen-compat` OFF the message SHALL be chosen from the verification after stage d, so that pair prints `Netlists match uniquely.` (R6-16).
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:2502-2568, base/netcmp.c:6623-6877)

#### Scenario: Property stage stops at a flagged circuit-2 device
- **GIVEN** a cell `sub` with `R1 A Y 1k` and `R2 Y C 1k` (port C) in circuit 1 and `R1 A Y 1k` and `R2 Y n 1k` (n dangling) in circuit 2
- **WHEN** `run resolve` runs with `netgen-compat` ON
- **THEN** the log SHALL contain `Resolving symmetries by property value.` and SHALL NOT contain `Resolving symmetries by pin name.`, and with circuit 2's resistors in the other order it SHALL contain both (NG-PIN-08, NG-PIN-11; R16-LVS-2)

#### Scenario: Symmetry broken by pin name
- **GIVEN** a two-input cell whose input pins A and B are symmetric in topology, and both netlists name them A and B
- **WHEN** `run resolve` runs
- **THEN** A SHALL be paired with A and B with B, and the result SHALL be `Netlists match uniquely.`

#### Scenario: Symmetry message from before the arbitrary stage
- **GIVEN** `top` holds four identical inverter instances in parallel in both circuits, with `property parallel none`
- **WHEN** `lvs` compares `top`
- **THEN** the log SHALL contain `Resolving symmetries by property value.`, `Resolving symmetries by pin name.`, `Resolving symmetries by net name.` and `Netlists match with 1 symmetry.`, and the final result SHALL be `Final result: Circuits match uniquely.` followed by a line `.` (NG-ALG-04)

#### Scenario: Symmetry message after the arbitrary stage with netgen-compat OFF
- **GIVEN** `netgen-compat` OFF and the four parallel inverters of the previous scenario
- **WHEN** `lvs` compares `top`
- **THEN** the log SHALL contain `Netlists match uniquely.` and SHALL NOT contain `Netlists match with 1 symmetry.` (R6-16)

### Requirement: verify command
`verify [-list] [nodes|elements|properties|only|all|equivalent|unique]` SHALL report on the current partition. Options SHALL use unique-prefix matching.

**No partition exists.**
- `equivalent` and `unique` SHALL return −1.
- Other options SHALL print `Verify:  cell <c> has no elements and/or nodes.  Not checked.` or `Verify:  no current cell to verify.`

**Mismatch (−1).**
- With no option, `nodes`, or `all`: print the net mismatch report.
- With no option, `elements`, or `all`: print the device mismatch report.
- `equivalent` and `unique` SHALL return 0.
- Every other option, that is `only` and `properties`, SHALL print `Netlists do not match.` and `Port matching may fail to disambiguate symmetries.`; no option, `nodes`, `elements` and `all` SHALL NOT print these two lines.

**Port errors (−2).**
- `equivalent` SHALL return 1.
- `unique` SHALL return −2, or −4 when property errors exist.
- `only`, `all` and `properties` SHALL print `Circuits match uniquely with port errors.`

**Symmetries (k > 0).**
- `equivalent` SHALL return k.
- `unique` SHALL return 0.
- `only`, `all` and `properties` SHALL print `Circuits match with <k> symmetry|symmetries.` (console only; see Q-LVS-20).

**Unique (0).**
- `equivalent` and `unique` SHALL return 1, or −3 when property errors exist.
- `only`, `all` and `properties` SHALL print `Circuits match uniquely.` followed by `.` on its own line, or by `Property errors were found.` (see Q-LVS-21)
- `properties` SHALL also print the property report when there are property errors.

**`-list`.** With `-list`, keys `badnets` and `badelements` SHALL be appended to the structured result (capability `lvs-reports`).
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:2594-2775)

#### Scenario: Final unique result text
- **GIVEN** a unique match with no property errors
- **WHEN** `verify only` runs
- **THEN** the log SHALL receive `Circuits match uniquely.` and then a line containing only `.`

#### Scenario: Mismatch text only for only and properties
- **GIVEN** a pair whose verification result is −1
- **WHEN** `verify all` runs and then `verify only` runs
- **THEN** `verify all` SHALL print the net and device mismatch reports without `Netlists do not match.`, and `verify only` SHALL print `Netlists do not match.` and `Port matching may fail to disambiguate symmetries.`

### Requirement: Forced equivalences
`equate nodes <n1> <n2>` and `equate elements <e1> <e2>` SHALL force a net pair or a device pair to correspond. The two-name form refers to the current circuits; the four-name form takes `<valid_cellname> <name>` for each side.

**Effect.** The two vertices SHALL be split out of their class into a class of their own, and the rest of the class SHALL stay together. This SHALL succeed only when both vertices are in the same class.

**Messages and results.**
- Success: `Nodes <a> and <b> are equivalent.` or `Elements <a> and <b> are equivalent.`, with result 1.
- Failure: `Unable to equate nodes <a> and <b>.` or `Unable to equate elements <a> and <b>.`, with result 0.
- No current comparison: `Circuits not being compared, must specify netlists.`
- Same netlist: `Objects in the same netlist cannot be equated.`

**In a setup file.** While `lvs` evaluates its setup file, before the comparison graph is built, `equate nodes` (both forms) SHALL print `Cell has no nodes.` on stderr and `equate elements <e1> <e2>` (both forms) `Equate elements:  cell <e1> and/or <e2> has no elements.` on stderr; neither SHALL raise a Tcl error, so no `Error <setupfile>:<line>` line follows, and the run goes on (NG-ALG-08).
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:3061-3110, base/netcmp.c:7087-7210)

#### Scenario: Equate across classes fails
- **GIVEN** net `a` of circuit 1 and net `b` of circuit 2 are in different classes
- **WHEN** `equate nodes a b` is issued
- **THEN** the result SHALL be 0

#### Scenario: equate nodes and elements in a setup file
- **GIVEN** a setup file with the lines `equate nodes {top 0} a {top 1} a`, `equate nodes a a`, `equate elements {top 0} R1 {top 1} R1` and `equate elements R1 R1`
- **WHEN** `lvs` evaluates it
- **THEN** stderr SHALL show `Cell has no nodes.` twice and `Equate elements:  cell R1 and/or R1 has no elements.` twice, with no `Error input/setup.tcl:<line>` line, and the comparison SHALL run (NG-ALG-08)

### Requirement: Pseudo-random labels
Fresh labels SHALL be drawn from a deterministic pseudo-random generator, so that a given comparison always produces the same partition. Pin labels for a class SHALL be derived deterministically from the class identity, so that equal identities in both circuits give equal labels. Which generator netgen uses, and the exact label values, are not observable in results. Hefesto MAY use any generator that meets these determinism and equality properties (see Q-LVS-4).
Compatibility: informative
(netgen ref: base/netcmp.c:3018-3021, base/pdutils.c:39-114)

#### Scenario: Repeatable result
- **WHEN** the same comparison is run twice in one session after `restart`
- **THEN** the classification and every reported pairing SHALL be identical

### Requirement: Deterministic arbitrary pairing
Wherever netgen's choice between symmetric candidates depends on internal list order, Hefesto SHALL use a documented deterministic order. This covers arbitrary symmetry breaking and the order of report sections. The order SHALL be: within each class, circuit 1 vertices in instance order or increasing net number, and the same for circuit 2. The pairing SHALL be stable across platforms. Golden comparison of affected report sections SHALL be order-insensitive (decision X-1).
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Cross-platform pairing
- **WHEN** a circuit with four identical parallel inverters and parallel combination disabled is compared on Linux and on iPadOS
- **THEN** the arbitrary pairings reported SHALL be identical on both

### Requirement: Long-running comparisons
The comparison SHALL run on a background worker (capability `hefesto-architecture`). It SHALL be cancellable between refinement rounds. A cancelled refinement SHALL leave the partition consistent: reports can still be produced, and the result SHALL be marked cancelled. netgen, too, can be interrupted between rounds.
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Cancel
- **WHEN** the user cancels LVS during refinement of a large design
- **THEN** the run SHALL stop within one refinement round and report `cancelled` without crashing

### Requirement: Reset and stepping commands
These commands SHALL step through a comparison by hand:
- `iterate` SHALL perform one refinement round.
- `restart` SHALL merge all classes back into one device class and one net class, and redo the initial partition. It SHALL also forget the remembered property outcome and which pairs passed their property check, so the next verification checks every one-to-one device class again. It SHALL require an existing partition (`Need to initialize data structures first!`).
- `exhaustive [on|off]` SHALL set or report exhaustive mode, printing `Exhaustive subdivision ENABLED.` or `Exhaustive subdivision DISABLED.`
- `symmetries` SHALL list symmetric classes.
- `symmetry` SHALL print `Symmetry breaking method has been deprecated.`
- `summary [elements|nodes]` and `print [nodes|elements|queue] [legal|illegal]` SHALL print diagnostics.
- `print queue` SHALL return the pending compare queue, which is empty when the current pair is the last.
Compatibility: behavioral
(netgen ref: tcltk/tclnetgen.c:2294-2440, tcltk/tclnetgen.c:4236-4310, base/netcmp.c:4043-4123)

#### Scenario: Queue empty at top
- **WHEN** the top-level pair is being compared
- **THEN** `print queue` SHALL return an empty result

#### Scenario: restart forgets property results
- **GIVEN** a converged pair whose only nfet pair passed its property check
- **WHEN** `restart` runs, the circuits converge again and `verify unique` runs
- **THEN** the nfet pair SHALL be property-checked again

### Requirement: Single-threaded comparison per pair
Each cell pair SHALL be compared on one thread. The comparison state SHALL hold no process-global data, so that two pairs could be compared concurrently without sharing state. The report, the list result and the JSON file of a run SHALL be identical whatever the number of threads available to the process and on every supported platform.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5) (See Q-LVS-34, Q-LVS-4.)

#### Scenario: Repeated runs
- **GIVEN** a pair with symmetric nets that need arbitrary pairing
- **WHEN** the same comparison is run 100 times, on 1 and on 8 hardware threads
- **THEN** every `comp.out` and `comp.json` SHALL be byte-identical
