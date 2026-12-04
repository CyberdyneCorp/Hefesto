## MODIFIED Requirements

### Requirement: Tools map to the command API
The agent SHALL act on layout only through a declared tool set. Every tool SHALL be a typed wrapper over one or more command-API commands, for example:
- `paint`, `erase`, `box`, `label`, `port`
- `getcell`, `copy`, `move`, `flatten`
- the PCell generators
- `drc`, `extract`, `ext2spice`, `lvs`, `sim` (capability `simulation-command`)
- the routing commands, for example `iroute` (capabilities `router-maze` and `router-maze-iroute`)
- the optimization tools `sim_evaluate` and `sim_describe` (capability `simulation-optimization-hooks`)
- read-only queries: `what`, `select`, `cellname`, `drc listall why`, net tracing, the tech rule summary

The tool set SHALL be the one registry that the MCP server also serves (capability `agent-mcp-server`, "Tool registry shared with the layout agent"): the same names, argument schemas, classes and results, so a tool behaves the same whether the in-app agent or an external MCP client calls it. The agent SHALL NOT access the database, files or scripts by any other path; no tool evaluates Tcl or runs a command named in its arguments (Q-AGENT-13). Each tool call and its result SHALL be logged.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-10; docs/decisions/open-questions/AGENT.md#Q-AGENT-13)

#### Scenario: Agent paints through commands
- **WHEN** the agent decides to add a metal2 strap
- **THEN** it SHALL invoke the `paint` tool, which issues the `paint metal2` command on the scratch session, and the call SHALL appear in the agent log

#### Scenario: One registry for both front ends
- **WHEN** the in-app agent and an MCP client each list their tools with every class granted
- **THEN** both lists SHALL contain the same tool names with the same input schemas

### Requirement: Grounding context
For each task, the agent SHALL receive a structured context containing:
- the technology summary: layers, planes, connectivity, DRC rule values in microns, and the device generators available from the PDK
- the target cell's hierarchy, ports, labels and bounding box
- the current selection and box
- for schematic-driven tasks, the source netlist

The context SHALL be generated from the specs' data models (tech, DRC rules, PCell catalog). It SHALL NOT be free text scraped from files. PDK rules SHALL be given as a compiled rule table generated from the loaded DRC style: one row per layer and per contact with minimum width, minimum spacing, enclosures and minimum area in microns as exact decimals, each with its why-text, and the other rules listed with their kind, layers, value and why-text. This table is the `tech_rules` tool and the `hefesto://tech/rules` resource of capability `agent-mcp-server`. PDK guidance documents MAY be added per PDK as optional context (Q-AGENT-2, resolved: compiled rule table always, guidance documents optional).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-10; docs/decisions/open-questions/AGENT.md#Q-AGENT-2)

#### Scenario: Rule values provided
- **GIVEN** sky130A is loaded
- **WHEN** an agent task starts
- **THEN** its context SHALL include the metal1 minimum width and spacing in microns, taken from the loaded DRC style
