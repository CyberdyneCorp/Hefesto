# Hefesto Security

## Purpose
Defines Hefesto's security posture. Hefesto treats every opened file as untrusted data and confines script execution to a sandbox. It also requires user consent before a file triggers script execution. In Magic, opening a layout can implicitly source a PDK `.magicrc`, and Magic offers a socket command server that evaluates anything it receives.

## Requirements

### Requirement: Untrusted input handling
All file readers SHALL treat their input as untrusted. Every reader SHALL:
- bound memory allocation by input size and configured limits
- reject malformed records with a diagnostic
- never execute content from a data file

This applies to layout, tech, netlist, simulation-result and style files. The fuzzing requirements of capability `hefesto-testing-strategy` SHALL apply to every reader.

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-2)

#### Scenario: Oversized count
- **WHEN** a GDS file declares a record length larger than the remaining file
- **THEN** the reader SHALL stop with an error, without allocating the declared size

### Requirement: Consent before implicit script execution
Opening a layout file whose technology triggers automatic loading of a PDK startup script SHALL execute that script only in one of these cases:
- the PDK is already trusted in the PDK store
- the user has approved it in a one-time consent prompt that shows the script's origin

Trust SHALL be recorded per PDK and version.

The rule applies to every way a PDK's script is reached, not only to the startup file Hefesto picks itself: a file inside a PDK's `libs.tech/magic` directory that a script sources (a project `.magicrc` sourcing the store's `<pdk>.magicrc`, `magic::source`, the command line's `source`) SHALL run only when its version is trusted or the user approves it in the consent prompt. A declined file SHALL NOT run and its `source` SHALL fail with the SCRIPT-TRUST-001 text. While an approved script of a PDK version runs, the files it sources of that same version SHALL run without asking again.

A layout opened read-only because its PDK's script was declined SHALL use the `minimum` technology even when another technology was loaded, SHALL NOT be written by any command (also after it was made writeable or saved under another name), and SHALL stay read-only when read again with the technology ignored. Asking again ("Review scripts...") and approving SHALL run the script and read the layout again with the PDK's technology, editable.

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-3)

#### Scenario: Unknown PDK script
- **GIVEN** a `.mag` file whose `tech` line names a PDK found in a downloaded folder that is not yet trusted
- **WHEN** the file is opened
- **THEN** Hefesto SHALL ask before running that PDK's startup script, and SHALL open the file read-only with the `minimum` tech if the user declines

#### Scenario: Store rc sourced from a project .magicrc
- **GIVEN** a sky130A version in the PDK store that is not trusted, and a project `.magicrc` that runs `source $PDK_ROOT/sky130A/libs.tech/magic/sky130A.magicrc`
- **WHEN** the project starts
- **THEN** Hefesto SHALL ask before the store's rc file runs; if the user declines, neither it nor the device scripts it sources SHALL run; if the user answers Run once, the files it sources of that version SHALL run without a second prompt

#### Scenario: Declined layout is never written
- **GIVEN** a layout opened read-only because its PDK's script was declined
- **WHEN** the user runs `save`, `save <other name>`, `writeall`, or `cellname writeable <cell> true` followed by `save`
- **THEN** no file SHALL be written and the refusal SHALL be reported with `SCRIPT-TRUST-005`

#### Scenario: Review scripts approves
- **GIVEN** a layout opened read-only because its PDK's script was declined
- **WHEN** the user asks to review the scripts and answers Run once or Trust
- **THEN** the script SHALL run and the layout SHALL be read again with the PDK's technology and become editable

### Requirement: Schematic script permission model
Scripts carried by schematic files and symbol libraries (capability `schematic-symbols-and-libraries`) SHALL be handled as follows, on every platform:
- `tcleval(...)` attribute values, `@tcleval(...)` format tokens and symbol `drc` procedures SHALL always run in the sandbox of requirement "Script sandbox enforcement", without a prompt. A denied operation SHALL give the sandbox diagnostic and the value SHALL become `?` as `schematic-symbols-and-libraries` defines.
- Launcher `tclcommand` scripts SHALL run in the same sandbox, and only after the user has confirmed them once for the document; the confirmation SHALL last for the session.
- xschem's `xschem_execute_scripts` setting in an `xschemrc` SHALL be ignored, with a log line, so a PDK cannot turn the confirmation off.
- The interpreters of schematic scripts (`tcleval` values, symbol generators, `xschemrc` files) SHALL NOT read the process's standard input: `gets`, `read`, `chan gets`, `chan read`, `fcopy` and `chan copy` from `stdin` SHALL be refused with `SCRIPT-SANDBOX-007`, in both modes of `xschem-compat`, because such a read waits for input inside one command, out of reach of the time limits and the Interrupt (security review finding S8-04). The console's project interpreter keeps reading it.

Before M8 exits, a security review SHALL check this model against the sandbox (no process execution, sockets, native extensions, or file access outside granted folders) and record its sign-off in the M8 exit table.

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-3, docs/decisions/product.md#P-12)

#### Scenario: tcleval tries to read outside the granted folders
- **GIVEN** a symbol whose format is `tcleval([exec cat /etc/passwd])`
- **WHEN** the schematic is netlisted
- **THEN** the call SHALL be denied with a sandbox diagnostic naming the symbol, no process SHALL start, and the netlisted value SHALL be `?`

#### Scenario: Schematic script reads stdin
- **GIVEN** a symbol generator, a `tcleval` value or an `xschemrc` that runs `gets stdin`
- **WHEN** it runs while the process's standard input has no data
- **THEN** the read SHALL be refused with `SCRIPT-SANDBOX-007` at once, and the opening or netlist run SHALL not wait for input

#### Scenario: Launcher confirmed once
- **GIVEN** a testbench with two launchers
- **WHEN** the user runs the first, confirms, and then runs the second
- **THEN** Hefesto SHALL ask only before the first

### Requirement: No remote command server by default
Hefesto SHALL NOT listen on any network port by default. If a remote-control feature is offered on desktop, it SHALL require:
- explicit enabling
- binding to localhost only
- an authentication token

The feature SHALL NOT exist on iPadOS.

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-4)

#### Scenario: Default install
- **WHEN** Hefesto runs with default settings
- **THEN** no listening sockets SHALL be open

### Requirement: Script sandbox enforcement
The embedded Tcl sandbox of capability `hefesto-scripting` SHALL be enforced in the core. A shell SHALL NOT be able to bypass it. Every denied operation SHALL produce a diagnostic that identifies the script file and line. A denial that the script absorbs with its own `catch` (or `try`) and goes on SHALL still be reported, marked as caught.

No origin SHALL run an external process: the engine command `shell` SHALL be refused with `SCRIPT-SANDBOX-001` when a script, a key macro or a plugin runs it, and also for a line the user types in the console, the command bar or hefesto-cli (user decision 2026-11-11 on security finding S-01).

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-3)

#### Scenario: Script tries a socket
- **WHEN** a PDK script calls `socket example.com 80`
- **THEN** the call SHALL fail with a sandbox diagnostic naming the script and line

#### Scenario: Denial caught by the script
- **WHEN** a PDK script runs `catch {exec curl -O $url}` and continues
- **THEN** a sandbox diagnostic naming the script and line SHALL be reported and marked as caught by the script's catch

#### Scenario: Typed shell line
- **WHEN** the user types `shell id` in the desktop console
- **THEN** the command SHALL fail with `SCRIPT-SANDBOX-001` and no process SHALL be started
