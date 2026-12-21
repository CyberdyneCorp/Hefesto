# Digital Flow Block Import

## Purpose
Defines how Hefesto imports hardened digital blocks (macros) produced by the open digital flow (LibreLane, formerly OpenLane 2, built on OpenROAD) so that they can be viewed, placed and verified inside Magic-compatible layouts. A hardened block is a set of views: GDSII and LEF are essential, and DEF, netlists, SPICE, timing libraries, parasitics, delay files, constraints and metrics are optional. Hefesto keeps the block as a read-only vendor-style cell with two representations (abstract and full), maps its pins to Magic ports, and stores the views it does not interpret as attachments that travel with the block.

LibreLane reference: `librelane/librelane` @ `8494d4fea0ddd9bee12ea5e42a38b59438c2b128` (version 3.0.17). LibreLane references cite paths in that repository. Hefesto does not depend on LibreLane being installed to import a block.

This capability owns block import, the block manifest and block updates. Placing blocks in a top-level layout, power hookup, LVS with black boxes and exporting Hefesto layouts as macros belong to capability `digital-flow-mixed-signal`. Running the flow belongs to `digital-flow-run`; browsing run results belongs to `digital-flow-results`.

## Requirements

### Requirement: Import sources
Hefesto SHALL import a hardened block from any one of these sources:
- **Run output.** The `final/` directory of a LibreLane run (capability `digital-flow-run`). Each view is found in the subfolder named after its view identifier, and multi-corner views in `final/<view>/<corner>/`.
- **Macro declaration.** One entry of the `MACROS` dictionary of a LibreLane configuration file (`.json`, `.yaml` or `.yml`). The entry key is the block name. Its view fields are lists of paths (`gds`, `lef`, `vh`, `nl`, `pnl`, `spice`), corner-keyed dictionaries of path lists (`lib`, `spef`, `sdf`), or a single path (`json_h`). Paths with the `dir::` prefix SHALL resolve against the directory that holds the configuration file. Instance placements in the entry (`instances`) SHALL be ignored by import and offered to capability `digital-flow-mixed-signal`. The configuration SHALL be read with the readers of the configuration editor (capability `digital-flow-run` "Configuration editor") in read-only mode; a YAML configuration with a construct outside their subset SHALL refuse the import with `DIGITAL-CONFIG-001` naming the line and the construct (Q-DIGITAL-60).
- **Loose files.** A set of files the user selects. Each file's view is inferred from its extension (table below) and the user SHALL be able to correct the inference before import.

| View id | Extension(s) | Meaning | Required |
|---|---|---|---|
| `gds` | `.gds`, `.gds.gz`, `.gdsii` | GDSII stream of the block | yes (for the full representation) |
| `lef` | `.lef`, `.lef.gz` | LEF abstract of the block | yes |
| `def` | `.def` | Placed-and-routed DEF | no |
| `odb` | `.odb` | OpenROAD database | no (attachment only) |
| `mag` | `.mag` | Magic layout written by the flow | no |
| `nl` | `.nl.v`, `.v` | Gate-level Verilog netlist | no |
| `pnl` | `.pnl.v` | Powered gate-level Verilog netlist | no |
| `vh` | `.vh`, `.vh.gz` | Verilog header (black-box module) | no |
| `spice` | `.spice`, `.sp` | Extracted SPICE netlist | no |
| `cdl` | `.cdl` | CDL netlist | no |
| `lib` | `.lib`, `.lib.gz` | Liberty timing library, per corner | no |
| `spef` | `.spef`, `.spef.gz` | Parasitics, per corner | no |
| `sdf` | `.sdf` | Standard delay format, per corner | no |
| `sdc` | `.sdc` | Design constraints | no |
| `json_h` | `.json` (Yosys JSON header) | Powered netlist in JSON | no |
| `metrics` | `metrics.json` | Flow metrics of the run that produced the block | no |

When a run's `final/` holds several GDS variants (`gds`, `mag_gds`, `klayout_gds`), the `gds` folder SHALL be the primary GDS view and the others SHALL be stored as attachments. Import SHALL refuse a source that has no LEF view, matching LibreLane's rule that a macro needs at least one GDS and one LEF file; a source with LEF but no GDS SHALL import as abstract-only after a warning (see Q-DIGITAL-5). Gzip-compressed views SHALL be accepted for `gds`, `lef`, `vh`, `lib` and `spef`.

Compatibility: native

(LibreLane ref: librelane/config/variable.py:107-189, librelane/state/design_format.py:157-260, librelane/state/state.py:152-218, docs/source/usage/using_macros.md)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Import from a run's final directory
- **GIVEN** a LibreLane run of design `spm` whose `final/` holds `gds/spm.gds`, `lef/spm.lef`, `def/spm.def`, `pnl/spm.pnl.v`, `spef/nom_*/spm.nom.spef` and `metrics.json`
- **WHEN** the user imports that directory as a block
- **THEN** a block named `spm` SHALL be created with views `gds`, `lef`, `def`, `pnl`, `spef` (corner key `nom_*` preserved) and `metrics`

#### Scenario: Macro declaration without LEF
- **GIVEN** a `MACROS` entry `sram` with `"gds": ["dir::gds/sram.gds"]` and an empty `lef` list
- **WHEN** it is imported
- **THEN** import SHALL fail with a diagnostic stating that a LEF view is required, and no block SHALL be created

#### Scenario: MACROS entry in YAML outside the supported subset
- **GIVEN** a `config.yaml` whose `MACROS` entry `m` is written `m: &a` (an anchor) on line 2
- **WHEN** the entry is imported
- **THEN** import SHALL fail with `DIGITAL-CONFIG-001` naming line 2 and the anchor, and no block SHALL be created

### Requirement: Block storage and manifest
An imported block SHALL be stored in the project as a folder `blocks/<name>/` containing a manifest file `block.json` and a copy of every view. Each view SHALL be stored under `<view id>/`, and corner-keyed views under `<view id>/<corner key>/`, where any `*` in a corner key is stored as `_` in the folder name and kept unchanged in the manifest. Copies SHALL be byte-identical to their sources, including compression.

The block name SHALL be a Verilog simple identifier (`[A-Za-z_][A-Za-z0-9_$]*`, at most 128 bytes, not a Verilog keyword), because it is also the LEF macro name, the cell name, the `MACROS` key and the black-box module name; import SHALL refuse any other name with `DIGITAL-BLOCK-013`. Corner keys SHALL use only `[A-Za-z0-9_.*-]` and SHALL NOT consist only of dots, and import SHALL refuse a source in which two corner keys of one view map to the same folder name (Q-DIGITAL-13). Import SHALL also refuse, with `DIGITAL-BLOCK-013`, a source in which two files of one view (or of one corner) have the same file name, since both would be stored at the same path.

The manifest SHALL be UTF-8 JSON with this structure:

```ebnf
manifest   = "{" , '"hefesto_block": 1' , "," , '"name": ' , string ,
             "," , '"representation": ' , ( '"abstract"' | '"full"' ) ,
             "," , '"pdk": ' , pdk , "," , '"source": ' , source ,
             "," , '"views": ' , views ,
             [ "," , '"halo": ' , decimal ] ,
             [ "," , '"extraction": ' , ( '"abstract"' | '"transistor"' ) ] ,
             [ "," , '"checks": ' , checks ] , "}" ;
decimal    = '"' , digit , { digit } , [ "." , digit , { digit } ] , '"' ;   (* microns, non-negative *)
checks     = "[" , [ check , { "," , check } ] , "]" ;
check      = '{"check": ' , ( "1" | "2" | "3" | "4" | "5" ) , ', "severity": ' , ( '"warning"' | '"error"' ) ,
             ', "message": ' , string , "}" ;
pdk        = '{"name": ' , string , ', "version": ' , string , [ ', "scl": ' , string ] , "}" ;
source     = '{"kind": ' , ( '"run"' | '"macro"' | '"files"' ) , ', "origin": ' , string ,
             [ ', "librelane_version": ' , string ] , [ ', "run_tag": ' , string ] , "}" ;
views      = "{" , [ view_entry , { "," , view_entry } ] , "}" ;
view_entry = string , ": " , ( file_list | corner_map ) ;
corner_map = "{" , string , ": " , file_list , { "," , string , ": " , file_list } , "}" ;
file_list  = "[" , file , { "," , file } , "]" ;
file       = '{"path": ' , string , ', "sha256": ' , hex64 , ', "bytes": ' , integer , "}" ;
```

Writing rules:
- keys SHALL be written in the order of the grammar; view entries and corner keys SHALL be sorted by byte value; files keep their source order;
- indentation SHALL be two spaces per level, line endings LF, and the file SHALL end with one LF;
- every `path` SHALL be relative to the block folder, use `/` separators, and SHALL NOT be absolute or contain a `..` segment;
- `origin` records the source path as given at import time and is informative only;
- `hefesto_block` is the manifest format version. A reader SHALL refuse a manifest with a higher version than it supports, with a diagnostic naming both versions;
- `halo` is the placement halo of capability `digital-flow-mixed-signal` (default `"0"`), `extraction` the block's extraction mode of Requirement "Extraction with blocks" there (default `abstract`), and `checks` the findings of Requirement "Name and geometry consistency checks" in check order; each is written only when it differs from its default or, for `checks`, is not empty (Q-DIGITAL-14);
- a reader SHALL refuse a version-1 manifest with a member the grammar does not name, with a diagnostic naming the member.

Because blocks are stored inside the project, a project with blocks SHALL open on any platform without access to the original LibreLane run.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Corner key with wildcard
- **GIVEN** a LIB view with corner key `*_tt_025C_1v80` and file `spm.lib`
- **WHEN** the block is imported
- **THEN** the file SHALL be stored at `blocks/spm/lib/__tt_025C_1v80/spm.lib`, and the manifest SHALL list it under key `"*_tt_025C_1v80"`

#### Scenario: Manifest path escaping the block folder
- **WHEN** a project is opened whose `block.json` lists a view with path `../../etc/passwd`
- **THEN** the block SHALL be rejected with a diagnostic naming the offending path, and no file outside the block folder SHALL be read

#### Scenario: Halo written to the manifest
- **GIVEN** block `spm` with representation `full` and no stored halo
- **WHEN** the user sets its halo to 2.5 µm
- **THEN** `block.json` SHALL gain the member `"halo": "2.5"` after `views`, and no other member SHALL change

#### Scenario: Name that is not an identifier
- **GIVEN** a LEF whose only macro is named `my-block`
- **WHEN** it is imported
- **THEN** import SHALL fail with `DIGITAL-BLOCK-013`, and no folder SHALL be created

#### Scenario: Corner key made of dots
- **GIVEN** a `MACROS` entry whose `lib` view has the corner key `..`
- **WHEN** it is imported
- **THEN** import SHALL fail with `DIGITAL-BLOCK-013`, and no folder SHALL be created

#### Scenario: Two files with one name
- **GIVEN** loose files `a/spm.lef` and `b/spm.lef`, both of view `lef`
- **WHEN** they are imported together
- **THEN** import SHALL fail with `DIGITAL-BLOCK-013` naming `lef/spm.lef`

### Requirement: Name and geometry consistency checks
Before creating the block, import SHALL check that the views describe the same design:
1. The LEF SHALL contain a `MACRO` whose name equals the block name. When the LEF holds several macros and none matches, the user SHALL choose one.
2. The GDS SHALL contain a structure named like the block that is not referenced by any other structure in the file (a top structure).
3. When present, the DEF `DESIGN` name, the module name in `vh`, `nl` and `pnl`, and the top `.subckt` name in `spice`/`cdl` SHALL equal the block name.
4. The bounding box of the GDS top structure SHALL lie within the LEF macro box (`ORIGIN` and `SIZE`), allowing one manufacturing grid of tolerance on each side. The manufacturing grid comes from the PDK technology (capability `tech-loading-and-scaling`): the current `cifoutput` style's `gridlimit` in nanometres as written, 1 nm when absent, the same grid placement uses (Q-DIGITAL-48).
5. Every LEF `PIN` SHALL be found in each netlist view's port list, after the bus-bit mapping of "Pin mapping".

A failure of check 1 or 2 SHALL stop the import. Failures of checks 3 to 5 SHALL be reported as warnings that list every mismatch, and the user MAY proceed. The result of the checks SHALL be stored with the block and shown in the block inspector.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: GDS larger than the LEF box
- **GIVEN** LEF macro `spm` with `ORIGIN 0 0` and `SIZE 100 BY 80`, a manufacturing grid of 0.005 µm, and a GDS top structure `spm` whose bounding box is (0, 0)–(100.2, 80) µm
- **WHEN** the block is imported
- **THEN** a warning SHALL report that the GDS extends 0.2 µm beyond the LEF box on the right side, and the user MAY continue the import

#### Scenario: Netlist module name differs
- **GIVEN** a block `spm` whose `pnl` view declares `module spm_top`
- **WHEN** it is imported
- **THEN** a warning SHALL name `pnl` and `spm_top`, and the import SHALL be allowed to continue

### Requirement: Abstract and full representations
Each block SHALL have two representations of one cell named after the block, and exactly one SHALL be active at a time:
- **Abstract.** Built by reading the LEF view in creation mode (capability `lef-read`): the macro box, ports from `PIN` geometry, obstruction geometry from `OBS`, and the `LEFview` property. Downstream capabilities treat it as an abstract view.
- **Full.** Built by reading the GDS view in read-only mode (capability `gds-read`, Requirement "Read-only vendor views"), then annotating the top cell with the LEF view in annotation mode (capability `lef-read`, Requirement "Annotation of existing cells") so that ports, port order and LEF properties match the abstract. Subcells of the GDS, such as standard cells, SHALL also be read-only. Both reads SHALL run with `magic-compat` ON whatever the session setting, so both modes build the same cells (Q-DIGITAL-43).

Switching the active representation SHALL NOT change any instance's placement, transform, instance name or connections, and SHALL be recorded as one undoable operation. Switching from full to abstract SHALL keep the full representation's cell contents for the session, and switching back to full SHALL restore them without reading the GDS view again while the block's views (paths and hashes) are unchanged and the subcells they place are still loaded; otherwise the GDS view SHALL be read again (Q-DIGITAL-119). The default SHALL be `full` when a GDS view exists and `abstract` otherwise. The representation is chosen per block, not per instance, because both representations share one cell definition. GDS output (capability `gds-write`) SHALL be refused with error `DIGITAL-BLOCK-004` naming the block while a block that has a GDS view is shown abstract in the written hierarchy, because its cell then holds only LEF geometry (Q-DIGITAL-45).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Switching to abstract keeps placement
- **GIVEN** block `spm` in full representation, placed in cell `top` as instance `u_spm` with transform `(0 1 1000 / -1 0 2000)`
- **WHEN** the user switches `spm` to the abstract representation
- **THEN** `u_spm` SHALL keep the same transform and instance name, `spm` SHALL show only LEF pin and obstruction geometry, and one undo SHALL restore the full representation

#### Scenario: Switching back to full restores the held cell
- **GIVEN** block `spm` imported in the full representation and then switched to the abstract representation
- **WHEN** the user switches `spm` back to the full representation
- **THEN** the cell `spm` SHALL hold the same paint, labels, uses, instance names, properties and flags as after the import, and the GDS view SHALL NOT be read again; when a subcell of `spm` was deleted in between, or the block's views changed, the GDS view SHALL be read again

#### Scenario: GDS output of a block shown abstract
- **GIVEN** block `spm` with a GDS view, switched to the abstract representation and placed in cell `top`
- **WHEN** the user writes GDS for `top`
- **THEN** the write SHALL be refused with error `DIGITAL-BLOCK-004` naming `spm` and `block representation spm full`, no file SHALL be written, and after switching back to full the write SHALL succeed

### Requirement: Pin mapping
Block ports SHALL be derived from the LEF `PIN` statements:
- **Name.** The LEF pin name. Bus bits written `name[i]` in LEF SHALL match `name[i]` or `name<i>` in GDS labels and netlists, following the bracket substitution of capability `lef-read` (see Q-DIGITAL-6). Names escaped in DEF or Verilog (a leading `\` and a trailing space) SHALL be compared without the escape.
- **Order.** Port indices SHALL follow the LEF `PIN` order, starting at 1 for the first pin, as for creation mode in capability `lef-read`.
- **Direction and use.** `DIRECTION` (INPUT, OUTPUT, INOUT, FEEDTHRU, and OUTPUT TRISTATE) and `USE` (SIGNAL, POWER, GROUND, CLOCK, ANALOG) SHALL be kept as port attributes (capability `layout-labels-ports`).
- **Power pins.** Pins with `USE POWER` or `USE GROUND` SHALL be listed separately in the block inspector as the block's supply pins.

A LEF pin that has no matching label in the GDS SHALL still get port labels in the full representation, created from its LEF port geometry, and SHALL be reported as a warning. A GDS label that names no LEF pin SHALL remain a plain label and SHALL NOT become a port.

Compatibility: native

(LibreLane ref: librelane/steps/openroad.py:1234-1237)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Bus pin with angle-bracket GDS label
- **GIVEN** LEF pin `data[3]` with `DIRECTION INPUT` and a GDS label `data<3>` inside its port rectangle
- **WHEN** the block is imported in full representation
- **THEN** the label SHALL become a port named `data<3>` with direction input and the port index of `data[3]` in LEF pin order

#### Scenario: Supply pins
- **GIVEN** LEF pins `VPWR` (`USE POWER`) and `VGND` (`USE GROUND`)
- **WHEN** the block is imported
- **THEN** the inspector SHALL list `VPWR` and `VGND` as supply pins of the block

### Requirement: Read-only block cells
The cells of an imported block (the top cell and all its subcells) SHALL be read-only:
- editing commands that would change their paint, labels, subcells or properties SHALL fail with a diagnostic naming the block, and the cells SHALL be unchanged; a subcell of a full representation SHALL carry the property `HEFESTO_BLOCK_OF` naming the block it was read with (the first one, for a subcell shared by identical blocks), so that the diagnostic names the block for its subcells too (Q-DIGITAL-100);
- they SHALL NOT be queued for DRC when loaded, as specified for read-only cells by capability `gds-read`;
- writing GDS that contains a full-representation block SHALL copy the block's original GDS structure bytes (capability `gds-write`);
- saving the project SHALL NOT write `.mag` files for block cells; the block is reloaded from its stored views.

The user MAY detach a block, which creates an editable copy as ordinary cells under a new name and leaves the block unchanged. The copy SHALL be one cell holding the block's geometry with its subcells' geometry flattened in (the subcells are read-only cells that are never saved), the top cell's labels, and its properties except the block ones (Q-DIGITAL-56).

When the block's cell cannot be rebuilt (a stored view is missing or unreadable), the cell SHALL stay read-only and marked as the block, so it is never saved as a `.mag` file; a missing view file SHALL be found before the cell is changed.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Paint into a block cell
- **GIVEN** block `spm` loaded in full representation
- **WHEN** the user edits `spm` and paints `metal1`
- **THEN** the command SHALL fail with a diagnostic stating that `spm` is a read-only imported block, and `spm` SHALL be unchanged

#### Scenario: Paint into a subcell of a block
- **GIVEN** block `spm` loaded in full representation, with subcell `cell_a`
- **WHEN** the user edits `cell_a` and paints `metal1`
- **THEN** the command SHALL fail with `DIGITAL-BLOCK-008` stating that `cell_a` is a read-only cell of imported block `spm`, and `cell_a` SHALL be unchanged

#### Scenario: Detach a block
- **WHEN** the user detaches block `spm` as `spm_edit`
- **THEN** an editable cell `spm_edit` with the same geometry and ports SHALL be created, and block `spm` SHALL remain read-only and unchanged

#### Scenario: Detach a full block with subcells
- **GIVEN** block `spm` in its full representation, whose GDS places subcell `cell_a`
- **WHEN** the user detaches it as `spm_edit` and saves `spm_edit`
- **THEN** `spm_edit` SHALL hold `cell_a`'s geometry and no instance, and its `.mag` file SHALL name no subcell

#### Scenario: Stored view missing on a rebuild
- **GIVEN** block `spm` shown abstract whose stored `gds/spm.gds` was deleted
- **WHEN** the user switches it to full
- **THEN** the command SHALL fail, and `spm` SHALL keep its abstract geometry, stay read-only and keep `HEFESTO_BLOCK`

### Requirement: Attached views
Views that Hefesto does not interpret for layout (`lib`, `spef`, `sdf`, `sdc`, `odb`, `json_h`, `nl`, `vh`, `metrics` and secondary GDS variants) SHALL be kept as attachments of the block:
- they SHALL be preserved byte for byte, and their SHA-256 SHALL be checked when the project is opened; a mismatch SHALL be reported as a warning naming the file; a file on the local disk SHALL be hashed in pieces of 64 KiB, so the check holds one piece in memory whatever the file's size (up to the view-file limit of Requirement "Block import input limits"; Q-DIGITAL-101);
- the block inspector SHALL list each attachment with its view id, corner key, size and hash, and SHALL let the user reveal the file by printing its absolute path in the console and copying it to the clipboard, without starting a process (Q-DIGITAL-106);
- attachments SHALL be included when the block is exported again (capability `digital-flow-mixed-signal`, Requirement "Export for top-level digital flows");
- `pnl`, `spice` and `cdl` SHALL additionally be available to LVS (capability `digital-flow-mixed-signal`);
- the `metrics` attachment SHALL be shown in the inspector using the metric presentation of capability `digital-flow-results`.

Hefesto SHALL NOT perform static timing analysis with these views. See Q-DIGITAL-10.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Modified attachment
- **GIVEN** a project whose block `spm` has a `lib` attachment with a recorded SHA-256
- **WHEN** the file is edited outside Hefesto and the project is reopened
- **THEN** a warning SHALL name the file and state that its hash no longer matches the manifest, and the block SHALL still load

#### Scenario: Attachment larger than the hash piece
- **GIVEN** block `spm` with a `spef` attachment of 128 KiB and 3 bytes whose last byte was changed outside Hefesto
- **WHEN** the attachments are checked
- **THEN** the file SHALL be read in pieces of 64 KiB and the warning of "Modified attachment" SHALL name it

#### Scenario: Reveal an attached file
- **GIVEN** block `spm` with a `lib` attachment selected in the desktop block inspector
- **WHEN** the user presses Reveal file
- **THEN** the stored file's absolute path SHALL be printed in the console and copied to the clipboard, and no process SHALL be started (Q-DIGITAL-106)

### Requirement: DEF view inspection
When a block has a `def` view, the user SHALL be able to open it as a separate, read-only inspection cell named `<name>__def`. The cell SHALL be read with capability `def-read` using the PDK's technology LEF and standard-cell LEFs from the PDK store, with net annotation so that routed nets carry their names. The inspection cell SHALL NOT replace either representation and SHALL NOT be used for GDS output.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Open the DEF of a block
- **GIVEN** block `spm` with a `def` view and sky130A with `sky130_fd_sc_hd` installed in the PDK store
- **WHEN** the user opens the DEF view
- **THEN** a read-only cell `spm__def` SHALL be created whose routes carry net-name labels, and block `spm` SHALL be unchanged

### Requirement: Block update
When a block's source is still reachable, Hefesto SHALL offer to update the block from it. An update SHALL:
1. compare each source file's SHA-256 with the manifest and list added, removed and changed views;
2. compare the new LEF pin list with the current one and list pins that were added, removed, renamed by position, or moved (changed port geometry);
3. after confirmation, replace the views, rebuild both representations, and keep every instance's transform and instance name;
4. mark every instance of the block whose connections may have changed (any pin added, removed or moved) with a warning that remains until the user acknowledges it. The marks SHALL be stored in the parent cell's property `HEFESTO_BLOCK_STALE`, a Tcl list of instance names, so that they survive saving and reopening; acknowledging removes the name, and renaming or deleting an instance updates the list in the same undo group (Q-DIGITAL-15).

The update SHALL be one undoable operation. A failed consistency check that stops import (Requirement "Name and geometry consistency checks") SHALL also stop the update and leave the block unchanged. The replaced views are kept only until the next update of the block (Q-DIGITAL-47): undoing an earlier update whose kept views a later update replaced SHALL leave the block unchanged and SHALL record `DIGITAL-BLOCK-014` in the block's notes. A block imported from loose files records no source path per file, so its update SHALL stop with `DIGITAL-BLOCK-014` (Q-DIGITAL-55). A `HEFESTO_BLOCK_STALE` value that is malformed or over its limit SHALL be reported (`DIGITAL-BLOCK-002`, `DIGITAL-BLOCK-018`) and replaced (Q-DIGITAL-46).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Pin removed by an update
- **GIVEN** block `spm` with pins `a`, `b`, `y`, placed twice in `top`
- **WHEN** it is updated from a new run whose LEF has pins `a` and `y` only
- **THEN** the confirmation SHALL list `b` as removed, both instances SHALL keep their transforms, and both SHALL carry a connection-change warning after the update

#### Scenario: Undo of an earlier update
- **GIVEN** block `spm` updated from version 0 to 1 and then from 1 to 2
- **WHEN** the user undoes both updates
- **THEN** the first undo SHALL restore version 1, and the second SHALL leave version 1 in place with `DIGITAL-BLOCK-014` in the block's notes

### Requirement: Untrusted block views
Every view SHALL be read through the untrusted-input rules of capability `hefesto-security`. Importing a block SHALL NOT execute any script, configuration hook or command found in its views or in the LibreLane configuration it came from. A `MACROS` entry is read as data only; LibreLane preprocessor expressions other than `dir::` (for example `ref::`, `refg::`, `expr::` and `pdk_dir::`) SHALL be reported as unsupported in import and the affected view SHALL be skipped with a warning.

Compatibility: native

(LibreLane ref: librelane/config/preprocessor.py:223-300)

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Unsupported preprocessor expression
- **GIVEN** a `MACROS` entry whose `lef` list is `["refg::$DESIGN_DIR/lef/spm.lef"]`
- **WHEN** it is imported
- **THEN** a diagnostic SHALL state that `refg::` is not supported in block import, and the import SHALL fail because no LEF view remains

### Requirement: Block discovery and loading
When a project opens, Hefesto SHALL index every `blocks/*/block.json` by reading only the manifests, and SHALL load a block's views the first time a cell lookup asks for the block's name. Block names SHALL be looked up before the cell search path, so a `use` of a block in a `.mag` file SHALL resolve to the block on every machine. A project cell file with a block's name SHALL be ignored with warning `DIGITAL-BLOCK-012` naming both files. A manifest that fails to read SHALL leave that block unavailable with a diagnostic, and the rest of the project SHALL open (Q-DIGITAL-12).

In the desktop, the folder indexed at startup SHALL be the startup's project folder (the working directory), indexed on the first frame and followed by the attachment hash check on the job host (Q-DIGITAL-89). The Blocks panel SHALL list an unavailable block with a warning count of 1 and show its manifest diagnostic in the inspector (Q-DIGITAL-94). Import Block SHALL commit the import plan made off the UI thread and echo the equivalent `block import` line in the console; that echo SHALL NOT be replayed from the command log (Q-DIGITAL-93).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Block loaded on first use
- **GIVEN** a project with blocks `spm` and `sram` stored under `blocks/`, whose top cell uses only `spm`
- **WHEN** the project opens and the top cell is displayed
- **THEN** both manifests SHALL be indexed, the views of `spm` SHALL be read, and no view file of `sram` SHALL be read

#### Scenario: Cell file shadowed by a block
- **GIVEN** a project with block `spm` and a file `spm.mag` in the project folder
- **WHEN** a cell uses `spm`
- **THEN** the block SHALL be used, and warning `DIGITAL-BLOCK-012` SHALL name `spm.mag` and `blocks/spm/block.json`

#### Scenario: Unavailable block in the Blocks panel
- **GIVEN** a project whose `blocks/sram/block.json` cannot be read
- **WHEN** the desktop opens it
- **THEN** the Blocks panel SHALL list `sram` with a warning count of 1, and its inspector SHALL show the manifest diagnostic (Q-DIGITAL-94)

### Requirement: Block cell names and shared subcells
Subcells of different blocks with the same name SHALL be shared when the SHA-256 of their GDS structure records is equal. When they differ, Hefesto SHALL refuse to load the full representation of the block read second, SHALL keep that block in its abstract representation, and SHALL report `DIGITAL-BLOCK-016` naming the block, each clashing cell and both GDS files. A block subcell whose name equals an ordinary project cell SHALL be handled the same way. Import SHALL warn when the new block's subcells clash with blocks or cells already in the project (Q-DIGITAL-16).

A block whose manifest PDK name differs from the project technology's PDK, or loaded in a project without a PDK, SHALL NOT be loaded or placed, with `DIGITAL-BLOCK-017`. A block whose PDK name matches but whose version differs SHALL load with a warning that the block inspector also shows (Q-DIGITAL-17); the warning, and the load notes `DIGITAL-BLOCK-004` and `DIGITAL-BLOCK-016`, SHALL be reported however the block is loaded (by a cell lookup, by `block place` or by a block command), and again on each placement.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Shared standard cells
- **GIVEN** blocks `spm` and `ctrl`, both hardened with `sky130_fd_sc_hd` from the same PDK version, both containing structure `sky130_fd_sc_hd__inv_1` with identical bytes
- **WHEN** both are placed in `top` in their full representation
- **THEN** one cell `sky130_fd_sc_hd__inv_1` SHALL serve both blocks and no diagnostic SHALL be reported

#### Scenario: Differing subcell
- **GIVEN** blocks `spm` and `ctrl` whose structures `sky130_fd_sc_hd__inv_1` differ
- **WHEN** `ctrl` is loaded after `spm`
- **THEN** `ctrl` SHALL stay abstract and `DIGITAL-BLOCK-016` SHALL name `ctrl`, `sky130_fd_sc_hd__inv_1` and both GDS files

#### Scenario: Block for another PDK
- **GIVEN** a block whose manifest PDK is `gf180mcuD` in a project whose technology is sky130A
- **WHEN** the user places it
- **THEN** placement SHALL be refused with `DIGITAL-BLOCK-017`

### Requirement: Block import input limits
Block import, update and loading SHALL enforce these limits in both `magic-compat` modes (Q-DIGITAL-18). At a limit the operation SHALL stop with `DIGITAL-BLOCK-018`, naming the limit and the value, SHALL write nothing, and SHALL leave any existing block unchanged. The GDS, LEF, DEF and netlist readers keep their own limits.

| input | limit |
|---|---|
| `block.json` | 1 MiB |
| views per block; files per view; corner keys per view | 32; 64; 64 |
| one copied view file; one block in total | 8 GiB; 32 GiB |
| LEF pins per block | 200,000 |
| LibreLane configuration file read for a `MACROS` entry (JSON or YAML) | 16 MiB, nesting depth 64, 100,000 keys, 4,096 `MACROS` entries |
| `HEFESTO_BLOCK_STALE` property value | 1 MiB |
| LEF view text, after gzip inflation, read for the checks, the pin map and update | 1 GiB |
| GDS references (`SREF`/`AREF`) in the structure scan of a block's GDS view | 20,000,000 |

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Oversized manifest
- **WHEN** a project is opened whose `blocks/spm/block.json` is 2 MiB
- **THEN** block `spm` SHALL be unavailable with `DIGITAL-BLOCK-018` naming the 1 MiB limit, and the rest of the project SHALL open

### Requirement: Block commands
Blocks SHALL be available to scripts and the console through the command `block` (Q-DIGITAL-11):
- `block import <source> [-macro <name>] [-view <file> <view id>]...` imports from a run's `final/` directory, a configuration file's `MACROS` entry, or loose files;
- `block update <name> [-yes]`, `block detach <name> <new name>`, `block list`, `block info <name>` and `block representation <name> abstract|full`;
- `block extraction <name> [abstract|transistor]`, which answers the block's extraction mode after setting it (capability `digital-flow-mixed-signal`, Requirement "Extraction with blocks"; Q-DIGITAL-97);
- the subcommands `place`, `halo`, `supply`, `check`, `symbol`, `export` and `pdn` of capability `digital-flow-mixed-signal`.

`hefesto-cli --block-import <source> [--name <n>]` SHALL import headless, with exit status 0 on success and 1 on failure. Results of `list` and `info` SHALL be Tcl lists. The commands that capability `digital-flow-block-import` or `digital-flow-mixed-signal` makes desktop-only SHALL fail on iPadOS with the diagnostic of Requirement "Platform availability".

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Representation switch from a script
- **GIVEN** block `spm` in its full representation
- **WHEN** a script runs `block representation spm abstract`
- **THEN** `spm` SHALL switch to its abstract representation as one undoable operation, and `block info spm` SHALL report `representation abstract`

### Requirement: Platform availability
Importing and updating blocks SHALL be available in the desktop app on Linux and macOS. On iPadOS, import and update SHALL be unavailable, and their controls SHALL follow capability `hefesto-ipad-feature-scope`, Requirement "Graceful handling of desktop-only features". Blocks already stored in a project SHALL load, display, switch representation and be placed on every platform, because they need only file reading. See Q-DIGITAL-1.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-17)

#### Scenario: Block in a project opened on iPad
- **GIVEN** a project created on macOS with block `spm` stored under `blocks/spm/`
- **WHEN** it is opened on iPadOS
- **THEN** `spm` SHALL load in its stored representation, and the import and update commands SHALL be reported as available only in the desktop app
