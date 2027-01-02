# Spec Delta

## MODIFIED Requirements

### Requirement: Dependency policy
Third-party dependencies SHALL be:
- pinned to exact versions
- fetched or vendored reproducibly (CMake FetchContent or a vendored tree)
- license-compatible with Hefesto's license

A dependency that brings its own package tree, such as ohmic with its Rust packages, SHALL be pinned to an exact commit, built with that commit's lock file unchanged and with a pinned toolchain, and its packages SHALL be fetched into the dependency cache before the build. Such a dependency SHALL be optional for a developer build: a build without it SHALL NOT need its toolchain.

The core library SHALL NOT depend on any library unavailable on iPadOS. Raven SHALL be pinned to an exact commit at or after release v0.2.2, and only the desktop shell may use it. Linux CI SHALL run the desktop shell's tests under both X11 and Wayland, because Raven's Wayland platform is less tested. The macOS package SHALL bundle MoltenVK.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-1)

#### Scenario: Offline rebuild
- **GIVEN** a populated dependency cache
- **WHEN** the project is rebuilt with networking disabled
- **THEN** the build SHALL succeed

#### Scenario: Build without the Rust toolchain
- **GIVEN** a host without a Rust toolchain
- **WHEN** the project is built with its default options
- **THEN** the build SHALL succeed, and its only simulation engine SHALL be ngspice, where that engine is built
