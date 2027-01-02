# Spec Delta

## MODIFIED Requirements

### Requirement: Process boundary for external engines
Hefesto SHALL keep each external engine's licence boundary visible in its build:
- **netgen.** netgen SHALL NOT be linked, vendored, distributed or started by any Hefesto product binary. It MAY run only as a subprocess in the golden-capture and benchmark containers, as a reference. netgen SHALL therefore not appear in the third-party notices.
- **ngspice on Linux and macOS.** ngspice SHALL be built as the shared library `libngspice-hefesto` and linked only by the engine adapter plugin `hefesto-ngspice-adapter`. In release builds only the worker executable `hefesto-simd` SHALL load that plugin; a developer build MAY also load it into the editor for debugging (capability `simulation-engine-embedding`). The editor, the headless command-line tool and the core library SHALL NOT link ngspice or the plugin.
- **ohmic on Linux and macOS.** Where the simulation engine ohmic is built, only its own adapter plugin SHALL link it, and in release builds only `hefesto-simd` SHALL load that plugin. ohmic's plugin SHALL NOT link ngspice, so that a build without ngspice stays possible. The third-party notices SHALL list ohmic, the models it contains and every Rust package linked into it, each with its licence. The LVS cross-check (capability `lvs-cross-check`) runs ohmic as a separate program in CI only.
- **Provenance of ohmic's LVS.** Before a Hefesto product binary contains ohmic's LVS, its authors SHALL have stated in a recorded answer whether it was written from netgen's source, which is under the GPL. The clean-room rule of this capability applies to the answer.
- **Replaceable library.** A user SHALL be able to replace `libngspice-hefesto` with one rebuilt from the published source. On macOS, `hefesto-simd` SHALL therefore not enforce library validation, and the build documentation SHALL describe how to sign a rebuilt library so that it loads.
- **Legal review.** Before the Desktop Beta release, the desktop linking SHALL be confirmed by the legal review that decision D-28 calls for. The review's outcome SHALL be recorded with the release.
- **ngspice on iPadOS.** It SHALL be linked as decision D-28 settles.
- **Build manifest.** It SHALL record ngspice's source, patches and configure options. The source archive of each release SHALL include the ngspice sources it was built from, including the source of every MPL-2.0 file that is built (the OSDI tree), modified or not.

A CI check SHALL fail when an ngspice symbol appears in a binary other than `hefesto-ngspice-adapter` and `libngspice-hefesto`, when a symbol of ohmic's C interface appears in a binary other than ohmic's adapter plugin and library, when a release binary other than `hefesto-simd` references an adapter plugin, or when an engine's API header is included outside that engine's adapter.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5, docs/decisions/product.md#P-7) (See Q-SIM-20, Q-SIM-22, Q-SIM-26, Q-LVS-30, D-28.)

#### Scenario: Engine boundary check
- **GIVEN** a change that calls `ngSpice_Command` from a file in the core library
- **WHEN** CI runs
- **THEN** the engine-boundary check SHALL fail and name the file

#### Scenario: ohmic in the editor
- **GIVEN** a change that calls a function of ohmic's C interface from the desktop editor
- **WHEN** CI runs
- **THEN** the engine-boundary check SHALL fail and name the file

#### Scenario: Notices of a desktop release
- **WHEN** the third-party notices of a Linux release are generated
- **THEN** they SHALL list ngspice with KLU and its SuiteSparse parts (AMD, COLAMD, BTF, SuiteSparse_config), numparam, OSDI, sparse and the XSPICE code models, and SHALL NOT list netgen

#### Scenario: Rebuilt library on macOS
- **GIVEN** a notarized macOS install, and a `libngspice-hefesto` rebuilt by the user from the release's source archive and signed as the build documentation describes
- **WHEN** the user puts it in place of the shipped library and runs a simulation
- **THEN** `hefesto-simd` SHALL load it and the simulation SHALL run
