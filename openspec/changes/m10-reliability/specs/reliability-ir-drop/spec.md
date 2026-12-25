## MODIFIED Requirements

### Requirement: Power-grid network extraction
For each supply net, Hefesto SHALL build the *analysis network* with the network construction of capability `extresist-network`, configured as follows:
- the net is processed regardless of the lumped-resistance and delay cutoffs
- simplification, Elmore pruning, and lumped and `.res.ext` output are all off
- every tile resistor and contact resistor is kept, with its layer type, its width field (the tile width across the current direction, in internal units) and, for contacts, its cut counts nx·ny
- every resistor also keeps its source rectangle in the analysed cell's coordinates: the tile it was built from for a wire resistor, the contact rectangle for a contact resistor (Q-RELIABILITY-13)

The source rectangle is recorded only for analysis networks; `extresist` command output (`.res.ext`, lumped values, messages) SHALL be unchanged by it. The network SHALL be held in memory and SHALL NOT change the user's `extresist` settings or files. Resistances SHALL be converted from the single-precision mΩ values of the network to double-precision Ω by `R = (double)r_mΩ / 1000`. Coordinates SHALL be converted to µm with the cell's scale.

Load attachment points are the network nodes of the device terminals on the net, found by device annotation (capability `extresist-network`, Requirement "Device annotation"). For a subcell treated as a black box, they are the subcell's port locations instead (Q-RELIABILITY-7).

A network SHALL be cached by (cell, net, the cell's modification stamp, the extract style). An edit to the cell SHALL make its cached networks and every run built on them stale.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21) (See Q-RELIABILITY-6, Q-RELIABILITY-13.)

#### Scenario: Reduction disabled
- **GIVEN** a VPWR strap of three abutting metal1 tiles, which `extresist` with simplification on would merge into one resistor
- **WHEN** the analysis network is built
- **THEN** it SHALL contain one resistor per tile, each with its own width

#### Scenario: Resistor rectangles recorded
- **GIVEN** a VPWR metal1 strap of two abutting tiles (0, 0)–(4, 1) and (4, 0)–(8, 1) µm
- **WHEN** the analysis network is built
- **THEN** its two wire resistors SHALL carry the rectangles (0, 0)–(4, 1) and (4, 0)–(8, 1)
- **AND** an `extresist` run of the same net SHALL write the same `.res.ext` as before this requirement

### Requirement: Load current sources
A run SHALL take its load currents from exactly one of these sources:

| Source | Description |
|---|---|
| `sim` | A stored simulation job of the analysed cell (capability `simulation-analyses-and-results`). For each device terminal attached to a supply net, the terminal-current vector of that device, named by the PDK's device-current map. The job must have saved those vectors: mode `all+currents`, explicit saves, or the "save currents" option, which saves exactly the vectors the map names. |
| `cosim` | A stored job whose DUT netlist contained the analysis networks of the supply nets, as the resistive part of parasitic mode `rc`. Node voltages are read directly from the job, and no grid solve is done. |
| `estimate` | A total current per supply, in A, distributed over the load attachment points: MOSFETs by the ratio of their W to the total W on that net, and other devices equally |
| `table` | A CSV file `device,current_A` with one row per device instance name, mapped through the net-name map |

**Device-current map** (Q-RELIABILITY-15). Each PDK store entry MAY hold `hefesto/reliability/device-currents.json`, which maps each device model name to the instance path of the current-carrying element inside the PDK's wrapper subcircuit, and each terminal to the simulator vector that gives its current and the sign convention. Hefesto SHALL bundle the map for sky130A, sky130B, sg13g2 and gf180mcuA–D, checked in CI against the reference simulator. A device whose model is not in the map SHALL be treated as having no saved current.

**Preparing a co-simulation** (Q-RELIABILITY-16). `irdrop -source cosim -prepare` SHALL take the base job's testbench, write the DUT netlist with each supply net replaced by its analysis network (one `R` card per resistor between nodes named `<net>.g<k>`, `k` the node's index in canonical order, with the load attachment points connected to the device terminals), add net-name map entries for those nodes, and submit the job through the simulation job manager. The job is stored like any other and SHALL be usable by later IR runs and by EM runs of the same cell.

For `sim`, missing current vectors SHALL fail the run with `REL-IR-004`, listing up to 20 device names and the total count. Sign convention: a load current is positive when it flows from the grid into the device. That is the conventional supply current on power nets, and the return current on ground nets is negative. Results from `estimate` and `table` SHALL be marked `estimated` in every report and view.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-7) (See Q-RELIABILITY-8, Q-RELIABILITY-15, Q-RELIABILITY-16.)

#### Scenario: Missing currents
- **GIVEN** a job run with mode `all` (no device currents)
- **WHEN** a `sim`-sourced IR-drop run uses it
- **THEN** the run SHALL fail with `REL-IR-004` and the hint `enable "save currents" and run again`

#### Scenario: Currents of a wrapped PDK device
- **GIVEN** a sky130A cell whose transistors are instances of the PDK's `sky130_fd_pr__nfet_01v8` wrapper, and a transient job run with "save currents"
- **WHEN** a `sim`-sourced IR-drop run reads the load currents
- **THEN** each transistor's source and drain currents SHALL be read from the vectors the sky130A device-current map names, and the run SHALL not fail with `REL-IR-004`

#### Scenario: Prepared co-simulation
- **GIVEN** a completed transient job `j7` of cell `core` and supplies VDD and VSS
- **WHEN** `irdrop -source cosim -prepare -job j7` runs
- **THEN** a new job SHALL be submitted whose DUT netlist has the `R` cards of the VDD and VSS analysis networks between nodes named `VDD.g<k>` and `VSS.g<k>`, and the IR run SHALL read its node voltages when the job completes

### Requirement: Grid solver
The grid SHALL be solved by nodal analysis as follows:
1. **Merging.** Merge the end nodes of every resistor with R = 0 (union-find). A resistor with R < 0 or a non-finite value SHALL fail the run with `REL-IR-002`.
2. **Sources.** A source with R_s = 0 fixes its node at V_nom; such nodes are eliminated. A source with R_s > 0 adds a conductance 1/R_s from the node to an ideal V_nom.
3. **Floating parts.** A connected component with no source is floating. Its nodes SHALL be excluded, and reported with `warning` `REL-IR-003`, giving the node count, the total load current in the component, and a bounding box.
4. **Assembly.** Build the matrix in a canonical order: node indices sorted by node name in code-point order, and entries summed in the order of resistors sorted by (smaller index, larger index, resistance).
5. **Solve.** The reduced matrix is symmetric positive definite. The default method is sparse Cholesky with an approximate-minimum-degree ordering. When the estimated factor memory exceeds the analysis memory budget, the method is conjugate gradients with an incomplete-Cholesky preconditioner, stopped when ‖r‖₂ ≤ 1e-10 · ‖b‖₂. Not converging within 10·n iterations SHALL fail with `REL-IR-005`.

Results SHALL be bit-identical between runs and between thread counts on the same platform and build. Between platforms, they SHALL agree within a relative 1e-9 of the largest drop. Hefesto SHALL NOT shell out to an external program.

**Implementation** (D-39, Q-RELIABILITY-9, Q-RELIABILITY-20). The solver SHALL use Eigen 3.4.0, unmodified, compiled with `EIGEN_MPL2_ONLY` so that only MPL-2.0 code can be included, and with `EIGEN_DONT_PARALLELIZE`; the factorisation and the iterations SHALL run on one thread. A step whose Eigen module does not compile in that mode SHALL be implemented by Hefesto instead (a simplicial Cholesky, with Hefesto's own minimum-degree ordering if Eigen's does not compile).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-9, docs/decisions/audit/DECISIONS.md#D-39) (See Q-RELIABILITY-9, Q-RELIABILITY-20.)

#### Scenario: Floating island
- **GIVEN** a VPWR metal2 strap that is not connected to any source, and carries two loads of 1 mA
- **WHEN** a static run solves VPWR
- **THEN** `REL-IR-003` SHALL report the island with its two loads and 2 mA, and its nodes SHALL have no drop value

#### Scenario: Source resistance
- **GIVEN** the two-node ladder above, with R_s = 0.5 Ω at node 0
- **WHEN** it is solved
- **THEN** V(0) = 1.8 − 0.5·0.02 = 1.790 V and ΔV(2) = 40 mV

#### Scenario: Only MPL-2.0 code
- **WHEN** the solver is built
- **THEN** every Eigen header it includes SHALL compile with `EIGEN_MPL2_ONLY` defined

### Requirement: Reliability run storage
Every IR-drop or EM run SHALL be stored in the project, in `reliability/<run-id>/`. `<run-id>` is `<yyyymmdd-hhmmss>-<cell>-<kind>`, where kind is `irdrop` or `em` (Q-RELIABILITY-17):
- the time is the run's start time in UTC
- `<cell>` is the cell name with every byte outside `[A-Za-z0-9_.-]` written as `%XX` (upper-case hexadecimal)
- when that folder already exists, the id gets the suffix `-2`, `-3`, … (the first free one)

The folder SHALL contain:

| File | Content |
|---|---|
| `run.json` | id, kind, cell, staleness record, extract style, PDK and version, EM rule source (for EM), supplies or nets, current source and job id, window, temperature, options, solver method, Hefesto version, platform, start and finish times (ISO 8601, UTC), `estimated` flag, and `stale` flag |
| `irdrop-nodes.csv` | IR runs: `net,node,x_um,y_um,layer,drop_V,time_s`, one row per non-floating node |
| `irdrop-devices.csv` | IR runs: `net,device,node,drop_V,budget_V,violation` |
| `em-items.csv` | EM runs: defined in capability `reliability-em-check` |
| `geometry.csv` | IR and EM runs: `net,item,kind,layer,x1_um,y1_um,x2_um,y2_um,node_a,node_b`, one row per resistor of the analysis networks (`item` as in `em-items.csv`, `kind` `wire` or `cut`, the source rectangle of Requirement "Power-grid network extraction"), sorted by net, then item index. Views read the geometry from this file and never rebuild networks (Q-RELIABILITY-27). |

CSV files SHALL use `,` separators, `\n` line ends, a header row, numbers in C `%.6e` format, coordinates in `%.4f`, and rows sorted as the requirement that defines each file says. `irdrop-nodes.csv` is sorted by drop descending, then net, then node, by code point. If the project folder is not writable, runs SHALL be stored in app storage, and the user SHALL be told where.

**Staleness record** (Q-RELIABILITY-18). `run.json` SHALL record the SHA-256 of each saved cell file of the analysed hierarchy (in cell-name code-point order), the extract style, the job id and the digest of its result, the SHA-256 of the effective EM rule file (EM runs) and the SHA-256 of the setup file. A run SHALL be marked stale when any of these differs from the current state, or when a cell of the analysed hierarchy has unsaved edits in the session.

**Setup file** (Q-RELIABILITY-19). The supplies (net, polarity, V_nom, source points, R_s), budgets, decoupling capacitances, window, method and EM temperature chosen for a cell SHALL be kept in `reliability/setup/<cell>.json` in the project (`<cell>` escaped as above), as JSON with sorted keys, two-space indentation and `\n` line ends. The `irdrop` and `emcheck` commands SHALL take their defaults from it; command options override it.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21) (See Q-RELIABILITY-17, Q-RELIABILITY-18, Q-RELIABILITY-19.)

#### Scenario: Stored IR run
- **WHEN** a static IR run of cell `core` starts at 2026-11-06 14:30:00 UTC
- **THEN** `reliability/20261106-143000-core-irdrop/` SHALL contain `run.json`, `irdrop-nodes.csv` and `irdrop-devices.csv`

#### Scenario: Two runs in the same second
- **GIVEN** the folder `reliability/20261106-143000-core-irdrop/` exists
- **WHEN** another static IR run of `core` starts in the same second
- **THEN** it SHALL be stored in `reliability/20261106-143000-core-irdrop-2/`

#### Scenario: Stale after an edit and a save
- **GIVEN** an IR run of `core` that is not stale
- **WHEN** `core` is edited and saved
- **THEN** the run SHALL be reported stale, also after Hefesto restarts

### Requirement: Performance and memory
On the reference desktop of capability `hefesto-performance`, a static solve of a grid with 1 000 000 nodes and 2 000 000 resistors SHALL complete within 10 s and within 4 GiB of additional memory. This excludes network extraction.

Building the analysis networks of supply nets with 1 000 000 tiles in total SHALL complete within 30 s and within 4 GiB of additional memory on the same machine (Q-RELIABILITY-29). The CI runner SHALL gate both at 3 times its recorded baseline.

Before factorizing, the solver SHALL estimate the memory it needs, and compare it with the analysis memory budget. The budget defaults to 50 % of physical memory on desktop, and on iPadOS to 1.5 GiB, so that the 3 GB resident bound of `hefesto-performance` holds. If even the iterative method's estimate exceeds the budget, the run SHALL fail with `REL-IR-020`, giving the estimate and the budget, before allocating. Runs SHALL be available on iPadOS, subject to this budget.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21, docs/decisions/product.md#P-13) (See Q-RELIABILITY-29.)

#### Scenario: Too large for iPad
- **GIVEN** an iPad with the default budget, and a grid whose iterative-solver estimate is 2.4 GiB
- **WHEN** an IR run starts
- **THEN** it SHALL fail with `REL-IR-020` before any large allocation, and Hefesto SHALL keep running

#### Scenario: Supply network construction
- **GIVEN** a cell whose VDD and VSS nets have 1 000 000 tiles in total
- **WHEN** an IR run builds their analysis networks on the reference desktop
- **THEN** construction SHALL finish within 30 s

## ADDED Requirements

### Requirement: Reliability input limits
Rule files, device-current maps, current tables, setup files, review notes and stored run files SHALL be treated as untrusted input. In both `magic-compat` modes, Hefesto SHALL apply these limits (Q-RELIABILITY-22):

| Input | Limit |
|---|---|
| EM rule file | 1 MiB, 4 096 rules |
| Device-current map | 1 MiB |
| Current table CSV | 64 MiB, 1 000 000 rows |
| Setup file | 1 MiB |
| `review.json` | 16 MiB |
| Analysis network per run | 2^25 nodes and 2^25 resistors |
| Dynamic run | 1 000 000 time points |
| A stored run file read back for a view | 2^22 rows |

Reaching a limit SHALL produce a diagnostic that names the input, the limit and its value, and nothing past the limit SHALL be read. A run that reaches the network or time-point limit SHALL fail before solving.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21) (See Q-RELIABILITY-22.)

#### Scenario: Oversized current table
- **GIVEN** a current table with 1 000 001 data rows
- **WHEN** an IR run with `-source table` reads it
- **THEN** the run SHALL fail with a diagnostic naming the table, the 1 000 000-row limit, and no load current SHALL be applied
