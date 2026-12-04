## MODIFIED Requirements

### Requirement: Net name map
Every DUT generation SHALL also produce a net-name map with one entry per SPICE node of the DUT netlist. Each entry has four fields:
- `layoutName`: the node's hierarchical layout name as computed by capability `simulation-ui-and-crossprobe`, Requirement "Hierarchical node names", relative to the DUT cell. Only that naming rule is used; it applies on every platform, including iPadOS
- `spiceName`: the node name as written in the netlist
- `simName`: the ngspice vector name of that node once it is instantiated as `Xdut`
- `point`: a hierarchical use path and a point on the node in the layout, from the netlister's name map

`layoutName` SHALL be computed by applying the naming rule at `point`, so that `layoutName` and `spiceName` always describe the same node, even when the two names differ. The map SHALL be searchable by `layoutName` and by `spiceName`.

`simName` SHALL be `xdut.` followed by the instance path and the local node name. The instance path is the sequence of subcircuit instance names, lowercased and each followed by `.`. All letters are lowercased, because ngspice lowercases names. A DUT port maps to the testbench node it is bound to, not to an `xdut.` name.

For each resistor network node created by an `rnode` record in mode `rc`, the map SHALL record the parent net's `layoutName` together with the rnode name, so that probes can reach individual network points.

As implemented (M9 R5):
- The netlister's map (Q-LVS-33 (a)) has one entry per net of each subcircuit section. The simulation map is built instance by instance from the DUT down: each net of a section gets one entry per instance of that section, its `point` use path prefixed with the use path of the instance (the use id is the call's name without its `X`, `|` read as `,`). A port of an instantiated subcircuit is the parent's node and gets no entry of its own; a `.global` name gets one entry, with `simName` the lowercased global name.
- An rnode is a node `<net>.<suffix>` of the same section that the netlister's map does not name, where `<suffix>` is one that `extresist` generates: `t`, `n` or `r` followed by decimal digits (a labelled net such as `bus.1` is no rnode); its entry carries the net's `layoutName` and `point`, and `rnode` holds its name.
- A `.global` net gets one entry, named by the global, however many sections write it (decision R5-2 (d), approved 2026-12-01).

As implemented (M9 R7, SIMLAYOUT), in both `magic-compat` modes:
- The netlister lists each `rnode` as a node of its own. A node `<net>.<suffix>` of a section that ends a `.res.ext` resistor of that section (the netlister's map lists those resistors) is an rnode of `<net>`, whether or not `extresist` killed `<net>`. When the map has an entry for `<net>`, its rnodes carry that entry's `layoutName` and `point`; when `extresist` killed `<net>` (no entry of its own), its rnodes carry the `layoutName` of the node at the first rnode's point and each keeps its own point.
- `layoutName` is computed on the right paint where several planes have paint at the point (a diffusion inside a well): on the tile type the netlister's map gives for the net (the `.ext` node's layer); for the rnodes of a killed net, whose `rnode` lines carry no layer, on the paint whose node also reaches the next two rnodes' points; else, as before, on the first plane's paint.
- The map also carries the segment geometry of the DUT subcircuit's `.res.ext` resistors (capability `simulation-ui-and-crossprobe`, Requirement "Data feed to 3D overlays"); the DUT text is not changed (no `w=`), so it stays the netlister's.
- An entry whose map entry has no layout point, or whose point the naming rule cannot name, keeps an empty `layoutName` (a probe then resolves it by connectivity, or not at all) and the job log gets the warning `SIM-DECK-020` naming the net.
- The map is bounded by Requirement "Deck limits".

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-6, Q-SIM-24, Q-LVS-33.)

#### Scenario: Netlist name differs from the layout name
- **GIVEN** an unlabelled node that the netlister writes as `top_5_7#` and whose hierarchical node name at its point is a transistor-terminal name
- **WHEN** the map is built
- **THEN** the entry with `spiceName` `top_5_7#` SHALL have the transistor-terminal name as `layoutName`

#### Scenario: Ports of a subcell instance
- **GIVEN** DUT cell `buf` with instances `inv_0` and `inv_1` of cell `inv` (ports `in`, `out`; internal net `mid`)
- **WHEN** the map is built
- **THEN** it SHALL have entries `xdut.xinv_0.mid` and `xdut.xinv_1.mid`, and no entry for `xdut.xinv_0.in`

#### Scenario: Rnodes in mode rc
- **GIVEN** a DUT netlisted in mode `rc` whose net `a` has network nodes `a.t0` and `a.n0`
- **WHEN** the map is built
- **THEN** it SHALL have entries with `rnode` `a.t0` and `a.n0`, each with the `layoutName` and point of `a`

#### Scenario: Rnodes of a net extresist killed
- **GIVEN** a DUT netlisted in mode `rc` whose net `out` `extresist` killed, leaving rnodes `out.t0` to `out.t3` that the netlister lists as nodes of their own
- **WHEN** the map is built
- **THEN** it SHALL have entries with `rnode` `out.t0` to `out.t3`, each with `layoutName` `out` and its own `rnode` point, and no entry with `spiceName` `out`

#### Scenario: Labelled net with a dot
- **GIVEN** a DUT netlisted in mode `rc` with nets `bus` and `bus.1`, whose network `extresist` split into `bus.1` (the name Magic keeps for one node) and the rnode `bus.1.t0`
- **WHEN** the map is built
- **THEN** `bus.1` SHALL be an entry of its own with an empty `rnode` and `layoutName` `bus.1`, and `bus.1.t0` SHALL be an rnode of `bus.1`, never of `bus`

#### Scenario: Node inside a well
- **GIVEN** a DUT whose rnode `out.t0` lies at a point on a pfet drain inside an n-well, and whose net `VDD` has its map point inside the same well
- **WHEN** the map is built
- **THEN** `out.t0` SHALL have `layoutName` `out` and `VDD` SHALL have `layoutName` `VDD`, never the name of the well's node

#### Scenario: Global net
- **GIVEN** a DUT `buf` with two instances of `inv`, whose section writes the `.global` net `VDD`
- **WHEN** the map is built
- **THEN** it SHALL have exactly one entry with `spiceName` `VDD`, with `simName` `vdd`

#### Scenario: Net the naming rule cannot name
- **GIVEN** a DUT net `B` whose netlister map entry has no layout point
- **WHEN** the map is built
- **THEN** the entry SHALL keep an empty `layoutName`, preparation SHALL go on, and the job log SHALL get the warning `SIM-DECK-020` naming `B` (decision R5-2 (e), approved 2026-12-01)

#### Scenario: Internal node of a subcell
- **GIVEN** DUT cell `buf` containing instance `inv_0` of cell `inv`, whose local net `mid` is not a port
- **WHEN** the map is built
- **THEN** the entry for layout name `inv_0/mid` SHALL have `simName` `xdut.xinv_0.mid`

#### Scenario: Port net
- **GIVEN** DUT port `A` bound to testbench node `in`
- **WHEN** the map is built
- **THEN** layout name `A` SHALL map to `simName` `in`

#### Scenario: Renamed node keeps its layout name
- **GIVEN** DUT cell `top` with distinct nets labelled `OUT` and `out`
- **WHEN** the map is built
- **THEN** the entry with `spiceName` `out__c1` SHALL have `layoutName` `out` and a point on the net labelled `out`

#### Scenario: Vector names of a two-instance layout DUT (SIM-NET-03)
- **GIVEN** cell `buf` with instances `inv_0` and `inv_1` of cell `inv`, netlisted with the forced settings and simulated with save mode `all`
- **WHEN** the vectors of the transient plot are listed
- **THEN** the internal node `mid` of each instance SHALL be `xdut.xinv_0.mid` and `xdut.xinv_1.mid` (path `xdut.x<use id>.<node>`), and the parent-level net that Magic names `inv_1/in` SHALL be `xdut.inv_1/in`
