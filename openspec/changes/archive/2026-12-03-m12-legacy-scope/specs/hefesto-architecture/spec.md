## MODIFIED Requirements

### Requirement: Platform services abstraction
The core SHALL access host facilities only through abstract service interfaces that each shell implements:
- file access and document storage
- PDK and technology storage
- autosave and recovery
- clock
- logging
- background task execution
- optional external-process execution

A platform without process execution (iPadOS) SHALL report that the capability is unavailable. Features that depend on process execution, such as the digital flow, SHALL then degrade as their own capabilities specify.

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-4)

#### Scenario: No process execution
- **GIVEN** the iPadOS shell
- **WHEN** the core asks to start an external simulator
- **THEN** the services layer SHALL return "unsupported", and the core SHALL report this without crashing
