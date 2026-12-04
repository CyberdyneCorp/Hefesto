## MODIFIED Requirements

### Requirement: Tool registry
The system SHALL keep at most 10 tools. Each tool SHALL have:
- a name
- a usage text
- a button handler, which may be absent for tools created by `macro copy`
- a cursor glyph index

Tools SHALL be registered in this order: `box` (cursor 0), `wiring` (cursor 19), `netlist` (cursor 18, only with the netlist module) and `rsim` (cursor 21, only with the rsim module). Hefesto registers `box`, `wiring` and `netlist`, as Magic's Tcl build does; the netlist tool's actions fail with UI-SCOPE-001 (see ui-command-dispatch "Commands of removed capabilities"), and Magic's Tcl build has no rsim module. `box` SHALL be current at startup. Registering an 11th tool SHALL report `Can't add tool "T":  no space in button handler` and SHALL be ignored.

In layout windows, button presses and releases SHALL go to the current tool's handler. Key macros SHALL be looked up in the current tool's macro table (see ui-command-dispatch).

Compatibility: behavioral
(Magic ref: dbwind/DBWbuttons.c:52-170, dbwind/DBWprocs.c:1089-1117, wiring/wireOps.c:1120-1128, netmenu/NMmain.c:465-478, sim/SimRsim.c:922-934, utils/main.c:742-797)

#### Scenario: Default tool
- **WHEN** the application starts
- **THEN** the current tool SHALL be `box` and the normal cursor (glyph 0) SHALL be shown

### Requirement: Other tools' buttons
The other tools SHALL be button-macro tables with the following defaults, as in Magic's Tcl build, which is normative where the builds differ (`docs/spec-conventions.md`). The tables are set up by the `tool` command of capability `ui-gui-managers`, requirement "Tool modes". The cursor SHALL be glyph 19 for `wiring`, 18 for `nettool` and 22 for `pick`.

| Tool | Button1 | Button2 | Button3 | Shift_Button1 | Shift_Button2 | Shift_Button3 | Button4 / Button5 |
|---|---|---|---|---|---|---|---|
| box | `box move bl cursor` | `paint cursor` | `box corner ur cursor` | `box corner bl cursor` | `erase cursor` | `box move ur cursor` | scroll up/down 0.05 w |
| wiring | trackwire pick | trackwire done | trackwire cancel | `wire incr type ; wire show` | `wire switch` | `wire decr type ; wire show` | `wire incr width ; wire show` / `wire decr width ; wire show` |
| nettool | `netlist select` | `netlist join` | `netlist terminal` | (none) | (none) | (none) | scroll up/down 0.05 w |

The `nettool` actions run the layout `netlist` command, which fails with UI-SCOPE-001 in Hefesto (see ui-command-dispatch "Commands of removed capabilities").
| pick | keep selection | start pick-drag | cancel selection | `box corner bl cursor` | start copy-drag | `box move ur cursor` | scroll up/down 0.05 w |

For the box tool, Control_Button1, Control_Button2 and Control_Button3 are `box move bl cursor`, `paint cursor` and `box corner ur cursor`. Control_Button1 is `trackwire current` in wiring.

Informative: Magic's non-Tcl build has built-in tools instead of these tables:
- `wiring`: left = pick the wire layer and width under the cursor (`wire type`), right = add a wire leg to the cursor (`wire leg`), middle = place a contact and switch layers (`wire switch`); cursor glyph 19.
- `netlist`: left = select the net containing the terminal nearest the cursor, right = toggle that terminal in or out of the current net, middle = join the current net with that terminal's net; cursor glyph 18.
- `rsim`: left and right act as in the box tool, middle = display the Rsim node values of the selected paint; cursor glyph 21.

Compatibility: behavioral (button tables); informative (non-Tcl built-in tools)
(Magic ref: wiring/wireOps.c:1120-1128, netmenu/NMmain.c:465-478, sim/SimRsim.c:922-934, tcltk/tools.tcl:519-584, magic/proto.magicrc.in:274-298)

#### Scenario: Wiring tool left click
- **GIVEN** the wiring tool is current and the cursor is over 3-wide metal1
- **WHEN** the left button is clicked
- **THEN** the wire type SHALL become metal1 with width 3 (see wiring-tool)
