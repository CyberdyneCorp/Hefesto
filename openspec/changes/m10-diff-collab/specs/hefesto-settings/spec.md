## MODIFIED Requirements

### Requirement: Project files
A project SHALL be a folder with a `hefesto.project` file. The file SHALL record:
- the PDK name and version
- the cell search paths, relative to the project
- project settings, including the reference-tool compatibility settings `magic-compat`, `netgen-compat` and `xschem-compat` (capability `hefesto-magic-compat-mode`), `script-strict` (capability `hefesto-diagnostics`), "portable netlist paths" for schematic netlists (capability `schematic-netlisting`, Requirement "Netlist file structure"; default off) and the global nets and power names (requirement "Global nets and power names")

The file SHALL be text, with deterministic key order, so that it diffs well under version control.

Open documents and window layout are per-user state. They SHALL be stored in `.hefesto/workspace.json` inside the project folder, not in `hefesto.project`, so that opening, closing or arranging windows never changes a file meant for version control (Q-COLLAB-17). When a project whose `hefesto.project` still holds open documents or window layout is opened, Hefesto SHALL use them once and move them to `.hefesto/workspace.json` at the next save of the project.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-8; docs/decisions/open-questions/COLLAB.md#Q-COLLAB-17)

#### Scenario: Reopen project
- **WHEN** a project folder is opened on another device
- **THEN** the same PDK, search paths and settings SHALL be applied

#### Scenario: Window layout does not change the project file
- **GIVEN** a project whose `hefesto.project` is committed in git
- **WHEN** the user opens two cells, rearranges the windows and quits
- **THEN** `hefesto.project` SHALL be byte-identical to the committed version, and the window state SHALL be in `.hefesto/workspace.json`

#### Scenario: Old project file migrated
- **GIVEN** a `hefesto.project` written before this change, with an open-documents list
- **WHEN** the project is opened and then saved
- **THEN** the documents SHALL be reopened, and after the save the list SHALL be in `.hefesto/workspace.json` and no longer in `hefesto.project`
