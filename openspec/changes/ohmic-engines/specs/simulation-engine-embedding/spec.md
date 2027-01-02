# Spec Delta

## MODIFIED Requirements

### Requirement: Engine adapter boundary
Each simulation engine SHALL have exactly one adapter, and only that adapter SHALL include the engine's API header and call its API: one adapter for ngspice and one for ohmic. An adapter SHALL NOT use another engine's API. Every adapter SHALL implement the same engine interface, and a worker SHALL load one adapter, the one of its job's engine. The rest of the core SHALL see only Hefesto's own engine interface, which offers:
- load a deck (as lines of text)
- run, pause, resume and cancel
- query plots and vectors
- callbacks for output text, progress, streamed data points and state changes

Types of an engine SHALL NOT appear in that interface. An adapter SHALL copy every string, name and data array it receives from its engine into Hefesto-owned memory before the callback or API call returns. It SHALL give memory allocated by the engine back only through the engine's own functions, SHALL never free memory allocated by ngspice, and no engine SHALL be asked to free memory allocated by Hefesto. An error inside ohmic SHALL reach the core as a failed call or as a worker fault, and SHALL NOT unwind through the interface. Pointers returned by `ngGet_Vec_Info` SHALL be used only while vector reallocation is locked (`ngSpice_LockRealloc` / `ngSpice_UnlockRealloc`) or after the background thread has ended.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7) (ngspice ref: src/include/ngspice/sharedspice.h:95-110, src/include/ngspice/sharedspice.h:475-505)

#### Scenario: String lifetime
- **GIVEN** a `SendChar` callback delivering `Note: Starting dynamic gmin stepping`
- **WHEN** the callback returns
- **THEN** Hefesto's log SHALL still hold the full text, even though ngspice frees its buffer immediately afterwards

#### Scenario: Reading vectors during a run
- **GIVEN** a transient run that is still in progress
- **WHEN** the waveform viewer asks for the current points of `v(out)`
- **THEN** the adapter SHALL lock reallocation, copy the points, and unlock, without reading the vector's data pointer outside that window

#### Scenario: Worker with one adapter
- **GIVEN** a build with both engines
- **WHEN** a job runs in ohmic
- **THEN** its worker process SHALL have loaded ohmic's adapter and SHALL NOT have loaded ngspice or its adapter
