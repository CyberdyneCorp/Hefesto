## MODIFIED Requirements

### Requirement: specialopen, over, underneath and grow
`specialopen [llx lly urx ury] TYPE [args]` SHALL open a window of client TYPE (unique prefix; hidden clients refused):
- With four integer coordinates, the frame SHALL be those screen coordinates, with width and height raised to the minimum window size.
- Otherwise the frame SHALL be a 300×300 frame centered on the point.
- Remaining args go to the client: for `layout` a cell name, for `color` an octal color index.

Bad usage SHALL print `Usage: specialopen [leftx bottomy rightx topy] type [args]` and `Valid window types are:` on standard output and each visible client name, after a tab, on standard error (`netlist`, `color`, `layout`, in that order). The `netlist` client SHALL allow only one window (`Sorry, can't have more than one netlist menu at a time.`).

Hefesto: the `netlist` client's capability was removed from scope on 2026-12-03, so `specialopen netlist` SHALL fail with UI-SCOPE-001 and open nothing, in both `magic-compat` modes (see ui-command-dispatch "Commands of removed capabilities"). The type name is still listed and matched.

Other window commands:
- `over` SHALL move the pointed window to the front of the stacking order.
- `underneath` SHALL move it to the back.
- `grow` SHALL toggle the pointed window between full-screen (the whole screen, in front) and its previous frame and depth, mapping the layout area it showed onto its new screen area.
- Each SHALL report `Point to a window first` (or `Point to a window first.`) when no window is pointed.

Compatibility: behavioral
(Magic ref: windows/windCmdSZ.c:404-480, windows/windCmdNR.c:114-150, windows/windCmdSZ.c:594-633, windows/windMove.c:438-559, windows/windMove.c:752-860)

#### Scenario: Color window by spec
- **WHEN** `specialopen color 12` is executed
- **THEN** a color window editing color index 10 (octal 12) SHALL open
