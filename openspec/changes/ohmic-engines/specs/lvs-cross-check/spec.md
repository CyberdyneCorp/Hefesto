# Spec Delta

## Purpose
Defines an independent check of Hefesto's LVS: the same comparisons run through a second LVS program, ohmic, and each difference in the verdict is found, explained and recorded. It also collects the evidence for a later decision on ohmic as Hefesto's LVS engine.

## ADDED Requirements

### Requirement: Comparison of the verdicts
CI SHALL run a fixed set of comparisons through Hefesto's LVS and through a pinned version of ohmic, and compare the verdicts. The set SHALL hold:
- the LVS golden cases whose inputs are two SPICE or CDL netlists;
- the cells of the Desktop Beta flow for sky130, gf180mcu and sg13g2, as extracted by Hefesto, against their schematic netlists;
- copies of these cells with one planted fault each: an open net, a short, exchanged pins, a wrong device size and a missing device.

Each program's answer SHALL be one of `match`, `mismatch` or `no verdict`. A device refused by ohmic, an error and a timeout are `no verdict`, and SHALL NOT count as agreement. A comparison that differs in the sizes of devices only SHALL count as `mismatch` for both programs.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Both find the planted short
- **GIVEN** an extracted inverter in which `a` and `y` are shorted
- **WHEN** the cross-check runs
- **THEN** both programs SHALL answer `mismatch`, and the comparison SHALL count as agreement

#### Scenario: Refused device
- **GIVEN** a layout netlist with a device that ohmic does not know
- **WHEN** the cross-check runs
- **THEN** ohmic's answer SHALL be `no verdict`, and the comparison SHALL NOT count as agreement

### Requirement: Reviewed differences
Each comparison without agreement SHALL have an entry in a reviewed list with the expected answers of both programs, a reason, and which program is right in the physical sense, or that this is open. CI SHALL fail when a comparison without an entry has no agreement, when the answers differ from those of its entry, or when an entry's comparison agrees.

A planted fault for which Hefesto answers `match` SHALL fail CI, and no entry SHALL excuse it.

The cross-check SHALL report the number of comparisons in each class, and SHALL fail when fewer comparisons ran than the recorded number, so that lost inputs are not taken for success.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: New difference
- **GIVEN** a comparison without an entry for which both programs answered `match`
- **WHEN** a change makes Hefesto answer `mismatch`
- **THEN** CI SHALL fail, name the comparison, and keep both reports

#### Scenario: Missing PDK data
- **GIVEN** a runner without the sky130 data
- **WHEN** the cross-check runs
- **THEN** it SHALL fail because fewer comparisons ran than recorded

### Requirement: Inputs left unchanged
The cross-check SHALL give both programs the same circuits. It MAY adapt a copy of an input to the syntax of ohmic, such as the title line that ohmic expects, and SHALL NOT change devices, connections, sizes or names. Where a case has a netgen setup file, the cross-check SHALL either translate it completely into ohmic's rules or mark the case as not comparable with a reason. It SHALL NOT ignore a statement that it cannot translate. For the PDK cells Hefesto SHALL read the PDK's own netgen setup file, and ohmic's built-in knowledge of the devices of that process SHALL stand in its place.

Golden references SHALL NOT be changed by the cross-check.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Setup statement without a counterpart
- **GIVEN** a golden case whose setup file exchanges the pins of a black-box cell
- **WHEN** ohmic has no rule for it
- **THEN** the case SHALL be listed as not comparable, with that reason

### Requirement: Cross-check is not part of the product
No Hefesto product binary SHALL start, link or contain ohmic's LVS because of this capability. The `lvs` command, its reports and its verdicts SHALL NOT change.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Release without ohmic
- **GIVEN** a host without ohmic
- **WHEN** the user runs `lvs` in a release build
- **THEN** the comparison SHALL run as before, and no message SHALL mention ohmic
