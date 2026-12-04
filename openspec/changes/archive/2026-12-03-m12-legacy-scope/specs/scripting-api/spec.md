## MODIFIED Requirements

### Requirement: Command registration in the magic namespace
For every command of every window client (layout, window-manager, color, netlist, 3D and the others), the system SHALL register a script command named `magic::<fullname>`. `<fullname>` is the first whitespace-delimited word of the command-table entry, for example `magic::box`, `magic::*bypass`, `magic::*flags`. Registration SHALL happen after the layout engine has finished its core initialization. The commands of capabilities removed from Hefesto's scope are registered too (see ui-command-dispatch "Commands of removed capabilities"): the layout window's `route`, `channels`, `garoute`, `getnode`, `netlist`, `*garoute`, `*groute` and `*seeflags`, and the netlist window's `add`, `cleanup`, `cull`, `dnet`, `dterm`, `extract`, `find`, `flush`, `joinnets`, `netlist`, `print`, `pushbutton`, `ripup`, `savenetlist`, `shownet`, `showterms`, `trace`, `verify` and `writeall`. When run, they fail with UI-SCOPE-001. From a layout window, the netlist window's commands fail quietly as in Magic (`magic::shownet` is an error with an empty result), because they are not layout commands. Only full names SHALL be registered. Abbreviated command names SHALL NOT be callable as script commands.
Compatibility: exact

The following script commands SHALL also exist:
- `magic::initialize ?args?`: performs argument parsing and core init. On a fatal init error it sets the result to `Magic initialization encountered a fatal error.` and returns an error.
- `magic::startup`: runs the startup files and loads the initial cell. If the startup files have problems, it sets the result to `Magic encountered problems with the startup files.` but still returns ok.
- `magic::display`: returns the graphics type name, for example `NULL`, `XWIND`, `OGL`.
- `magic::tag` (see "Command tag callbacks").
- `magic::*flags flag ?value?`, where flag is one of debug, recover, silent, window, console, printf. Unique-prefix matching applies. The value is one of off|no|false|0|on|yes|true|1. With no value, it returns a boolean.

(Magic ref: tcltk/tclmagic.c:665-686,692-799,848-951,959-1058,1617-1633)

#### Scenario: Wizard command prefix
- **WHEN** a script runs `magic::*flags deb`
- **THEN** the result SHALL be `0` if debug mode is off

#### Scenario: Abbreviation is not a script command
- **WHEN** a script runs `magic::bo values`
- **THEN** the interpreter SHALL report an unknown command error, because only `magic::box` is registered

### Requirement: Command status and error signalling
A Magic command invoked from a script SHALL return error status only when dispatch itself fails:
- the command is not valid for the window client that receives it;
- the command name is ambiguous;
- an input grab is in effect.

Magic's Tcl build also fails dispatch for more than 200 arguments (`Error: number of command arguments exceeds 200!`) and for arguments that, joined with separators, reach 2048 characters (`Error: command length exceeds 2048 characters!`). Hefesto has no such limits in any mode, so these are not dispatch failures (capability `ui-command-dispatch`, requirement "Command line splitting and quoting"; Q-UI-10, resolution: fix).

When dispatch fails through the script namespace, the diagnostic messages SHALL be suppressed (quiet dispatch), and the error result SHALL be empty unless a tag callback sets it.

A command that runs but rejects its arguments or fails internally (usage errors, missing cells, unreadable files) SHALL print its diagnostic on the error stream and SHALL return ok status. Its result is whatever it set, often empty. Two documented exceptions return ok status but set an explanatory result string: `tech load` with an unreadable file (result `Technology file does not exist or is not readable\n`) and `tech load` with a parse failure (result `Error in loading technology file\n`). Commands invoked through a window path (see "Window-directed commands") SHALL NOT return error status for dispatch failures. They print the diagnostic instead.

Scripts MUST therefore detect failures by inspecting results, not by catching errors. Hefesto SHALL reproduce this ok-status convention by default. A script can opt in to script strict mode, in which such failures raise Tcl errors, through the project setting `script-strict` or the per-interpreter command `hefesto::strict on|off` (capability `hefesto-diagnostics`, Requirement "Script strict mode switch"). See Q-SCRIPT-2.
Compatibility: exact

(Magic ref: tcltk/tclmagic.c:496-528,538-578, textio/txCommands.c:1491-1575, textio/txcommands.h:38-39, windows/windSend.c:86-287, commands/CmdTZ.c:430-450)

#### Scenario: Bad usage is not a Tcl error
- **WHEN** a script runs `catch {box frobnicate} err`
- **THEN** catch SHALL return 0, and a usage message SHALL appear on the error stream

#### Scenario: Missing cell on load -fail
- **WHEN** a script runs `load nosuchcell -fail -silent`
- **THEN** status SHALL be ok, and the cell SHALL NOT be created (see `pcell-toolkit` netlist import, which relies on this)

#### Scenario: Command for another window type
- **GIVEN** only a layout window exists
- **WHEN** a script runs `magic::shownet` (a command of the netlist window client)
- **THEN** status SHALL be error with an empty message

### Requirement: Generic Tcl helpers defined at startup
The startup script SHALL define these globally:
- `echo args`: equivalent to `puts stdout $args`.
- `irsim`, `xcircuit`, `netgen`: in Magic each sources `$CAD_ROOT/irsim/tcl/irsim.tcl`, the highest-sorted `$CAD_ROOT/xcircuit*/xcircuit.tcl`, or `$CAD_ROOT/netgen/tcl/netgen.tcl` respectively, and prints a multi-line stderr help when the script is missing. Those packages load native libraries, which the sandbox denies, so Hefesto defines them as follows (decision D-34): `netgen` prints a diagnostic that names Hefesto's built-in `lvs` command (capability `lvs-command`) and does not emulate netgen; `irsim` fails with UI-SCOPE-001, because the IRSIM interface was removed from scope (see ui-command-dispatch "Commands of removed capabilities"); `xcircuit` prints a "not available" diagnostic. None of them sources a file.
- `magic::drcstate {option}`: a no-op, redefined by the GUI.
- `UsingIRSIM`, `UsingXCircuit`, `UsingNetgen`: set to 1 when the namespaces `::irsim`, `::xcircuit` or `::netgen` already exist.

It SHALL set `auto_noexec 1`, so that unknown commands are never executed as shell programs.
Compatibility: informative

(Magic ref: tcltk/magic.tcl.in:57-156,285)

#### Scenario: No implicit exec
- **WHEN** a script calls the unknown command `ls`
- **THEN** it SHALL fail as an unknown command and SHALL NOT run `/bin/ls`
