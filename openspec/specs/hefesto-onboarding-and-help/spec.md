# Hefesto Onboarding and Help

## Purpose
Defines how new users get started and how every user finds help (decision P-16). This covers:
- a new-project wizard
- project templates and example designs per PDK
- interactive tutorials, adapted from Magic's tutorial series
- help text for every command, available in the app and in the CLI

## Requirements

### Requirement: New-project wizard
Hefesto SHALL provide a new-project wizard. The wizard SHALL let the user:
- choose a PDK and a PDK version from the PDK manager, which offers to install the PDK if it is missing
- choose a template
- set the project location
- set the main project settings: units, `magic-compat`, and the agent provider (disabled by default)

The wizard SHALL create a project folder as specified by capability `hefesto-settings`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-16)

#### Scenario: First project on iPad
- **GIVEN** a fresh iPad installation with no PDK
- **WHEN** the user starts the wizard and chooses sky130A with the "analog block" template
- **THEN** the wizard SHALL install sky130A through the PDK manager, and SHALL create a project with a top schematic, a top layout cell and a testbench

### Requirement: Templates and example designs
For each supported PDK, Hefesto SHALL ship these project templates:
- empty layout
- analog block: schematic, layout and testbench
- standard-cell style cell
- shuttle submission

Each template for a shuttle submission SHALL contain the files required by the corresponding program in capability `tapeout-shuttle-packages`. Hefesto SHALL also ship example designs that pass DRC and LVS with the shipped PDK version, for example an inverter, a current mirror and a 5-transistor OTA. CI SHALL keep the examples verified.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-16)

#### Scenario: Examples stay clean
- **WHEN** CI runs against the pinned PDK versions
- **THEN** every example design SHALL be DRC-clean and SHALL give an LVS unique match

### Requirement: Interactive tutorials
Hefesto SHALL provide interactive tutorials. The series SHALL adapt Magic's tutorials to Hefesto's user interface, covering:
- basics
- selection and cells
- hierarchy
- DRC
- extraction
- routing

It SHALL add tutorials on these subjects:
- schematics and simulation
- LVS
- 3D
- tapeout
- the AI agent

Each tutorial SHALL guide the user step by step, check each step against the actual layout state, and work with both desktop input and touch.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-16)

#### Scenario: Step verification
- **WHEN** a tutorial step asks the user to paint a 2×2 µm metal1 square and the user paints 2×3 µm
- **THEN** the tutorial SHALL explain the difference and SHALL NOT advance until the layout matches

### Requirement: Command help
Every command of the command API SHALL have structured help: a synopsis, its options with defaults, examples, and links to related commands. The same help text SHALL be available in each of these places:
- through `help <command>`, in the modes stated by requirement "Command help in magic-compat mode"
- in the command bar, as completion hints
- in a searchable help browser
- in `hefesto-cli --help <command>`

The help SHALL be generated from the same command metadata that the dispatcher uses, so it cannot drift from the implementation.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-16)

#### Scenario: Help matches behavior
- **WHEN** a new option is added to the `box` command's metadata
- **THEN** it SHALL appear in `help box` and in the help browser without any separate documentation change

### Requirement: New-project command and atomic creation
The new-project wizard SHALL have these steps: Template, PDK, Location, Settings and Review. The Review step SHALL list the files to be written and the equivalent command. The project name SHALL match `[A-Za-z][A-Za-z0-9_]{0,63}`; it SHALL also be the top cell name. The project folder SHALL be absent or empty. The defaults SHALL be `magic-compat` ON and the agent provider `none`.

The wizard SHALL issue the command `project new -template <id> -pdk <name>[@<version>] [-units <units>] [-magic-compat on|off] [-agent <provider>] <folder>`, which is also available to scripts and as `hefesto-cli --new-project <folder> --template <id> --pdk <name>[@<version>]`. The project SHALL be written into a temporary sibling folder and renamed into place, so that a failed or cancelled creation leaves no partial project.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-147, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-244)

#### Scenario: Folder not empty
- **GIVEN** a folder that holds a file
- **WHEN** `project new -template analog-block -pdk sky130A <folder>` runs
- **THEN** the command SHALL fail with an `OPS-PROJECT` diagnostic naming the folder, and nothing SHALL be written

#### Scenario: Agent provider from the Settings step
- **GIVEN** the agent provider `offline` chosen in the wizard's Settings step
- **WHEN** the wizard issues `project new ... -agent offline <folder>`
- **THEN** the project file SHALL record `agent-provider` `offline`; a provider name outside `[a-z][a-z0-9-]{0,31}` SHALL fail with an `OPS-PROJECT` diagnostic and nothing SHALL be written; the provider `none` SHALL add no option and write nothing

#### Scenario: Same result from the wizard and the CLI
- **WHEN** the same template, PDK, version and settings are chosen in the wizard and given to `hefesto-cli --new-project`
- **THEN** the two project folders SHALL be byte-identical

### Requirement: Template format and limits
A template SHALL be a folder holding `template.json` in the format `hefesto-template/1`, and the files it lists. `template.json` SHALL give the template id, title, description, kind (`empty-layout`, `analog-block`, `std-cell` or `shuttle`), the PDK family and variants, the files with their destinations, the top cell, the settings defaults, and for a shuttle template the shuttle program. Built-in templates are bundled; user templates are read from the user configuration folder.

The only placeholders SHALL be `{name}`, `{pdk}` and `{pdk_version}`, in destination names and in files marked for substitution. Templates are data: Hefesto SHALL NOT run anything they contain.

With `magic-compat` ON or OFF, a template SHALL be refused, with an `OPS-TEMPLATE` diagnostic naming the limit, if `template.json` exceeds 64 KiB or nesting depth 16, the template lists more than 256 files or more than 16 MiB in total, or a path is absolute, contains `..` or an empty segment, has a segment over 255 bytes or a length over 1 024 bytes, or passes through a symbolic link.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-148, docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-149)

#### Scenario: Path traversal in a user template
- **GIVEN** a user template whose file list has the destination `../../.profile`
- **WHEN** the templates are listed
- **THEN** the template SHALL be refused with an `OPS-TEMPLATE` diagnostic naming the path, and SHALL NOT be offered by the wizard

### Requirement: Tutorial format
A tutorial SHALL be a data file in the format `hefesto-tutorial/1`. Each step SHALL have text, an optional command hint and one check from this set: `paint_rect` (layer, size and tolerance), `cell_exists`, `selection_count`, `box_equals`, `drc_count`, `lvs_result`, `command_ran` and `file_exists`. Checks SHALL run on the editor state after each command, so that desktop input, touch and typed commands are treated alike. When a check fails, the tutorial SHALL explain the difference between the expected and the actual state.

The tutorials adapted from Magic's series SHALL use the bundled `scmos` technology; the other tutorials SHALL use sky130A. Tutorial text SHALL be kept by string id, for localization. With `magic-compat` ON or OFF, a tutorial file over 256 KiB, deeper than 16 levels or with more than 200 steps SHALL be refused with an `OPS-TUTORIAL` diagnostic naming the limit.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-151)

#### Scenario: Same check for typed and drawn input
- **GIVEN** a step that asks for a 2×2 µm metal1 square
- **WHEN** the user types `box 0 0 2um 2um` and `paint metal1` instead of drawing
- **THEN** the step SHALL pass

### Requirement: Command help in magic-compat mode
The structured help of each command SHALL be attached to the command's registration, and the dispatcher's usage errors and the command bar's completion hints SHALL read it.

With `magic-compat` ON, `help [pattern]` SHALL print Magic's output unchanged. `help -full <command>` SHALL print the structured help with `magic-compat` ON or OFF. With `magic-compat` OFF, `help <command>`, where `<command>` is the exact name of a command, SHALL print the structured help. `hefesto-cli --help <command>` and the help browser SHALL show the same text.

A test SHALL fail when a registered command has no help entry, when a help entry names a command that is not registered, or when an example in a help entry fails to run in a scratch session.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/TAPEOUT.md#Q-TAPEOUT-152)

#### Scenario: Magic help unchanged
- **GIVEN** `magic-compat` ON
- **WHEN** `help box` runs
- **THEN** the output SHALL equal Magic 8.3.694's output for the same command

#### Scenario: Structured help in both modes
- **WHEN** `help -full box` runs with `magic-compat` ON or OFF
- **THEN** it SHALL print the synopsis, the options with their defaults, the examples and the related commands of `box`
