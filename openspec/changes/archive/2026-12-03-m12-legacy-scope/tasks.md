## 1. Decision records

- [x] 1.1 Add Q-LEGACY-149..152 to `docs/decisions/open-questions/LEGACY.md` (approved 2026-12-03, user decision)
- [x] 1.2 Mark the open-question entries that concern only removed capabilities `Moot: capability removed 2026-12-03 (Q-LEGACY-149)` without deleting them (LEGACY, SIM, AGENT and the audit files)

## 2. Preserved behaviour

- [x] 2.1 `router` section: `tech/router_section.cpp` checks each line with Magic's messages (TECH-ROUTER-001), never rejects it, keeps the raw lines for `plot`; no derived values
- [x] 2.2 Unit tests `tests/unit/tech/router_section_test.cpp`: grammar, every message, both modes, the reference PDK tech files and `scmos.tech`
- [x] 2.3 `.net` format in `scripting-auxiliary-tools` ("Netlist file format for maze routing"); fix the `hefesto-output-determinism` bullet
- [x] 2.4 Move "Hierarchical node names" and "Node name preference order" to `simulation-ui-and-crossprobe`; retag the `sim::node_name` tests; `getnode` is not implemented, so it is removed

## 3. Removed commands

- [x] 3.1 UI-SCOPE-001 and `hefesto/ui/removed_scope.hpp`; `ui/removed_commands.cpp` registers the layout and netlist-client commands
- [x] 3.2 `specialopen netlist`, `send netlist` and the Tcl `irsim` helper answer UI-SCOPE-001; retire VIEW-CLIENT-001 and SCRIPT-BIND-005; narrow UI-CLIENT-002
- [x] 3.3 Unit tests in both modes (`tests/unit/ui/removed_commands_test.cpp`, `redisplay_test`, `tools_test`, `output_test`, `dispatch_test`)
- [x] 3.4 Regenerate the diagnostic code tables (`hefesto-cli --diagnostic-codes=<area>`)

## 4. Specs and docs

- [x] 4.1 Spec deltas: REMOVED requirements of the seven capabilities, ADDED moved requirements, MODIFIED references; apply them to `openspec/specs` and delete the seven capability directories
- [x] 4.2 Purpose sections that name a removed capability (`ui-tools-and-input`, `router-maze`, `plot-output`, `simulation-engine-embedding`)
- [x] 4.3 `scripts/gen_specs_index.py` groups and `docs/specs-index.md`
- [x] 4.4 `docs/roadmap.md` overview and M12 ("Plowing", after M11); README; CHANGELOG
- [x] 4.5 `openspec validate --all --strict` and `scripts/check_roadmap_coverage.py`

## 5. Goldens

- [x] 5.1 Mark LEG-CH-01..26, LEG-GA-01..07, LEG-N2I-01..02, LEG-NL-01..10 and LEG-SIM-01..07 retired in `tests/golden/LEGACY/CASES.md` (never authored: no captures, deviations or replay wiring to remove); ids are not reused
- [x] 5.2 UI-G-005's deviation: `help` now lists the re-registered commands; only `plow` is still missing
