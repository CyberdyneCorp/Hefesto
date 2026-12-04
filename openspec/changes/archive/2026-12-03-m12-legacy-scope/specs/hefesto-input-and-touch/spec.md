## MODIFIED Requirements

### Requirement: Desktop input parity with Magic
On Linux and macOS, input SHALL arrive through Raven's input events (mouse, keyboard, trackpad scroll and pinch, pen). With a mouse and keyboard, the following SHALL behave as specified by capability `ui-tools-and-input`:
- the default key bindings
- the button bindings of each tool (box, wiring, netlist, pick)
- user macros

Compatibility: behavioral

(Hefesto decision: docs/decisions/cross-cutting.md#X-5)

#### Scenario: Box tool buttons
- **WHEN** the left mouse button is clicked in a layout window with the box tool active
- **THEN** the box SHALL move by its lower-left corner to the cursor, as in Magic
