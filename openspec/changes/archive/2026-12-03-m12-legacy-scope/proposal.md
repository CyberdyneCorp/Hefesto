## Why

M12 "Legacy tools" planned seven capabilities that no Hefesto feature needs (user decision 2026-12-03, Q-LEGACY-149):

- Digital place-and-route comes from M10's digital flow (LibreLane/OpenROAD).
- Analog and netlist routing is covered by the maze router, `iroute` and the `mazeroute` netlist script.
- Simulation is M9's embedded ngspice.
- LVS covers netlist checking.

Implementing Magic's channel router, gate-array router, `net2ir`, netlist window, IRSIM interface, Scheme interpreter and OpenAccess stub would add 75 requirements of legacy behaviour without any new user capability. Plowing stays: no other feature moves material while keeping design rules. M12 becomes "Plowing" only. It has lower priority and is scheduled after M11.

## What Changes

- **BREAKING (scope):** remove the capabilities `router-channel`, `router-gate-array`, `router-net2ir`, `netlist-window`, `irsim-interface`, `scheme-interpreter` and `openaccess`. Their specs are deleted from `openspec/specs/`. `docs/reference/magic/*` keeps the informative description of Magic's tools.
- Keep the parts that working features use, moved to the specs that own them:
  - "Router technology section grammar" moves to `tech-file-format`. Technology files with a `router` section keep loading in both magic-compat modes, with Magic's messages for malformed lines. The derived router values are dropped: only `route tech` printed them.
  - The `.net` netlist format that `mazeroute` and the maze helper read is specified in `scripting-auxiliary-tools` ("Netlist file format for maze routing").
  - "Hierarchical node names" and "Node name preference order" move to `simulation-ui-and-crossprobe`, which uses them for probing and for the net-name map. `getnode` is not implemented, so it is removed like the other commands.
- Every command of the removed capabilities that Magic's Tcl build registers stays registered. Each one fails with the new code UI-SCOPE-001 and one message in both modes: `<cmd>: not supported in Hefesto (removed from scope 2026-12-03; see docs/roadmap.md M12)`. New requirement "Commands of removed capabilities" in `ui-command-dispatch`. `specialopen netlist` and `send netlist` also use the new code, so VIEW-CLIENT-001 and SCRIPT-BIND-005 are retired.
- Update every spec that names a removed capability: `ui-tools-and-input`, `ui-windows-and-views`, `scripting-api`, `router-maze`, `plot-output`, `hefesto-ipad-feature-scope`, `hefesto-output-determinism`, `hefesto-architecture`, `hefesto-input-and-touch`, `ui-wizard-and-debug`, `simulation-netlist-preparation` and the Purpose of `simulation-engine-embedding`. `cmd-misc-edit` needs no change: it names only `plow`, for `straighten`, which stays.
- Retire the golden cases LEG-CH-01..26, LEG-GA-01..07, LEG-N2I-01..02, LEG-NL-01..10 and LEG-SIM-01..07. They were never authored, so no captures exist, and their ids are not reused.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tech-file-format`: adds "Router technology section grammar" (moved from `router-channel`, without the derived values); "Section registry and prerequisites" names it as the `router` section's owner.
- `simulation-ui-and-crossprobe`: adds "Hierarchical node names" and "Node name preference order" (moved from `irsim-interface`). "Probing a layout net" no longer refers to `getnode`.
- `scripting-auxiliary-tools`: adds "Netlist file format for maze routing".
- `ui-command-dispatch`: adds "Commands of removed capabilities". The `netlist` client stays in "Window client model" but cannot be used.
- `scripting-api`, `ui-windows-and-views`, `ui-tools-and-input`, `router-maze`, `hefesto-ipad-feature-scope`, `hefesto-output-determinism`, `hefesto-architecture`, `hefesto-input-and-touch`, `ui-wizard-and-debug`, `simulation-netlist-preparation`: their references to the removed capabilities are updated.
- `router-channel`, `router-gate-array`, `router-net2ir`, `netlist-window`, `irsim-interface`, `scheme-interpreter`, `openaccess`: every requirement is removed and the capability is deleted.

## Impact

- Code:
  - `src/core/src/ui/removed_commands.cpp` and `hefesto/ui/removed_scope.hpp` are new. The netlist stubs leave `session_commands.cpp`.
  - `specialopen netlist` (`view/window_ops.cpp`) and the Tcl `irsim` helper (`script/binding/bind.cpp`) now use the new code.
  - `tech/router_section.cpp` checks the `router` section.
  - New diagnostic codes UI-SCOPE-001 and TECH-ROUTER-001.
- Docs:
  - `docs/roadmap.md`: the overview table and the M12 section.
  - The README, the CHANGELOG, `docs/specs-index.md`, `scripts/gen_specs_index.py` and the diagnostic code tables.
  - In the open-question files, the rows that concern only removed capabilities are marked moot. The files are append-only, so no row is deleted.
- Goldens:
  - The retired LEGACY cases are marked in `tests/golden/LEGACY/CASES.md`.
  - UI-G-005's deferral now names only `plow`, because `help` lists the re-registered commands.
- No file format and no working feature changes. Technology files with `router`, `mzrouter`, `plowing` and `wiring` sections load as before.
