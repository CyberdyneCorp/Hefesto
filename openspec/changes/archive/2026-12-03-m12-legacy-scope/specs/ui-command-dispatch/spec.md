## ADDED Requirements

### Requirement: Commands of removed capabilities
The capabilities `router-channel`, `router-gate-array`, `router-net2ir`, `netlist-window`, `irsim-interface`, `scheme-interpreter` and `openaccess` were removed from Hefesto's scope on 2026-12-03 (Q-LEGACY-149; `docs/roadmap.md`, M12). Every command of theirs that Magic's Tcl build registers SHALL stay registered in the same table, so that scripts find it and `magic::<cmd>` exists (capability `scripting-api`, Requirement "Command registration in the magic namespace"):
- in the `layout` table: `*garoute`, `*groute`, `*seeflags`, `channels`, `garoute`, `getnode`, `netlist` (the netlist tool's `netlist select|join|terminal`) and `route`
- in the `netlist` table: `add`, `cleanup`, `cull`, `dnet`, `dterm`, `extract`, `find`, `flush`, `joinnets`, `netlist`, `print`, `pushbutton`, `ripup`, `savenetlist`, `shownet`, `showterms`, `trace`, `verify` and `writeall`

When run, each SHALL do nothing and fail with UI-SCOPE-001 and the message `<cmd>: not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)`, where `<cmd>` is the command name. The failure is the same in both `magic-compat` modes and with any arguments. It is reported like any failed command, and it is a script error only where a failed command is one (strict mode).

The same message, with `<cmd>` as shown, SHALL answer:
- `specialopen netlist` (capability `ui-windows-and-views`), as `specialopen netlist`
- `send netlist …`, as `send netlist`
- the Tcl `irsim` helper (capability `scripting-api`, Requirement "Generic Tcl helpers defined at startup"), as `irsim`

Magic's `rsim`, `startrsim` and `simcmd` exist only in its non-Tcl build and SHALL NOT be registered. The Scheme interpreter and OpenAccess register no command in Magic's Tcl build.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/LEGACY.md#Q-LEGACY-151)

#### Scenario: route in either mode
- **GIVEN** a layout window, with `magic-compat` ON or OFF
- **WHEN** `route` is executed
- **THEN** the command SHALL fail with `UI-SCOPE-001` and the message `route: not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)`, and the layout SHALL be unchanged

#### Scenario: Netlist window
- **WHEN** `specialopen netlist` is executed
- **THEN** no window SHALL open, and the command SHALL fail with `UI-SCOPE-001` and the message `specialopen netlist: not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)`

## MODIFIED Requirements

### Requirement: Window client model
The system SHALL organize interaction around window clients. A client SHALL have a unique name and a sorted command table, and SHALL provide these handlers, any of which MAY be absent except the command handler:
- create a window (may refuse)
- delete a window (may refuse)
- redisplay an area
- execute a command or button event
- update after each command
- exit check, which may veto `quit`
- reposition

The built-in clients SHALL be:

| Client | Visibility | Role |
|---|---|---|
| `*window` | hidden: names starting with `*` are never listed or opened by users | global window commands |
| `layout` | visible | default client |
| `color` | visible | color-map editor |
| `netlist` | visible, optional module; its capability was removed from scope, so it cannot be opened and commands sent to it fail with UI-SCOPE-001 (Requirement "Commands of removed capabilities") | netlist menu |
| `wind3d` | visible, optional module | 3-D view |

A client name typed by a user SHALL be accepted as any unique prefix of a registered name, matched case-sensitively. When the system lists window types (for usage messages), it SHALL list every non-hidden client name, one per line, each preceded by a tab.

Compatibility: behavioral
(Magic ref: windows/windMain.c:224-341, windows/windMain.c:396-420, windows/windInt.h:86-87)

#### Scenario: Client prefix
- **WHEN** `specialopen col` is executed
- **THEN** a `color` window SHALL be opened

#### Scenario: Hidden client
- **WHEN** `specialopen *window` is executed
- **THEN** the usage text `Usage: specialopen [leftx bottomy rightx topy] type [args]` and the list of valid window types SHALL be printed, and no window SHALL open
