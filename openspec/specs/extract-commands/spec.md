# Extract Commands

## Purpose

Defines the `extract` command family: which cells are extracted and when (incremental, all, single cell, parents), extraction options (`do`/`no`), their defaults (including the start-up value of `fringehalo`; the tech-format rule that resets it on technology load is owned by `extract-tech-section`), warnings, styles, side halo and step size overrides, output path and `.ext` file location, permanent and temporary unique naming, path-length (`length`) extraction, and cell properties that change extraction. The result of extraction is specified by the other `extract-*` capabilities. On hosts without a command line (iPadOS), the same operations SHALL be offered through the application's interaction surface; the command syntax below is the reference for scripting.

## Requirements

### Requirement: Command syntax and option matching

The command SHALL be `extract [list|listall] [OPTION [ARGS...]]` with OPTION one of `all, cell, do, halo, help, length, no, parents, path, showparents, stepsize, style, unique, warn`, matched case-insensitively by unique prefix (an exact match wins). An unknown or ambiguous option SHALL report `"<opt>" isn't a valid extract option.  Type "extract help" for a list of valid options.` and do nothing. A first argument beginning with `list` (or `listall`) SHALL select list-style results for `path` and `style` and be removed before matching. All options except `style` and `help` SHALL require a current layout window or box-tool cell to determine the root cell (`Point to a window first` otherwise). Wrong argument counts SHALL report `Wrong number of arguments in "extract" command.  Try "extract help" for help.` A `list` or `listall` word with nothing after it is a wrong argument count: it SHALL report that message and do nothing else, in both `magic-compat` settings (Q-EXTRACT-28, resolution: fix; Magic looks up the missing argument and crashes).
Compatibility: behavioral (operations); informative (message text)

(Magic ref: commands/CmdE.c:1064-1220, utils/lookup.c:58-160)

#### Scenario: Ambiguous prefix
- **GIVEN** the command `extract s`
- **WHEN** it is executed
- **THEN** it reports that `s` isn't a valid extract option (it matches `showparents`, `stepsize`, `style`)

#### Scenario: List with no option
- **GIVEN** the command `extract list` or `extract listall` with nothing after it, with `magic-compat` ON or OFF
- **WHEN** it is executed
- **THEN** it reports `Wrong number of arguments in "extract" command.  Try "extract help" for help.` and does nothing else

### Requirement: Incremental extraction

`extract` with no option SHALL extract the root cell's tree incrementally: the root cell MUST be named (`Please name the cell before extracting.` otherwise); all cell timestamps SHALL first be brought up to date; then each cell in bottom-up order (see `extract-hierarchy`) SHALL be re-extracted only if its `.ext` file cannot be opened for reading, its first line is not `timestamp <N>`, or N differs from the cell's timestamp. Cells not re-extracted SHALL still have their isolated substrate regions prepared (see `extract-substrate`) so that parents are extracted correctly.

A `.ext` file SHALL be written completely or not at all, in both `magic-compat` settings (Q-EXTRACT-27, resolution: fix; see "Output path and file location"). A run that is cancelled or fails while a cell is extracted SHALL leave that cell's previous `.ext` file, if any, unchanged, so the timestamp check above never accepts a truncated file. Magic writes the header first and leaves the truncated file behind, which the next `extract` treats as current.
Compatibility: behavioral

(Magic ref: extract/ExtMain.c:879-920, extract/ExtMain.c:931-960, extract/ExtCell.c:89-95, extract/ExtCell.c:99-116, extract/ExtCell.c:515-531, extract/ExtMain.c:295-296)

#### Scenario: Unchanged child skipped
- **GIVEN** a parent and a child, both previously extracted, and an edit only in the parent
- **WHEN** `extract` runs
- **THEN** only the parent's `.ext` file is rewritten

#### Scenario: Cancelled run keeps the previous file
- **GIVEN** a cell `top` with a current `top.ext` and an edit in `top`
- **WHEN** `extract` is cancelled while `top` is being extracted
- **THEN** `top.ext` is byte-identical to the file before the run, no temporary file remains, and the next `extract` re-extracts `top` because its timestamp differs

### Requirement: Extract all, cell, parents and showparents

`extract all` SHALL extract every cell of the root's tree regardless of timestamps (root must be named). `extract cell NAME` SHALL extract only the currently selected cell into the file `NAME.ext` (children are not extracted but their substrates are prepared; path-length extraction is not done), followed by full R-C extraction of that cell when option `extresist` is on; with no selection it SHALL report `No cell selected`. `extract parents` SHALL extract the selected cell and every cell that uses it directly or indirectly: the cells are collected depth-first from the selected cell through its parents and processed in Magic's stack order, last collected first, so the topmost parent comes first and the selected cell last; the children of the selected cell are not extracted but their substrates are prepared. `extract showparents` SHALL print, without extracting, the names of the cells `parents` would extract, comma-separated, in that order.
Compatibility: behavioral

(Magic ref: commands/CmdE.c:1220-1310, extract/ExtMain.c:250-460, extract/ExtMain.c:620-700)

#### Scenario: Show the parents of a leaf
- **GIVEN** a cell `top` that uses a cell `leaf`, and an instance of `leaf` selected
- **WHEN** `extract showparents` runs
- **THEN** it prints `top, leaf` and writes no file

#### Scenario: Extract a single cell into a named file
- **GIVEN** a selected instance of cell `inv`
- **WHEN** `extract cell myinv` runs
- **THEN** the file `myinv.ext` is written with the content of `inv`'s extraction and no child `.ext` files are written

### Requirement: Cell properties affecting extraction

A cell with property `noextract` set to true SHALL NOT be extracted (only its substrate is prepared). A cell with property `LEFview` true SHALL be written with an `abstract` record, without a designated substrate node, without duplicate-label warnings and without unique renaming. A cell with property `parameter` SHALL get a `parameters :<cell> <value>` header record. A cell with property `device` SHALL be written as a single device (see `extract-devices`).
Compatibility: exact

(Magic ref: extract/ExtCell.c:84-88, extract/ExtBasic.c:295-310, extract/ExtCell.c:594-606, extract/ExtUnique.c:115-116)

#### Scenario: Abstract cell
- **GIVEN** a cell with `LEFview` true containing two unconnected pins labeled `A`
- **WHEN** it is extracted
- **THEN** the file contains `abstract`, both nodes are written, and no duplicate-label warning is issued

### Requirement: Extraction options

`extract do OPT` / `extract no OPT` SHALL enable / disable an option, OPT matched by unique prefix among: `adjust`, `all`, `capacitance`, `corners [k]`, `coupling`, `extresist`, `length`, `local`, `lumped`, `labelcheck`, `aliases`, `unique [notopports]`, `resistance`, `fringehalo`. With no OPT the current settings SHALL be listed. `all` SHALL denote exactly {adjust, capacitance, coupling, lumped, length, unique}; it SHALL NOT include fringehalo, corners, labelcheck, aliases, extresist or the notopports modifier. `resistance` SHALL be a synonym of `extresist` (full R-C extraction, capability `extresist-command`); `lumped` selects lumped resistance. `corners K` SHALL also set the corner factor to K (parsed as a double; non-numeric gives `Usage:  extract do corners [value]` and no change). `unique notop...` (first 5 characters `notop`) SHALL set both `unique` and `notopports`; `extract no unique notopports` SHALL clear both. Any other word after `unique` SHALL print `Usage:  extract do unique [notopports]`; what follows depends on the `magic-compat` setting (Q-EXTRACT-38, resolution: compat, approved 2026-11-25): with it ON, as in Magic, the table index of `unique` (DOUNIQUE = 11 = 0xb) is then applied as an option bit mask, so `do` sets and `no` clears adjust, capacitance and lumped resistance; with it OFF nothing else changes. `local` SHALL be a synonym for `extract path .` (do) / `extract path none` (no).
Compatibility: behavioral

See Q-EXTRACT-14.

(Magic ref: commands/CmdE.c:1395-1490, extract/extract.h:70-96)

#### Scenario: Fringehalo independent of all
- **GIVEN** a format-35 technology is loaded
- **WHEN** the user runs `extract no all` then `extract do capacitance`
- **THEN** `fringehalo` is still on and `coupling` is off

#### Scenario: Corner factor
- **GIVEN** the command `extract do corners 0.8`
- **WHEN** it is executed
- **THEN** corner extraction is on with factor 0.8

#### Scenario: A bad word after unique with magic-compat ON
- **GIVEN** `magic-compat` ON and the default options
- **WHEN** the user runs `extract no unique foo`
- **THEN** `Usage:  extract do unique [notopports]` is printed and adjust, capacitance and lumped resistance are off (Q-EXTRACT-38)

#### Scenario: A bad word after unique with magic-compat OFF
- **GIVEN** `magic-compat` OFF and the default options
- **WHEN** the user runs `extract no unique foo`
- **THEN** the usage line is printed and every option keeps its value (Q-EXTRACT-38)

### Requirement: Option defaults

At program start the options SHALL be: adjust, capacitance, coupling, lumped, length, unique, fringehalo, labelcheck and aliases on; corners (factor 1.0), extresist and notopports off; warnings `dup` and `fets` on and `labels` off; no extraction path. Each time a technology is loaded, `fringehalo` SHALL be set from the tech format (on iff format ≥ 34, see `extract-tech-section`); changing the extract style SHALL NOT change any option.
Compatibility: exact

(Magic ref: extract/ExtMain.c:56-70, extract/ExtTech.c:3574-3587)

#### Scenario: Old tech file disables fringe halo
- **GIVEN** a tech file with `format 33`
- **WHEN** it is loaded and `extract do` is run without arguments
- **THEN** the listing shows `no fringehalo`

### Requirement: Warnings

`extract warn [no] OPT` with OPT among `all, dup, fets, labels` SHALL enable/disable the corresponding warning class (`all` = all three); with no argument the enabled classes SHALL be listed. `dup` controls duplicate-label feedback, `fets` malformed-device feedback, `labels` feedback when a node name had to be found the hard way.
Compatibility: behavioral

(Magic ref: commands/CmdE.c:1360-1394)

#### Scenario: Disable device warnings
- **GIVEN** `extract warn no fets`
- **WHEN** a cell with a transistor missing a terminal is extracted
- **THEN** no feedback is created for it, but its device record is still written

### Requirement: Style, halo and step size

`extract style` SHALL print the current style (with `listall`, all styles); `extract style NAME` SHALL select the unique style whose name has NAME as prefix (`Extraction style "<n>" is ambiguous.` / `"<n>" is not one of the extraction styles Magic knows.` otherwise) and reload it (see `extract-tech-section`). `extract halo [D]` SHALL print the side halo in internal units or set it to D (any distance syntax of `cmd-coordinates-and-units`, must be ≥ 0); `extract stepsize [D]` likewise for the step size (must be > 0). These overrides SHALL change the loaded style in place (the session's current style is replaced by a copy with the new value), in both `magic-compat` settings (Q-EXTRACT-25, resolution: replicate): a grid rescale SHALL scale them like any other style value, and selecting or reloading a style, or loading a technology, SHALL restore the tech-file values.
Compatibility: behavioral

(Magic ref: commands/CmdE.c:1241-1300, extract/ExtTech.c:770-806, extract/ExtTech.c:1084-1109, extract/ExtTech.c:4038-4039)

#### Scenario: Halo override
- **GIVEN** a style with `sidehalo 4` on a 1:1 grid
- **WHEN** `extract halo 8` is run and a cell extracted
- **THEN** sidewall coupling is searched up to 8 units and the hierarchical halo is 9

#### Scenario: Halo override survives a rescale, not a style reload
- **GIVEN** a style with `sidehalo 4` on a 1:1 grid and `extract halo 8`
- **WHEN** the grid is rescaled to 2 internal units per lambda
- **THEN** the halo is 16 units
- **AND** after `extract style` reselects the style the halo is the tech-file value again, 8 units on the rescaled grid

### Requirement: Output path and file location

`extract path DIR` SHALL set the output directory; `none`, `(none)` or `null` (case-insensitive) SHALL clear it; with no argument the path SHALL be printed (`(none)` when unset). The `.ext` file of a cell SHALL be located as follows: with path `.`, `<cellname>.ext` in the current directory; with another path, `<path>/<cellname>.ext`, creating the directory (mode 0755) when missing and falling back to the current directory when creation fails (`Path "<p>" does not exist;  saving locally.`); with no path, next to the cell's `.mag` file (its file name with the extension replaced by `.ext`), or `<cellname>.ext` for a cell never saved. With `magic-compat` ON the path and the cell name are joined as Magic's `sprintf("%s/%s")` joins them, so a path with a trailing slash gives `<path>/<cellname>.ext` with a doubled slash (`ext//top.ext`), which the `Extracting <cell> into <file>:` message shows; with it OFF they are joined with one separator (Q-EXTRACT-44). If that file cannot be opened for writing, the writer SHALL retry `<basename>.ext` in the current directory unless a `<basename>.mag` exists there, and otherwise report `Cannot open output file` and skip the cell.

On desktop hosts (macOS, Linux) this SHALL be exactly Magic's behaviour. On iPadOS and any other sandboxed host (X-4) the current directory SHALL be the project folder, the session working directory granted to the sandbox; relative paths resolve against it, directories SHALL be created through the file-coordination service with no POSIX mode, and a path outside the granted roots SHALL fail as unwritable, with the same `Cannot open output file` outcome. Messages are Magic's text on every host (Q-EXTRACT-11, resolution: platform).

The file SHALL be written completely or not at all, in both `magic-compat` settings (Q-EXTRACT-27, resolution: fix). After the target path is resolved as above, the writer SHALL write the file under a temporary name in the directory of that path and rename it over the target only after the cell's last record. When the target is a symbolic link, the link SHALL be resolved and its target replaced, so the link survives, as when Magic writes through it. On cancel or error the temporary file SHALL be removed and the previous file, if any, left unchanged. If no temporary file can be created in that directory, the writer SHALL write the target in place, as Magic does. On sandboxed hosts the temporary file and the rename go through the file-coordination service. An uninterrupted run SHALL give the same bytes, file names and console output as Magic.
Compatibility: behavioral

(Magic ref: extract/ExtCell.c:99-116, extract/ExtCell.c:152-250, extract/ExtTech.c:705-730)

#### Scenario: Path directory created
- **GIVEN** `extract path ext/` and no `ext/` directory
- **WHEN** a cell `top` is extracted
- **THEN** the directory `ext/` is created and `ext/top.ext` is written

#### Scenario: Trailing slash in the path with magic-compat ON
- **GIVEN** `magic-compat` ON and `extract path ext/`
- **WHEN** a cell `top` is extracted
- **THEN** the file is named `ext//top.ext`, as in Magic (Q-EXTRACT-44)

#### Scenario: Trailing slash in the path with magic-compat OFF
- **GIVEN** `magic-compat` OFF and `extract path ext/`
- **WHEN** a cell `top` is extracted
- **THEN** the file is named `ext/top.ext` (Q-EXTRACT-44)

#### Scenario: Path outside the sandbox
- **GIVEN** a sandboxed host and `extract path /tmp/ext` outside the granted roots
- **WHEN** a cell `top` is extracted
- **THEN** the fallback `top.ext` in the project folder is written if it can be opened, and otherwise `Cannot open output file` is reported and the cell is skipped

#### Scenario: Cancelled extraction leaves no truncated file
- **GIVEN** `extract path ext/` and an existing `ext/top.ext`
- **WHEN** `extract all` is cancelled after the header of `top` is written
- **THEN** `ext/top.ext` is unchanged and no temporary file is left in `ext/`

### Requirement: Unique command and temporary unique option

`extract unique [OPT]` with OPT among `all` (default), `#`, `noports`, `notopports` SHALL permanently rename duplicate labels of every cell in the tree, bottom-up (see `extract-nodes-and-labels` for the rules; `notopports` applies `all` to every cell except the root); if option `unique` was on it SHALL be turned off with `Warning:  Extract option "do unique" disabled because "extract unique" was run.` When option `unique` is on, every extracted cell SHALL be renamed temporarily at the start of its extraction (with `notopports`, the root cell keeps duplicated port names) and the renaming SHALL be reverted after the extraction run.
Compatibility: behavioral (renaming rules are exact, see `extract-nodes-and-labels`)

(Magic ref: extract/ExtMain.c:370-430, extract/ExtCell.c:500-517, extract/ExtMain.c:744-760)

#### Scenario: Permanent unique
- **GIVEN** two unconnected `net1` labels and no ports
- **WHEN** `extract unique` runs
- **THEN** one label is permanently renamed `net1_uq0` and `do unique` is off afterwards

### Requirement: Path length extraction

`extract length driver NAME...` and `extract length receiver NAME...` SHALL add hierarchical terminal names (relative to the root) to the driver and receiver tables; `extract length clear` SHALL empty both. When option `length` is on and the root cell is extracted, for every driver whose label is found, the net through the driver SHALL be flattened, every receiver label on that net found, and for each driver label and receiver label a record `distance <driver> <receiver> <min> <max>` SHALL be written, where min and max are the shortest and longest path lengths (internal units) from driver to receiver accumulated by flooding the net's tiles, each tile crossing costing the Manhattan distance between the midpoints of its entry and exit boundaries (plus the tile's width or height when entry and exit lie on the same side).

The flood SHALL be Magic's, tile for tile, in both `magic-compat` settings, so `distance` min and max are byte-identical (Q-EXTRACT-12, resolution: replicate; the tile decomposition and enumeration order are fixed by Q-EXTRACT-5):

- The net is yanked flat into a scratch cell. For each plane that the driver label's type connects to, in increasing plane number, every unmarked tile of a connecting type touching the label rectangle expanded by 1 starts a flood.
- The flood is depth-first. Visiting a tile marks it. If the tile touches the receiver label and connects to its type, the distance to the point of the label rectangle closest to the entry point is computed, min and max are updated, and the flood does not continue from that tile.
- Otherwise the neighbours are walked in the order top (right to left), right (top to bottom), bottom (left to right), left (bottom to top); each unmarked neighbour of a connecting type is entered at the midpoint of the shared boundary.
- Then, for a contact type, the tile at the same lower-left point on each other plane the contact connects to is entered at the same point and distance when its client is still unset (`CLIENTDEFAULT`) and its type connects. For any type with connections on other planes, those planes are searched over the tile's area expanded by 1 for unmarked connecting tiles, each entered at the current point when it overlaps the tile and otherwise at the midpoint of the clipped boundary.
- Marks are kept until every start tile under the driver label has been flooded, and cleared only then, so a tile is reached by the first path that arrives and only first-arrival paths reach the receiver and set min and max.
- Distances are integer arithmetic.

Distances are summed in 64 bits and the flood keeps no recursion depth, in both `magic-compat` settings (Q-EXTRACT-43, resolution: fix; Magic's 32-bit sums overflow and its recursion can exhaust the stack). With `magic-compat` ON a receiver label is listed once for each yanked tile whose area, grown by one unit at the top and right, it touches, and each listing gets its own `distance` record, as in Magic; with it OFF each receiver label is listed once (Q-EXTRACT-42, resolution: compat). A driver label on space gets no `distance` record in either mode, where Magic prints the previous pair's values or uninitialised ones (Q-EXTRACT-43). A driver name that matches no label prints `Can't find terminal "<name>"` (EXTRACT-LEN-001) and gets no record. A driver label on a tile's outer corner starts no net, as in Magic (the connect search's corner rule).
Compatibility: exact

(Magic ref: extract/ExtLength.c:147-310, extract/ExtLength.c:640-1040, extract/ExtCell.c:542-544)

#### Scenario: Straight wire
- **GIVEN** a single metal1 wire (0,0)-(100,4) with driver label `d` at the left end and receiver label `r` at the right end, `extract length driver d`, `extract length receiver r`
- **WHEN** the root cell is extracted with option `length` on
- **THEN** a record `distance d r <min> <max>` with min ≈ max ≈ 100 is written (verify against Magic)

#### Scenario: Receiver on the shared corner of two yanked tiles (magic-compat ON)
- **GIVEN** a receiver label that touches two yanked tiles of the driver's net (each tile grown by one unit at the top and right), and `magic-compat` ON
- **WHEN** the root cell is extracted with option `length` on
- **THEN** two identical `distance` records are written for that driver and receiver, as in Magic (Q-EXTRACT-42)

#### Scenario: Receiver on the shared corner of two yanked tiles (magic-compat OFF)
- **GIVEN** the same layout with `magic-compat` OFF
- **WHEN** the root cell is extracted with option `length` on
- **THEN** one `distance` record is written for that driver and receiver (Q-EXTRACT-42)

#### Scenario: Driver label on space
- **GIVEN** a driver label whose rectangle lies on space, in either `magic-compat` setting
- **WHEN** the root cell is extracted with option `length` on
- **THEN** no `distance` record is written for that driver label, where Magic prints stale or uninitialised values (Q-EXTRACT-43)

#### Scenario: Path length beyond the 32-bit range
- **GIVEN** a metal1 net from driver `d` at (-10^9, 2) along a 2·10^9-long wire, up 92 and back along a second 2·10^9-long wire to receiver `r` at (-10^9, 98), in either `magic-compat` setting
- **WHEN** the root cell is extracted with option `length` on
- **THEN** the record is `distance d r 4000000092 4000000092`, summed in 64 bits (Q-EXTRACT-43)

#### Scenario: A net of many tiles floods without recursion
- **GIVEN** a metal1 staircase of 60000 tiles, one per row, with driver `d` at the bottom and receiver `r` at the top, in either `magic-compat` setting
- **WHEN** the root cell is extracted with option `length` on
- **THEN** the flood completes and one `distance` record is written (with `magic-compat` OFF), with no stack exhaustion (Q-EXTRACT-43)

### Requirement: Progress and summary messages

For each extracted cell the system SHALL report `Extracting <cell> into <file>:` and, when there were errors or warnings, `<cell>: N error(s) M warning(s)`; at the end of a run `Total of N error(s) (check feedback entries).` and `Total of M warning(s).` Long extractions MAY report `Completed N%` progress. Errors and warnings SHALL also be recorded as feedback areas on the layout. On the desktop, while an extraction started from the console or the top bar's Extract button runs, Ctrl-C and a click on the Interrupt card SHALL cancel the extraction job first and then interrupt the console command that started it, in both `magic-compat` settings (M7-R8-1, approved 2026-11-29; a front-end behaviour with no Magic counterpart): the run polls the host (a progress tick that lets the window draw a frame and take the key or the click) at each cancel check, between cells and between the passes of a cell, and stops at the first check after the request; every `.ext` file it had not finished keeps its previous contents and no temporary file remains (see "Incremental extraction"), and the console reports the interrupted command.
Compatibility: informative

(Magic ref: extract/ExtCell.c:96-125, extract/ExtMain.c:760-775, extract/ExtSubtree.c:262-282)

#### Scenario: Warning summary
- **GIVEN** a cell with one duplicate label pair
- **WHEN** `extract all` runs
- **THEN** the summary reports `Total of 2 warnings.`

#### Scenario: Interrupt during a desktop extraction
- **GIVEN** the desktop app with a cell `big` whose `big.ext` is current, an edit in `big`, and `extract all` started from the Extract button
- **WHEN** the user presses Ctrl-C (or clicks Interrupt on the card) while `big` is being extracted
- **THEN** the extraction job is cancelled before the console command is interrupted, the run ends without finishing `big`
- **AND** `big.ext` is byte-identical to the file before the run and no temporary file remains
