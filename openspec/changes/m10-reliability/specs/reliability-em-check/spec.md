## MODIFIED Requirements

### Requirement: Branch current sources
Each net SHALL take its branch currents (time series or constants, A, positive from end node a to end node b) from one of these sources:

| Source | Applies to | Definition |
|---|---|---|
| `irdrop` | supply nets | The branch currents of a completed IR-drop run (capability `reliability-ir-drop`, Requirement "Branch currents") |
| `cosim` | any net | A stored job whose DUT netlist contained the net's analysis network; I = (V(a) − V(b)) / R from the job's node vectors, as capability `simulation-ui-and-crossprobe`, Requirement "Data feed to 3D overlays", specifies |
| `redistribute` | signal nets | See below |

**Default for signal nets** (Q-RELIABILITY-10). A signal net SHALL use `cosim` when a completed, non-stale job of the analysed cell exists whose deck holds the net's analysis network and saved its node voltages; otherwise it SHALL use `redistribute`. The source used is recorded per net in `run.json` and in the `source` column of `em-items.csv`.

**Redistribution.** At each time sample t of a job that saved device currents and the net's voltage vector:
1. Each device-terminal node gets the terminal current flowing into the net, which is the negative of the current into the device.
2. Each node n gets −C_n · dV/dt, where C_n is the node capacitance of the network, and dV/dt is the central difference of the net's voltage vector (one-sided at the window ends).
3. The resulting Laplacian system is solved with the network's origin node grounded. Only branch currents are used.

If the injections at time t do not sum to zero, the imbalance is assigned to the origin node. When that imbalance exceeds 1 % of the largest injection magnitude at t, it SHALL be reported once per net as `warning` `REL-EM-004`. Results from `redistribute` SHALL be marked `approximate` (Q-RELIABILITY-10).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21)

#### Scenario: Charging current through a wire
- **GIVEN** a signal net with nodes A (driver terminal, C_A = 0) and B (C_B = 10 fF), joined by a 10 Ω resistor A→B, with the net voltage rising at 1 V/ns at time t
- **AND** a driver terminal current into the net of 10 µA at t
- **WHEN** the branch current is redistributed at t
- **THEN** the A→B resistor SHALL carry 10 µA, and no imbalance warning SHALL be raised

#### Scenario: Co-simulation preferred for a signal net
- **GIVEN** a cell with a completed, non-stale co-simulation job whose deck holds the analysis network of net `clk`
- **WHEN** `emcheck -net clk` runs without `-source`
- **THEN** net `clk` SHALL use source `cosim`, and its rows SHALL not be marked `approximate`

### Requirement: The emcheck command
The command API SHALL provide:

```
emcheck [-net <name>]... [-supplies] [-all] [-source irdrop|cosim|redistribute]
        [-run <irdrop-run-id>] [-job <job-id>] [-window <t1> <t2>]
        [-temp <C>] [-warn <ratio>] [-cell <name>]
```

The defaults are:
- the nets: `-supplies`
- `-source`: `irdrop` for supply nets; for other nets, `cosim` when a co-simulation job holding the net's analysis network exists, else `redistribute` (Requirement "Branch current sources")
- `-run`: the newest non-stale IR run of the cell
- `-job`: the newest completed job of the cell
- `-temp`: from the rule file
- `-warn`: 0.8

Values not given on the command line SHALL be taken from the cell's setup file when it has them (capability `reliability-ir-drop`, Requirement "Reliability run storage"). It SHALL run in the background, report progress, and be cancellable. It SHALL return the run id, and SHALL be available in `hefesto-cli`. The CLI exits 0 when the run completes; with `--fail-on-violation`, it exits 1 if any item is `fail`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/cross-cutting.md#X-6)

#### Scenario: No rules
- **GIVEN** a sky130A design with no EM rule file
- **WHEN** `emcheck -supplies` runs
- **THEN** the run SHALL complete with every item `unchecked`, and `REL-EMR-020` SHALL be reported

#### Scenario: Setup file supplies the temperature
- **GIVEN** a cell whose setup file sets the EM temperature to 85 °C
- **WHEN** `emcheck -supplies` runs without `-temp`
- **THEN** the run SHALL use 85 °C, and `run.json` SHALL record it
