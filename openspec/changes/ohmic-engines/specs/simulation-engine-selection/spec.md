# Spec Delta

## Purpose
Defines which simulation engine runs a Hefesto simulation job: how the user chooses it, how each result records it, what happens when an engine cannot run a deck, and the evidence needed before the default engine changes.

## ADDED Requirements

### Requirement: Choice of the simulation engine
Hefesto SHALL let the user choose the simulation engine, `ngspice` or `ohmic`, in two places: a default engine setting, and an optional engine of each testbench, saved with the testbench. The engine of a testbench SHALL win over the setting. A testbench without an engine, including every testbench written before this requirement, SHALL use the setting and SHALL be saved without one. All points of one run set SHALL use the same engine, chosen when the run set starts.

An engine that the installed build does not contain SHALL be shown as unavailable and SHALL NOT be selectable. A testbench that names such an engine SHALL open and keep the name, and its jobs SHALL fail before they start with a diagnostic that names the missing engine.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Testbench wins over the setting
- **GIVEN** the default engine `ngspice` and a testbench with the engine `ohmic`
- **WHEN** the testbench is run
- **THEN** its job SHALL run in ohmic

#### Scenario: Older testbench
- **GIVEN** a testbench file written by a Hefesto release without engine selection
- **WHEN** it is opened, run and saved without an engine choice
- **THEN** it SHALL run with the default engine, and the saved file SHALL name no engine

#### Scenario: Engine not in the build
- **GIVEN** a build without ohmic and a testbench with the engine `ohmic`
- **WHEN** the testbench is run
- **THEN** the job SHALL fail before it starts, the diagnostic SHALL name `ohmic`, and no other engine SHALL run the deck

### Requirement: No change of engine without the user
Hefesto SHALL NOT run a job in another engine than the chosen one. When the chosen engine cannot run a deck, for example because it lacks a model, a statement or an analysis, the job SHALL fail with the engine's own message and the deck line where the engine gives one. The diagnostic SHALL name the engine.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Compiled model without its source
- **GIVEN** a testbench with the engine `ohmic` whose models exist only as compiled `.osdi` files
- **WHEN** it is run
- **THEN** the job SHALL fail, the diagnostic SHALL name ohmic and the missing model, and ngspice SHALL NOT be started

### Requirement: Engine recorded with each result
Every stored result SHALL record the name and the version of the engine that made it. The result views and every result export that carries metadata SHALL show both. A comparison of results from different engines, or from different versions of one engine, SHALL say so.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Two engines in one comparison
- **GIVEN** a stored result of ngspice and one of ohmic for the same testbench
- **WHEN** both waveforms are shown in one plot
- **THEN** the legend SHALL name the engine of each

### Requirement: Same job behaviour for every engine
Progress, cancellation, crash containment, worker confinement, result budgets and the stored result format SHALL be the same for every engine, as capabilities `simulation-engine-embedding` and `simulation-analyses-and-results` specify them. Where an engine cannot send points while an analysis runs, the waveform viewer SHALL show that live data is not available for it, and the final result SHALL be complete.

Results SHALL use the same vector names for the same signals, so that saved plots, measurements and probes work with each engine. A vector that an engine does not provide SHALL be reported as missing, and SHALL NOT be replaced with zeros.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Cancel in ohmic
- **GIVEN** a long transient that runs in ohmic
- **WHEN** the user cancels it
- **THEN** the job SHALL end as `cancelled` within the time limit that applies to ngspice, and the rows computed so far SHALL be kept as its partial result

#### Scenario: ohmic crashes
- **GIVEN** a deck that makes ohmic end its process
- **WHEN** the job runs on Linux
- **THEN** the job SHALL be `failed` with `simulation engine terminated`, the editor SHALL go on, and the next job SHALL run in a new worker

#### Scenario: Probe of a layout node
- **GIVEN** a post-layout testbench that saves `v(out)` and was last run with ngspice
- **WHEN** it is run with ohmic
- **THEN** the saved plot and the layout probe of `out` SHALL show the new result without a change to the testbench

### Requirement: Parity record
CI SHALL replay the SIM and SIMADV golden cases with ohmic and compare them with the same references and tolerances as for ngspice. Every case SHALL end in one of these classes: agrees, differs, cannot run, or not applicable. Each case that does not agree SHALL have an entry in a reviewed list, with a reason and, where ohmic lacks something, a link to its issue. A case without an entry that stops agreeing SHALL fail CI, and so SHALL an entry for a case that agrees.

The references SHALL NOT be changed to make ohmic agree.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: New difference
- **GIVEN** a golden case that agreed with ohmic
- **WHEN** an update of ohmic moves one of its values out of the tolerance
- **THEN** CI SHALL fail and name the case, the value and both engines' results

#### Scenario: Difference that is gone
- **GIVEN** an entry of the reviewed list whose case agrees since an update of ohmic
- **WHEN** CI runs
- **THEN** it SHALL fail until the entry is removed

### Requirement: Change of the default engine
The default engine SHALL be `ngspice` until the user approves another one in a recorded decision. The decision SHALL cite a parity record of the release in question in which:
- no golden case that applies to the platform is in the class "cannot run";
- each case in the class "differs" has an approved reason;
- the sky130, gf180mcu and sg13g2 flows of the Desktop Beta pass with the new engine;
- the median job time on each `sim-bench` deck is not above that of the present default.

After a change, existing testbenches that name an engine SHALL keep it.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: No decision
- **GIVEN** a parity record without any difference and no recorded decision
- **WHEN** a release is built
- **THEN** its default engine SHALL be `ngspice`
