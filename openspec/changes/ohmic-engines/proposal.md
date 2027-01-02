# Proposal: ohmic as simulation engine and LVS cross-check

> **Status: approved 2027-01-01.** The user set the direction (ohmic becomes Hefesto's simulation and LVS engine "at some point") and approved decisions D1 to D4 and D6 of design.md as recommended. D5 is answered: ohmic's LVS was written without netgen's source, and netgen was used only to validate it (Q-LVS-39).

## Why

Hefesto embeds ngspice and has its own netgen-compatible LVS. [ohmic](https://github.com/CyberdyneCorp/ohmic) now does both jobs, under MIT or Apache-2.0, as a library with a C interface. Measured on 2027-01-01 with ohmic 0.4.0:

| | Result |
|---|---|
| Simulation values | 134 of the 138 SIM and SIMADV decks with comparable values agree with ngspice within 1 %. Three of the other four draw random numbers. The reference values of these decks came from ngspice 45.2, not from the pinned 47. |
| Simulation time | sky130 inverter 0.39 s (ngspice 47: 1.54 s); chain of 1 000 sky130 stages 8.2 s (19.1 s) |
| LVS verdicts | 73 of 99 comparable LVS golden cases give netgen's verdict. Many of the others depend on a netgen setup file, which ohmic does not read. |
| LVS time | 50 000 flat devices 0.36 s (Hefesto: 10.3 s); 1 000 000 devices in repeated blocks 5.1 s (Hefesto: 0.04 s) |

The simulation result is good enough to offer ohmic as an engine. The LVS result is good enough for a second opinion, not yet for a replacement. This change does these two steps, and builds the evidence on which the later switches are decided.

## What Changes

- **LVS cross-check in CI.** Each comparison of a fixed set runs through Hefesto's LVS and through a pinned ohmic. A verdict that differs and is not on the reviewed list fails the job.
- **Selectable simulation engine.** A testbench can name `ohmic` or `ngspice`, and a setting names the default. ohmic runs in the existing worker `hefesto-simd`, behind the existing engine interface, as a second adapter plugin.
- **No silent mixing.** Each result records its engine and version. A deck that the chosen engine cannot run fails with the reason; Hefesto never changes the engine by itself.
- **Parity record.** CI replays the SIM and SIMADV golden cases with ohmic and keeps a reviewed list of differences.
- **ngspice stays the default.** Changing a default engine needs a recorded decision of the user, based on the parity record.
- `sim engine` reports the engine and can choose it (new key at the end of its list, new subcommand).

Not in this change, each a later change of its own:
- ohmic as the default simulation engine, and the removal of ngspice;
- ohmic as a selectable or default LVS engine in the product. It needs a library call for LVS (ohmic #112), hierarchical comparison (#116) and an answer for netgen setup files;
- ohmic on iPadOS (M14, ohmic #114).

The Desktop Beta does not wait for this change, and this change does not alter the Beta's engine.

## Capabilities

### New Capabilities
- `simulation-engine-selection`: which simulation engine runs a job, how it is chosen and recorded, what happens when it cannot run a deck, and when a default may change.
- `lvs-cross-check`: the independent comparison of Hefesto's LVS verdicts with a second LVS program.

### Modified Capabilities
- `simulation-engine-embedding`: "Engine adapter boundary" allows one adapter for each engine.
- `simulation-command`: "Engine subcommand" reports and chooses the engine.
- `hefesto-licensing`: "Process boundary for external engines" covers ohmic.
- `hefesto-build-and-distribution`: "Dependency policy" covers a dependency with its own locked package tree.

## Impact

- **Code:** `src/simd/` (second adapter, plugin choice), `src/core/src/sim` (job, testbench file, command), the testbench panel, `scripts/check_engine_boundary.py`, packaging.
- **Build:** a Rust toolchain, only when the ohmic engine or the cross-check is built. The default developer build does not need it.
- **CI:** one LVS cross-check job and one golden replay leg.
- **Licences:** ohmic and its Rust crates join the third-party notices when the plugin ships.
- **Decisions:** P-7 says that ngspice is embedded; it needs an amendment (task 1.1).
- **ohmic:** depends on [#113](https://github.com/CyberdyneCorp/ohmic/issues/113) (rows during a run) for live waveforms, and on [#115](https://github.com/CyberdyneCorp/ohmic/issues/115) for IHP decks.
