## ADDED Requirements

### Requirement: Plow tool
When the `plow` command is registered, the tool registry SHALL provide an `edit`-class tool `plow` with the arguments `rect` (a rectangle, requirement "Argument units and coordinates"), `direction` (`north`, `south`, `east`, `west`, `up`, `down`, `left`, `right`), optional `layers` (a layer list as `plow` accepts it, at most 256 bytes) and optional `mode` (`box`, the default, or `straighten`). Its equivalent script is `box values <rect>; plow <direction> [<layers>]` for `box` and `box values <rect>; straighten <direction>` for `straighten`, and its result follows requirement "Tool results equal script results"; `structuredContent` also gives the final box and `reduced` (true when the plow printed `Reduced plow size to stay within the boundary.`). The call is one undo step (requirement "Edits are named undo steps") and is cancellable like any edit call. `plow selection`, `plow boundary` and the jog and straightening settings are not exposed; the call uses the session's current settings. The tool is not listed on iPadOS, where plowing is not available (capability `hefesto-ipad-feature-scope`). See Q-LEGACY-64.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/LEGACY.md#Q-LEGACY-64)

#### Scenario: Plow parity
- **GIVEN** scmos and a cell with a metal1 wire (10,0)-(13,20) loaded for editing, in internal units of 1 µm per unit for the test technology
- **WHEN** the client calls `plow` with `{"rect":[5,0,20,20],"direction":"right"}` and, in a second session, the script `box values 5um 0um 20um 20um; plow right` runs on the same cell
- **THEN** the saved `.mag` files of both sessions SHALL be byte-identical except for `timestamp` and the `HEFESTO_agent` property

#### Scenario: Straighten mode
- **WHEN** the client calls `plow` with `"mode":"straighten"` and `"direction":"left"` over a jogged wire
- **THEN** the call runs `straighten left` on the box and is one undo step
