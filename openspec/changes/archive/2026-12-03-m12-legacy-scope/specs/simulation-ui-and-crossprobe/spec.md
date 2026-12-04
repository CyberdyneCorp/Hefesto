## ADDED Requirements

### Requirement: Hierarchical node names
The name of a layout node SHALL be computed as follows. The node is followed through the layout hierarchy with every subcell expanded, collecting all paint connected to the selected paint. In each cell where connected paint is found, a candidate name is formed:
- The cell is reached through the use path `u1/u2/.../uk/`. The instance ids are printed as the database prints them, including array subscripts such as `u[1,2]`. The top-level cell contributes no prefix.
- The local node name is the extractor's node name for the connected region of that cell (capability `extract-nodes-and-labels`). This is the region's preferred label text if the region is labeled. Otherwise it is the generated name of the form the extractor uses, for example `<cellname>_<x>_<y>#`.
- The candidate is `path + localname`.

The node's name is the best candidate under Requirement "Node name preference order".

After the search, if globals are on (the default) and the best name ends in `!`, the path prefix SHALL be stripped (only the text after the last `/` is kept) and the trailing `!` SHALL be removed.

Positional `@=` names (Magic's `getnode fast`) are never produced. This naming is used by Requirement "Probing a layout net" and by the net-name map of capability `simulation-netlist-preparation`, on every platform. The rule comes from Magic's `getnode`. Hefesto does not provide that command: it was removed with the IRSIM interface on 2026-12-03 (Q-LEGACY-152) and fails with UI-SCOPE-001 (capability `ui-command-dispatch`, "Commands of removed capabilities").

Compatibility: exact
(Magic ref: sim/SimExtract.c:723-846, sim/SimSelect.c:129-182, sim/SimDBstuff.c:780-800)

#### Scenario: Global name stripped
- **GIVEN** connected paint whose best name is `u1/u2/vdd!` and globals on
- **WHEN** the node is named
- **THEN** the name is `vdd`

#### Scenario: Node inside an instance
- **GIVEN** an unlabelled top cell and a labelled region `n1` inside instance `u1`, connected to the selected paint
- **WHEN** the node is named
- **THEN** the name is `u1/n1`

### Requirement: Node name preference order
Between two candidate names a and b, a SHALL be preferred iff the first applicable rule holds:
1. a starts with `@=` → a; else b starts with `@=` → b.
2. If globals are on: if both end in `!`, prefer fewer `/` characters, then shorter length, then the lexicographically GREATER string (`strcmp(a,b) > 0`); else the one ending in `!`.
3. A name not ending in `#` beats one ending in `#` (labels beat generated names).
4. Fewer `/` characters; then shorter length; then lexicographically greater (`strcmp(a,b) > 0`).
Lengths are measured excluding the final character (equivalent to full length comparison). The first candidate becomes best; later candidates replace it when preferred.

Compatibility: exact
(Magic ref: sim/SimDBstuff.c:431-540, sim/SimDBstuff.c:120-135)

#### Scenario: Fewer path components win
- **GIVEN** candidates `u1/net3` and `top_net`
- **WHEN** the preference is evaluated
- **THEN** `top_net` is chosen

#### Scenario: Lexicographic tie-break
- **GIVEN** candidates `u1/b` and `u1/a`
- **WHEN** the preference is evaluated
- **THEN** `u1/b` is chosen (greater string wins)

## MODIFIED Requirements

### Requirement: Probing a layout net
Selecting a net in the layout and choosing "probe" SHALL resolve the net to a simulation vector and add it as a trace. The selection names the node under the selected paint; this and the naming rule below apply on every platform, including iPadOS. Resolution SHALL work as follows:
1. Compute the selected node's hierarchical name relative to the root cell of the layout window, as specified by Requirement "Hierarchical node names", including the handling of global names. The positional `@=` names of Magic's `getnode fast` SHALL NOT be used, in both `magic-compat` modes. Each element of the use path SHALL exist; an instance or array element that does not exist, including an array element outside the array's index range, SHALL fail the probe with `no instance <element> in cell <cell>` (`SIM-PROBE-003`), without clamping or wrapping the index.
2. If the root cell is not the DUT cell of the selected job, fail with `Layout window shows <root>, but job simulated <dut>`.
3. Find the job's net-name map entry (capability `simulation-netlist-preparation`, Requirement "Net name map") whose `layoutName` equals that name. If there is none, find the entry whose layout point lies on the selected node, following the node's connectivity through the extracted hierarchy. Names SHALL NOT be compared in any other way: the netlist name chosen by the netlister and the hierarchical node name can differ (a case-collision rename, a node named by a transistor terminal, a different preferred label), and both resolve the same node. The entry gives `simName`. If no entry is found, the probe fails with `Net <name> is not in the netlist of this run`.
4. Find the vector whose name equals `simName` case-insensitively in the job's plot. If none, the probe fails with `Net <name> was not saved in this run`. Hefesto SHALL then offer to add `simName` to the testbench's saved vectors and run again.
5. If the job has no net-name map (raw deck or imported), compare the layout name, with `/` replaced by `.`, to vector names case-insensitively.

As implemented (M9 R7): where several planes have paint at the selected point (a diffusion inside a well), the selection carries the selected paint's type and the node is named on that paint; without a type, on the first plane's paint. A probe of a net `extresist` killed resolves to its first rnode entry (by rnode name).

Selecting paint that covers several nets SHALL probe each net.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (See Q-SIM-24, Q-LVS-33.)

#### Scenario: Probe an internal net
- **GIVEN** a completed job of DUT `buf` in mode `all`, and a layout window rooted at `buf`
- **WHEN** the user selects paint of net `mid` inside instance `inv_0` and probes it
- **THEN** a trace of vector `xdut.xinv_0.mid` SHALL be added

#### Scenario: Net not saved
- **GIVEN** a job in mode `default` that did not save `xdut.xinv_0.mid`
- **WHEN** the same net is probed
- **THEN** `Net inv_0/mid was not saved in this run` SHALL be shown, with the option to save it and run again

#### Scenario: Netlist name differs from the node name
- **GIVEN** DUT cell `top` with two distinct nets labelled `OUT` and `out`, so that the netlist renames the second one `out__c1` (Q-SIM-6), and an unlabelled node whose hierarchical name is the extractor's generated name `top_<x>_<y>#`, which differs from the netlist name of that node
- **WHEN** the user probes the net labelled `out` and then the unlabelled node
- **THEN** the first probe SHALL add the trace of the vector for `out__c1`, and the second SHALL add the trace of the vector for the netlist name of that node, both found through the net-name map

#### Scenario: Probe uses the normal node name
- **GIVEN** a completed job of DUT `inv`, a layout window rooted at `inv`, and an unlabelled node that is the drain of a transistor in `inv`
- **WHEN** the user selects that node's paint and probes it
- **THEN** the probe SHALL name the node with the extractor's generated name (Requirement "Hierarchical node names"), and not with an `@=d<x>,<y>` or `@=s<x>,<y>` name, in both `magic-compat` modes

#### Scenario: Array element outside the array
- **GIVEN** a layout window rooted at `top`, which holds an array `u` of cell `inv` with elements `u[0]` to `u[3]`
- **WHEN** a probe names the use path `u[5]/y`
- **THEN** the probe SHALL fail with `SIM-PROBE-003` `no instance u[5] in cell top`, and no trace SHALL be added

#### Scenario: Window rooted at another cell
- **GIVEN** a completed job of DUT `buf`, and a layout window rooted at `top`
- **WHEN** the user probes a net in that window
- **THEN** the probe SHALL fail with `SIM-PROBE-008` `Layout window shows top, but job simulated buf`, and no trace SHALL be added

#### Scenario: Probe of a raw deck's net
- **GIVEN** a completed job of a raw deck (no net-name map) that saved vector `v(inv_0.mid)`
- **WHEN** the user probes the net whose hierarchical name is `inv_0/mid`
- **THEN** the trace of `v(inv_0.mid)` SHALL be added (vector names compare case-insensitively, `simName` and `v(<simName>)` alike)

#### Scenario: Probe of an instance node (SIM-UI-04)
- **GIVEN** cell `buf` simulated with save mode `all` or `default`
- **WHEN** `inv_0/mid` is probed
- **THEN** the vector SHALL be `v(xdut.xinv_0.mid)`

### Requirement: Operating-point annotation
After an `op` analysis, or at cursor A of a transient or DC plot, Hefesto SHALL be able to annotate the layout with each mapped net's voltage. Each value is drawn as a temporary label on the net in the form `<value><prefix>V` with 3 significant digits, for example `1.20V` or `650mV`. Annotations SHALL NOT be stored in the cell, SHALL NOT be written to any file, and SHALL NOT affect extraction or DRC. They SHALL be removed by clearing them or when the job is closed. This takes the place of the `RSIM=` temporary labels of Magic's IRSIM interface, which Hefesto does not provide (removed from scope on 2026-12-03, Q-LEGACY-149).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Annotate divider
- **GIVEN** an op result with `v(out)` = 1.2 V, and `out` mapped to layout net `Y`
- **WHEN** operating-point annotation is turned on
- **THEN** a temporary label `1.20V` SHALL appear on net `Y`, and saving the cell SHALL write no such label

#### Scenario: Microvolt label
- **GIVEN** an op result with a mapped net at 1 µV
- **WHEN** operating-point annotation is turned on
- **THEN** the label SHALL read `1.00uV`, with the ASCII `u` for micro, and SHALL be a view-only record, never a label of the cell (decision R5-3 (f), approved 2026-12-01)

#### Scenario: Label of a net extresist killed
- **GIVEN** an op result of a DUT in mode `rc` whose net `out` `extresist` killed, with rnodes `out.t0` at 1.0 V and `out.t1` at 0.9 V
- **WHEN** operating-point annotation is turned on
- **THEN** net `out` SHALL get one label, `1.00V`, the value of its first rnode `out.t0` (M9 R7)

### Requirement: Probe names without length limits
The hierarchical node names that probes use (Requirement "Probing a layout net") SHALL be computed without any fixed-size buffer, on every platform and in both `magic-compat` modes, whatever the hierarchy depth or label length. The naming function SHALL be available on every platform; it does not depend on any simulator interface.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7, docs/decisions/cross-cutting.md#X-2) (See Q-SIM-24.)

#### Scenario: Deep hierarchy
- **GIVEN** a layout DUT whose probed net is 12 levels deep, with a hierarchical name of 600 bytes
- **WHEN** the user probes the net after a run that saved it
- **THEN** the full 600-byte name SHALL be resolved through the net name map, and the trace SHALL be added
