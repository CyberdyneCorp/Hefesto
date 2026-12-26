# LVS Setup File

## Purpose
Defines the LVS setup file and the commands that PDK setup files use to configure a comparison. Examples of such files are `sky130A_setup.tcl`, `gf180mcuD_setup.tcl` and `ihp-sg13g2_setup.tcl`. The commands covered are:
- `permute`
- `property` and its sub-options: `default`, `add`, `remove`/`delete`, `tolerance`, `series`/`parallel`, `associate`, `derive`, `topology`
- `equate classes`
- `ignore`
- `model`
- `global`/`convert`
- `flatten`
- `format`
- `cells`, `ports` and other queries
- the cell-reference syntax shared by all of them

**Compatibility adaptation.** This capability is about netgen, not Magic. The classes in `docs/spec-conventions.md` apply relative to **netgen** (`RTimothyEdwards/netgen` @ `93dcda14d36349d0b0ca63168d3cbbab20fe2ece`, version 1.5.327):
- `exact`: same accepted syntax, effects and printed text
- `behavioral`: same effect
- `informative`: netgen detail
- `native`: cites `(Hefesto decision: docs/decisions/product.md#P-5)`

Traces use `(netgen ref: path/file.c:line)`. They are for traceability only (capability `hefesto-licensing`).

Other capabilities own related parts:
- netlist reading: `lvs-netlist-input`
- the effects of these settings on matching: `lvs-device-reduction`, `lvs-property-matching`, `lvs-hierarchy`
- the `lvs` command that runs the setup file: `lvs-command`

## Requirements

### Requirement: Setup file language and runtime
A setup file SHALL be a Tcl script. It SHALL be evaluated in the embedded, sandboxed Tcl interpreter of decision X-3, on every platform including iPadOS. The LVS commands of this capability SHALL be available unqualified and also as `netgen::<cmd>`. Standard Tcl control flow and list and string commands SHALL be available, because PDK setup files use them: `if`, `foreach`, `set`, `lappend`, `lsearch`, `regexp`, `catch`, `info`, `string`, `puts`.

`$env(NAME)` SHALL read from Hefesto settings instead of the process environment (decision X-4). Setup files reach it through `catch {format $env(NETGEN_COLUMNS)}`. See Q-LVS-15.
See Q-LVS-27 for App Store constraints. netgen quirks that this and the other `lvs-*` capabilities replicate are governed by the `netgen-compat` setting of capability `hefesto-magic-compat-mode` (Q-LVS-28).
Compatibility: native
(Hefesto decision: docs/decisions/product.md#P-5)

#### Scenario: Same setup file on iPad
- **GIVEN** `sky130A_setup.tcl` from the PDK store
- **WHEN** LVS runs on iPadOS and on macOS with the same inputs
- **THEN** the same setup commands SHALL take effect and the comparison results SHALL be identical

### Requirement: Setup file evaluation
The setup file named in `lvs` SHALL be evaluated after both netlists are read and the top cells are assigned as circuit 1 and circuit 2. It SHALL be evaluated before any comparison or logging starts.

**Line accumulation.** The file SHALL be read line by line, counting lines from 1. Lines SHALL be appended (each with a newline) to a pending command until the pending text is a complete Tcl command. The complete command SHALL then be evaluated in the `netgen` namespace.

**Errors.** An error SHALL NOT stop processing. The error SHALL be reported on stderr as `Error <setupfile>:<line> (ignoring), <message>`, where `<line>` is the number of the last line read and trailing newlines are removed from `<message>`. If text is still pending at end of file, it SHALL be evaluated so that a meaningful error is reported. If any error occurred, `Warning:  There were errors reading the setup file` SHALL be printed afterwards.

**Setup file name.**
- An empty name SHALL print `No setup file specified.  Using trivial default setup.` (with surrounding blank lines) and apply `permute default` and `property default`.
- A name that does not exist and does not contain `nosetup` SHALL print `Error:  Setup file <f> does not exist.` and end the `lvs` command.
- A missing name that contains `nosetup` SHALL print `No setup file specified.  Continuing without a setup.` and continue with no setup.
- Both messages above SHALL go to stderr, each preceded and followed by an empty line (NG-SET-02; R3-10 d). In Hefesto the first ends the run with `LVS-SETUP-002` (an input error, headless status 2; R3-9).
- A file that exists but cannot be opened SHALL print `Error:  Cannot read the setup file <f>`.
- Otherwise, before evaluation, `Reading setup file <f>` SHALL be printed (with surrounding blank lines).
Compatibility: exact
(netgen ref: tcltk/netgen.tcl.in:494-539)

#### Scenario: Error is skipped
- **GIVEN** line 12 of `setup.tcl` is `property nosuchcell tolerance {w 0.01}`
- **WHEN** the setup file is evaluated
- **THEN** stderr SHALL show `Error setup.tcl:12 (ignoring), No such cell!`, lines 13 onwards SHALL still be evaluated, and `Warning:  There were errors reading the setup file` SHALL be printed

#### Scenario: Default setup
- **WHEN** `lvs a.spice b.spice ""` is run
- **THEN** default permutations and default property handling SHALL be applied

#### Scenario: nosetup and missing setup file on stderr
- **WHEN** `lvs {layout.spice inv} {schem.spice inv} input/nosetup comp.out` and then `lvs {layout.spice inv} {schem.spice inv} input/foo.tcl comp.out` are run and neither setup file exists
- **THEN** stderr SHALL be exactly an empty line, `No setup file specified.  Continuing without a setup.`, an empty line, an empty line, `Error:  Setup file input/foo.tcl does not exist.` and an empty line; the first comparison SHALL run with no setup and the second `lvs` SHALL end without comparing (NG-SET-02)

### Requirement: Cell reference syntax
Every argument documented as `valid_cellname` SHALL accept the forms below. Circuit 1 and circuit 2 are assigned by `compare` or by the `lvs` command.

**One-word forms:**

| Form | Resolves to |
|---|---|
| `cell` | That cell. If it is a file's top cell, its file number is used. Otherwise the file is a wildcard meaning "all netlists". |
| `fnum` (an integer) | The top cell of netlist fnum |
| `-circuit1` | The cell assigned as circuit 1 |
| `-circuit2` | The cell assigned as circuit 2 |
| `-current` | The most recently read cell |

**Two-element list forms:**

| Form | Resolves to |
|---|---|
| `{cell fnum}` or `{fnum cell}` | `cell` in netlist fnum |
| `{cell file}` or `{file cell}` | `cell` in the netlist whose top cell is `file`. Whichever element names a top cell is taken as the file; when both do, the first element is the file. |
| `{-circuit1 cell}`, `{-circuit2 cell}`, `{-current cell}`, or the same with the keyword second | `cell` in the netlist of that circuit |
| `{* cell}` | `cell` in all netlists |

**Errors.** These conditions SHALL raise an error with the given text:

| Condition | Message |
|---|---|
| Unknown cell, one-word form | `No such cell!` |
| Unknown cell or unknown file number, two-element list form (`{cell fnum}`, `{fnum cell}`) | `No such cell or bad file number!` (R3-10 a) |
| Cell not present in the named file | `Cell is not in file!` |
| A circuit keyword used before circuits are assigned | `No circuit has been declared for comparison` |
| `*` used alone | `Wildcards must be used with a valid cellname` |

Commands that take a wildcard file SHALL apply to both compared circuits when circuits are assigned.

**`-current`.** The most recently read cell SHALL be the top cell of the netlist read last by `readnet` or `readlib`, including a read made by the setup file itself (Requirement "Query and output commands available to setup files"), whatever circuits are being compared, in both `netgen-compat` modes (R4-1). It is circuit 2's top cell only while circuit 2's netlist is the last one read.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:285-658)

#### Scenario: PDK idiom
- **GIVEN** circuit 1 is `layout.spice` (file 0) and contains device cell `sky130_fd_pr__nfet_01v8`
- **WHEN** `property "-circuit1 sky130_fd_pr__nfet_01v8" tolerance {w 0.01}` is evaluated
- **THEN** the tolerance SHALL be set on (`sky130_fd_pr__nfet_01v8`, 0) only

#### Scenario: Unknown cell or file number in a list
- **GIVEN** files 0 and 1 are loaded and neither has a cell `nosuch`
- **WHEN** `property {nosuch 0}`, `property {7 nmos}` and `property nosuch` are evaluated
- **THEN** the first two SHALL fail with `No such cell or bad file number!` and the third with `No such cell!` (NG-SET-03)

#### Scenario: -current after a library read in a setup file
- **GIVEN** `lvs` compares `layout.spice` (file 0) and `schem.spice` (file 1), and its setup file runs `readlib spice lib.spice`, which is read as file 2
- **WHEN** the setup file then evaluates `cells list -current`
- **THEN** the cells listed SHALL be those of file 2 (`lib.spice`), not circuit 2's, in both `netgen-compat` modes (R4-1)

### Requirement: permute command
`permute` SHALL declare pairs of interchangeable pins on a device class. Forms:

- **`permute`** (no arguments) or **`permute default`**: for every cell in the database, declare these pairs:
  - source/drain on every transistor class (nmos, pmos, fet, and their 4-pin forms)
  - end_a/end_b on every resistor class and inductor

  A pair SHALL be declared on a class only when both of its pins exist there. For a class that lacks one of them, `permute default` SHALL print `No such pin <p> in model <c>` on stdout, once for each such class in each netlist, and SHALL go on; the command does not fail and prints no `Unable to permute` line (NG-SET-19: `No such pin end_b in model rmod` twice, the swapped instances then failing pin matching).
- **`permute transistors`**, **`permute resistors`**, **`permute inductors`**, **`permute capacitors`**: declare only the corresponding pair. The capacitor pair is top/bottom; `permute default` does not include it.
- **`permute [pins] <valid_cellname> <pin1> <pin2>`**: declare that pair on that cell. On success it SHALL print `Model <c> pin <p1> == <p2>`. If the model is missing it SHALL print `No such model <c>`; if a pin is missing, `No such pin <p> in model <c>`. On either failure it SHALL then print `Unable to permute model <c> pins <p1>, <p2>.` on stderr (the line before goes to stdout; R3-10 d); the command does not fail.
- **`permute forget [<valid_cellname> [<pin1> <pin2>]]`**:
  - with no cell, remove all declared pairs from every cell
  - with a cell only, remove all pairs from that cell and print `No permutations on circuit <c>`
  - with pins, remove that pair in either order and print `Model <c> pin <p1> != <p2>`

  After a cell-wide `forget`, the cell's pair list SHALL be empty. netgen frees the list without clearing it (see Q-LVS-5).

**Keyword matching.** Keywords SHALL use unique-prefix matching against `transistors resistors capacitors inductors default forget pins`.

**Pin names.** Pins SHALL be named by port name. For placeholder devices the names are `1`, `2`, …; PDK setups therefore write `permute "-circuit1 $dev" 1 2`.

**Duplicates and file wildcard.** A pair that is already declared SHALL not be added again. A wildcard file SHALL apply the declaration to both compared circuits.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:4095-4230, base/netcmp.c:6879-7015)

#### Scenario: Resistor pins of a placeholder
- **GIVEN** circuit 1 placeholder `sky130_fd_pr__res_generic_po` has ports `1 2 3`
- **WHEN** `permute "-circuit1 sky130_fd_pr__res_generic_po" 1 2` is evaluated
- **THEN** ports 1 and 2 SHALL be permutable, and `Model sky130_fd_pr__res_generic_po pin 1 == 2` SHALL be printed

#### Scenario: Missing pin
- **GIVEN** circuit 1 placeholder `rpl` with ports `1 2`
- **WHEN** a setup file evaluates `permute "-circuit1 rpl" 1 9`
- **THEN** stdout SHALL show `No such pin 9 in model rpl`, stderr SHALL show `Unable to permute model rpl pins 1, 9.`, and no setup-file error SHALL be reported for the line (NG-SET-04)

### Requirement: property default
`property default` SHALL apply these defaults to every cell currently in the database:

| Classes | Merge rules (see capability `lvs-device-reduction`) | Other effects |
|---|---|---|
| Transistor classes (nmos, pmos, fet, and their 4-pin forms) | `w`: parallel-add + parallel-critical | Delete properties of interest `as`, `ad`, `ps`, `pd` |
| Resistor classes | `w`: parallel-par + series-critical<br>`l`: series-add + parallel-critical<br>`value`: series-add + parallel-par | Enable series combination |
| Capacitor classes, including ecap and cap3 | `area`: parallel-add + series-par<br>`value`: parallel-add + series-par | Enable series combination |
| Inductor | `value`: series-add + parallel-par | Enable series combination |

A merge rule on a key that is not a property of interest SHALL print `No property <k> found for device <c>` and have no other effect.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:3519-3566)

#### Scenario: Default transistor handling
- **GIVEN** a fet cell with properties of interest L, W, M, as, ad
- **WHEN** `property default` runs
- **THEN** `as` and `ad` SHALL no longer be compared, and parallel devices with equal L SHALL be summable by W

### Requirement: property add and type declarations
`property <valid_cellname> [add|create] <spec> …` SHALL add properties of interest. The option word is optional: if the third word is not an option keyword, `add` is assumed. Each spec SHALL be one of:

| Spec | Effect |
|---|---|
| `key` | A double property with tolerance 0.01, if `key` itself parses as a number (see Q-LVS-6). Otherwise a string property with tolerance 0. |
| `{key type}` | `integer`: tolerance 0, default 0.<br>`double`: tolerance 0.01 with `netgen-compat` OFF; tolerance 0 with ON, as netgen prints `cutoff=0%` for it (NG-HIER-13, NG-PROP-16; R8-7).<br>`string`: tolerance 0, exact match. |
| `{key tol}` | A double property with tolerance `tol`. A non-numeric `tol` is undefined in netgen; Hefesto SHALL fail with `Property <k>: tolerance "<t>" is not a number`, in both modes (Q-LVS-6). |
| `{key type tol}` | `integer`: integer tolerance.<br>`double` or `value`: real tolerance.<br>`string`: integer prefix length n (n > 0 compares only the first n characters, case-insensitively).<br>`expression`: an expression-default property whose default is the third element's text. |

Type keywords SHALL use unique-prefix matching against `integer double value string expression`.

Adding a key that already exists SHALL print `Device <c> already has property named "<k>"` and keep the old definition. An unknown cell SHALL print `No device <c> found for Property<Type>()`. With a wildcard file and assigned circuits, the property SHALL be added to the cell in both circuits.

`property <valid_cellname>` with no further arguments SHALL return a list of `{key type tolerance}` triples. The type is one of `double value integer expression string`. The tolerance of an integer property SHALL print as an integer, and that of a double, value or string property as a double, so a string property prints `0.0` or, with a prefix length of 3, `3.0` (NG-SET-06; R3-10 c).

**Option words.** The option word SHALL use unique-prefix matching against `add create remove delete tolerance merge serial series parallel associate derive` (R3-10 c). A third word that matches no option SHALL be taken as the first spec of an implied `add`, and the command SHALL return normally. Its result SHALL be the message `bad option "<word>": must be add, create, remove, delete, tolerance, merge, serial, series, parallel, associate, or derive`, except that a `{key tol}` spec in that position (its second element not a type keyword) SHALL leave an empty result (NG-SET-06).
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:3640-3680, tcltk/tclnetgen.c:3792-3911, base/netgen.c:1125-1260)

#### Scenario: Typed tolerance
- **WHEN** `property "-circuit2 nfet" add {nf integer 0} {w double 0.02}` is evaluated
- **THEN** `nf` SHALL be compared exactly as an integer, and `w` SHALL be compared with relative tolerance 0.02

#### Scenario: Implied add and the property list
- **GIVEN** a cell `cdev` with no properties of interest in file 0
- **WHEN** `property {cdev 0} add w`, `property {cdev 0} {nf integer}`, `property {cdev 0} {w2 0.02}`, `property {cdev 0} add {m integer 1}`, `property {cdev 0} add {model string 3}`, `property {cdev 0} add w` and `property {cdev 0}` are evaluated
- **THEN** none SHALL fail; the second SHALL return `bad option "nf integer": must be add, create, remove, delete, tolerance, merge, serial, series, parallel, associate, or derive`, the third an empty result, the sixth SHALL print `Device cdev already has property named "w"`, and the last SHALL return `{nf integer 0} {w string 0.0} {m integer 1} {w2 double 0.02} {model string 3.0}` (NG-SET-06)

#### Scenario: Non-numeric tolerance
- **WHEN** `property {cdev 0} add {w bogus}` is evaluated
- **THEN** it SHALL fail with `Property w: tolerance "bogus" is not a number` and add no property

### Requirement: property remove, tolerance and associate
`property <c> remove|delete [key …]` SHALL behave as follows:
- With keys, it SHALL remove those properties of interest. A missing key SHALL print a diagnostic and nothing else.
- With no keys, it SHALL remove every property of interest of the cell.

Removed properties SHALL no longer be compared, and a missing value for them SHALL no longer be an error.

`property <c> tolerance {key tol} …` SHALL set the tolerance of existing properties:
- an integer `tol` sets an integer slop
- a real `tol` sets a real slop
- `inf…` (case-insensitive prefix `inf`) sets an integer slop of 2^30 and a real slop of 1e300

A pair that is not a two-element list SHALL set the result `Not a {key tolerance} pair list.` and continue.

`property <c> associate {key pin} …` SHALL tie a property to a pin, for use with permutable pins (capability `lvs-property-matching`). A bad pair SHALL set `Not a {key pin} pair list.`

**Missing keys.** A `tolerance` or `associate` pair, or a series or parallel `{key combine}` pair, that names a key which is not a property of interest of the cell SHALL print `No property <k> found for device <c>` on stdout and change nothing for that pair. An `associate` pair that names a pin the cell does not have SHALL print `No pin <p> found for device <c>`. The command does not fail.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:3913-3984, base/netgen.c:1060-1115)

#### Scenario: Remove multiplier
- **WHEN** `property "-circuit1 sky130_fd_pr__nfet_01v8" delete mult` is evaluated
- **THEN** property `mult` SHALL be ignored in comparisons of that device in circuit 1

#### Scenario: Tolerance on a missing key
- **GIVEN** cell `nmos` in file 0 with properties of interest `W`, `L` and `M`
- **WHEN** `property {nmos 0} tolerance {nf 1}` is evaluated
- **THEN** `No property nf found for device nmos` SHALL be printed and no property SHALL change

### Requirement: property series and parallel controls
`property <c> series|serial|parallel` SHALL control series and parallel combination of a device class.

**Query.** With no further argument, it SHALL return whether series combination is enabled (for `series`/`serial`) or parallel combination is enabled (for `parallel`).

**Arguments.** Each later argument SHALL be either a yes/no word or a `{key combine}` pair.

Yes/no words SHALL use unique-prefix matching:
- `on yes true enable allow` enable combination
- `off no false disable prohibit` disable combination

`{key combine}` sets the merge rule of `key` for that direction and enables combination. `combine` SHALL use unique-prefix matching against `none par add critical`:

| Combine word | Series effect | Parallel effect |
|---|---|---|
| `none` | Clears the series rule and disables series combination | Clears the parallel rule and disables parallel combination |
| `par` | Sets series-par (replaces the other series settings) | Sets parallel-par, replacing a parallel-add of the key |
| `add` | Adds series-add | Sets parallel-add, replacing a parallel-par of the key |
| `critical` | Adds series-critical | Adds parallel-critical |

Combination SHALL be enabled for every word except `none`. A malformed pair SHALL set `Not a {key merge_type} pair list.`

In the parallel direction the later of `add` and `par` for one key SHALL win, also across two calls: after `property {* r} parallel {value add}` then `property {* r} parallel {value par}`, 1k ∥ 3k compares as 750, and in the reverse order as 4000 (NG-SET-17, NG-SET-18). No capture shows two calls in the series direction.

**Global forms.**
- `property parallel none` SHALL disable parallel combination for all existing cells and for every cell defined later.
- `property parallel all` SHALL undo that.
- `property parallel connected` SHALL stop treating single-connection (no-connect) pins as equivalent when parallel devices are detected.
- `property parallel open` SHALL restore the default, which is to treat them as equivalent.
- `property series none|all` SHALL disable or enable series combination for all existing cells.
- Any other word SHALL be an error: `Bad option, should be property parallel none|all|connected` or `Bad option, should be property series none|all`.

**Deprecated merge.** `property <c> merge {key type} …` SHALL accept:

| Type | Merge rule |
|---|---|
| `none` | no rule |
| `add` | parallel-add |
| `add_critical` | parallel-add + legacy parallel-critical |
| `par` or `parallel` | parallel-par |
| `par_critical` or `parallel_critical` | parallel-par + legacy parallel-critical |
| `ser`, `serial` or `series` | series-add |
| `ser_critical`, `serial_critical` or `series_critical` | series-add + legacy series-critical |

`merge` SHALL replace the whole merge rule of the key.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:3567-3603, tcltk/tclnetgen.c:3684-3790, tcltk/tclnetgen.c:3986-4049, base/netgen.c:901-945)

#### Scenario: sky130 resistor setup
- **WHEN** `property "-circuit1 r1" series enable`, `property "-circuit1 r1" series {w critical}` and `property "-circuit1 r1" series {l add}` are evaluated
- **THEN** series resistors of class `r1` with equal `w` SHALL be combinable, with their `l` summed

### Requirement: property topology and derive
**Topology.**
- `property topology strict` SHALL make it an error for a device record to have both M > 1 and S > 1 when combination would need it.
- `property topology relaxed` (the default) SHALL allow it.
- `property topology` SHALL return `Strict topology property matching.` or `Relaxed topology property matching.`

**Derived properties.** `property <c> derive area|perimeter <wkey> <lkey>` SHALL declare a double property of interest `area` or `perimeter` (tolerance 0.01); the definitions of `<wkey>` and `<lkey>` stay. With `netgen-compat` ON, a key SHALL be used only when it is a property of interest of the class (declared, for example, with `property <c> add`): an instance whose `<wkey>` or `<lkey>` is not one gets no derived value (NG-PROP-11, where `w` and `l` were not declared and `property {cap_mim 0}` then returns `{area double 0.01}`). With `netgen-compat` OFF the declaration check SHALL NOT apply: the keys are read from the instance whether or not the class declares them (R6-13). For every instance of `<c>` that has both `<wkey>` and `<lkey>` and lacks the derived key, it SHALL add:
- area = w × l
- perimeter = 2 × (w + l)

Fewer than 6 words SHALL report a wrong-argument-count error.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:3605-3638, tcltk/tclnetgen.c:4051-4078, base/netcmp.c:8651-8805)

#### Scenario: Derived area
- **GIVEN** an instance of `cap_mim` with `w=2` and `l=3`, where `w` and `l` are double properties of interest of `cap_mim`
- **WHEN** `property cap_mim derive area w l` is evaluated
- **THEN** that instance SHALL gain `area` = 6

#### Scenario: Undeclared width and length derive nothing
- **GIVEN** an instance of `cap_mim` with `w=2` and `l=3`, where `cap_mim` declares no property `w` or `l`
- **WHEN** `property {* cap_mim} derive area w l` is evaluated
- **THEN** the instance SHALL get no `area`, and `property {cap_mim 0}` SHALL return `{area double 0.01}` (NG-PROP-11)

#### Scenario: Undeclared width and length with netgen-compat OFF
- **GIVEN** `netgen-compat` OFF and an instance of `cap_mim` with `w=2` and `l=3`, where `cap_mim` declares no property `w` or `l`
- **WHEN** `property {cap_mim 0} derive area w l` is evaluated
- **THEN** the instance SHALL gain `area` = 6 (R6-13)

### Requirement: equate classes
`equate [-unique] classes <cellA> <cellB>` SHALL declare two device classes in different netlists equivalent, so that their instances are matched as the same device type.

**Both cells resolve to specific netlists.** Their class identity SHALL be made equal: the second takes the first's identity, unless the first is a renamed duplicate, in which case the reverse.

With `-unique`, if either name also exists in the other netlist under a different name, the first cell SHALL be given a fresh identity first. The fresh identity is the name plus one random uppercase letter, retried until no such cell exists (see Q-LVS-29). This keeps it from also matching that same-named cell.

**A wildcard is involved.** The pair SHALL be recorded as a correspondence to apply during hierarchical queue building. See capability `lvs-hierarchy`.

**Messages.**
- Success: `Device classes <a> and <b> are equivalent.`, with result `1`.
- Unresolvable cell: `Cell to equate does not exist.`, then a Tcl error whose result is `0` (R3-10 b).
- Both cells in one netlist: `Cells to equate are in the same netlist.`, then a Tcl error whose result is `0` (R3-10 b).

The messages SHALL go to stdout; in a setup file the error is then reported as `Error <setupfile>:<line> (ignoring), 0`.

**Pin lists.** The six-word form `equate classes <cellA> <pinsA> <cellB> <pinsB>` SHALL also rename or renumber pins of module or subcircuit cells from paired lists. Both lists SHALL have the same length and SHALL be either all `{name}` or all `{name index}` elements. The errors are:
- `Device class is not black box or subcircuit!`
- `Device classes are different, cannot match pins!`
- `Pin lists are different length, cannot match pins!`
- `List length does not match  number of pins in cell.`
- `All list items must have one or two entries.`
- `All list items must have the same number of entries.`
- `No pin order information  for the cell.`

How the lists pair pins depends on the mode (R6-7; R6-12 is part of it):
- With `netgen-compat` OFF the lists SHALL pair element by element: the i-th pin of `<pinsB>` corresponds to the i-th pin of `<pinsA>` and SHALL take its name; with `{name index}` elements (indices counting from 1, in both modes; 0, an index above the pin count, a repeated index or a pin listed twice SHALL give `No pin order information  for the cell.`; R8-8) B's pins SHALL also be renumbered to A's indices, and every instance of B SHALL follow the new port order. After `{p q}` against `{y x}`, B's `y` is named `p` and B's `x` is named `q`, so circuit 1's `p` pairs with circuit 2's former `y` and `q` with its former `x`.
- With `netgen-compat` ON the result SHALL be netgen's observable one (NG-SET-09, NG-SET-14, NG-SET-15, NG-SET-16): B's pins SHALL keep their own names; the lists SHALL still pair element by element, and B's ports SHALL be reordered so that each listed B pin takes the port position of its A partner, every instance of B following (NG-SET-16: the `{name index}` lists `{{p 2} {q 1}}` and `{{x 2} {y 1}}` pair `p` with `x` and `q` with `y` and reorder neither cell). When the pair is then pin-matched by position, each row SHALL show `<A pin>` | `<B pin> **Mismatch**` where the names differ, followed by `Cell pin lists for <A> and <B> altered to match.` (NG-SET-15: `{p q}` against `{y x}` gives the rows `q` | `x **Mismatch**` and `p` | `y **Mismatch**`, and `ports` of `blk2` then lists `y` and `x`). When the two cells are black boxes, whose pins are matched by name, the kept names pair nothing: NG-SET-09's table below.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:3243-3392, base/netcmp.c:7258-7340)

#### Scenario: Prefixed layout cell
- **GIVEN** circuit 1 has cell `XY_inv` and circuit 2 has `inv`
- **WHEN** `equate classes "-circuit1 XY_inv" "-circuit2 inv"` is evaluated
- **THEN** instances of `XY_inv` and `inv` SHALL be counted as the same class in the subcircuit summary

#### Scenario: equate classes failures in a setup file
- **GIVEN** setup-file line 3 `puts [equate classes "-circuit1 nosuch" "-circuit2 inv"]` and line 4 `equate classes "-circuit1 XY_inv" "-circuit1 blk"`
- **WHEN** the setup file is evaluated
- **THEN** stdout SHALL show `Cell to equate does not exist.` and `Cells to equate are in the same netlist.`, and stderr SHALL show `Error setup.tcl:3 (ignoring), 0` and `Error setup.tcl:4 (ignoring), 0` (NG-SET-09)

#### Scenario: Pin-list form per mode
- **GIVEN** black boxes `blk` (ports `p q`) in circuit 1 and `blk2` (ports `x y`) in circuit 2, both empty, each instanced once in `top`, and the setup line `equate classes "-circuit1 blk" {p q} "-circuit2 blk2" {y x}`
- **WHEN** `lvs` compares `top`
- **THEN** with `netgen-compat` ON the pin table of `blk`/`blk2` SHALL list `(no matching pin)` | `x`, `(no matching pin)` | `x`, `(no matching pin)` | `y`, `(no matching pin)` | `y`, `p` | `(no matching pin)` and `q` | `(no matching pin)`, then `Cell pin lists are equivalent.`, and the parent SHALL log `Flattening instances of blk2 in cell top (1) makes a better match` (NG-SET-09); with `netgen-compat` OFF the pin table SHALL pair `p` with circuit 2's `y` and `q` with circuit 2's `x` (now named `p` and `q`), and `blk` and `blk2` SHALL match without flattening (R6-7)

#### Scenario: Pin-list form on cells with devices, netgen-compat ON
- **GIVEN** `blk` (ports `p q`) in circuit 1 and `blk2` (ports `x y`) in circuit 2, each holding one nmos `M1` between its two pins, each instanced once in `top`
- **WHEN** `lvs` compares `top` after the setup line `equate classes "-circuit1 blk" {p q} "-circuit2 blk2" {x y}`, then after `… {p q} … {y x}`, then after `… {{p 2} {q 1}} … {{x 2} {y 1}}`
- **THEN** each run SHALL log `Netlists match uniquely.` for `blk`/`blk2`, the pin rows (compared as a set) SHALL be `q` | `y **Mismatch**` and `p` | `x **Mismatch**` for the first and third runs and `q` | `x **Mismatch**` and `p` | `y **Mismatch**` for the second, each followed by `Cell pin lists for blk and blk2 altered to match.`, the final result SHALL be `Circuits match uniquely.`, and `ports "-circuit2 blk2"` SHALL list `x y`, `y x` and `x y` (NG-SET-14, NG-SET-15, NG-SET-16; R6-7)

### Requirement: ignore command
`ignore class|shorted <valid_cellname>` SHALL record the class in an ignore list. The keyword SHALL use unique-prefix matching against `class shorted`.

**`class`.** All existing instances of the class in that netlist SHALL be deleted. Instances read later SHALL be dropped (capability `lvs-netlist-input`).

**`shorted`.** Existing instances whose pins all connect to one net SHALL be removed, and later shorted instances SHALL be dropped.

A wildcard file with assigned circuits SHALL apply to both circuits. Fewer than 3 words SHALL report a wrong-argument-count error, even though the help text suggests the keyword is optional; with `netgen-compat` ON its usage text SHALL be netgen's `ignore [class] valid_cellname`, with it OFF `ignore class|shorted <valid_cellname>` (R15-LVS-6, NG-SET-10). In netgen, a first word that is neither keyword leaves the type undefined; Hefesto SHALL report an error instead (see Q-LVS-22).
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:2871-2916, base/netcmp.c:7216-7240, base/objlist.c:484-600)

#### Scenario: Ignore fill cells
- **WHEN** `ignore class "-circuit1 sky130_fd_sc_hd__fill_2"` is evaluated
- **THEN** no instance of `sky130_fd_sc_hd__fill_2` in circuit 1 SHALL take part in comparison

#### Scenario: ignore commands do not crash
- **GIVEN** a setup file with `ignore class "-circuit1 fill_2"`, `ignore shorted "-circuit1 decap"`, `ignore shorted "-circuit2 decap"` and `ignore decap`
- **WHEN** `lvs` evaluates it, with `netgen-compat` ON or OFF
- **THEN** the run SHALL complete without a crash (netgen 1.5.327 exits with signal 11 on this setup file, on its line `ignore shorted "-circuit1 decap"`, golden-capture run 51986905993; crash fixes apply in both modes, R3-9; NG-SET-10 keeps the other three lines, R15-LVS-6)

### Requirement: model command
`model <valid_cellname> <class>` SHALL set the class of a cell. `<class>` SHALL use unique-prefix matching against `undefined nmos pmos pnp npn resistor capacitor diode inductor module blackbox xline moscap mosfet bjt subcircuit copy`.

The cell's port count SHALL be validated as follows; a wrong count SHALL fail with `Wrong number of ports for device`:

| Keyword | Allowed ports | Resulting class |
|---|---|---|
| `nmos`, `pmos`, `mosfet` | 3 or 4 | the 4-pin variant when 4 |
| `pnp`, `npn`, `bjt` | 3 | as named |
| `resistor` | 2 or 3 | res3 when 3 |
| `capacitor` | 2 or 3 | cap3 when 3 |
| `diode`, `inductor` | 2 | as named |
| `xline` | 4 | transmission line |
| `moscap` | 3 | ecap |
| `module`, `blackbox` | any | module |
| `subcircuit` | any | subcircuit |

**`copy`.** `copy` SHALL take the class of the same-named cell in the other compared circuit. It requires assigned circuits (`Circuits have not been queued for comparison.`). The cell must belong to circuit 1 or circuit 2 (`The referenced netlist is not being compared.`).

**Query.** `model <c>` SHALL return the class as one of `nmos pmos mosfet bipolar npn pnp resistor capacitor subcircuit module blackbox undefined`. Module is reported as `blackbox` when automatic black-boxing is on. Diode, inductor, transmission-line and source classes SHALL be reported as `undefined`. A placeholder created for an undefined subcircuit call (capability `lvs-netlist-input`) SHALL be reported as `subcircuit`, whether or not automatic black-boxing is on (NG-SET-11; R3-10 g).

**Black-box switch.** `model blackbox on|off` SHALL set automatic black-boxing of empty subcircuits and return an empty result. `model blackbox` SHALL return its state as `1` or `0`.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:1554-1770)

#### Scenario: Treat a placeholder as a resistor
- **GIVEN** a 2-port placeholder `rpoly`
- **WHEN** `model "-circuit1 rpoly" resistor` is evaluated
- **THEN** `rpoly` SHALL have class resistor and SHALL be eligible for resistor permutation and series combination

#### Scenario: Placeholder class and black-box state
- **GIVEN** file 0 calls the undefined subcircuit `blk`
- **WHEN** `model blackbox`, `model blackbox on`, `model blackbox` and `model {blk 0}` are evaluated
- **THEN** they SHALL return `0`, an empty result, `1` and `subcircuit` (NG-SET-11)

### Requirement: global and convert commands
`global <valid_cellname> <pattern> …` SHALL change every net in the cell's hierarchy whose name matches a pattern (wildcards allowed) to global scope. It SHALL return the number of nets changed.

**Top-level scripts.** Unqualified, `global` and `format` are these commands only where the `netgen` commands are imported (setup-file evaluation and the LVS console mode; capability `lvs-command`, Requirement "netgen command namespace"). At a script's top level elsewhere they name Tcl's own `global` and `format` commands, as netgen 1.5.327 warns at start-up (`Warning: netgen command 'global' use fully-qualified name '::netgen::global'`): there `global {top 0} VDD*` declares Tcl variables, returns an empty result and changes no net (NG-SET-12; R3-10 f). `::netgen::global` always names this command.

`convert <valid_cellname>` SHALL replace each global net of the cell with a local net plus a new port appended at the end of the port list. All parent cells SHALL be connected to the corresponding global net, which is created if missing. Hierarchical comparison SHALL apply `convert` to both compared cells automatically (capability `lvs-hierarchy`).
Compatibility: behavioral
(netgen ref: tcltk/tclnetgen.c:2804-2869, base/flatten.c:924-1047, base/query.c:428-520)

#### Scenario: Global supply becomes a port
- **GIVEN** subcircuit `inv` uses global `VDD` and has ports `A Y`
- **WHEN** `convert inv` runs
- **THEN** `inv` SHALL have ports `A Y VDD`, and every instance of `inv` SHALL connect its new pin to the parent's `VDD`

#### Scenario: Unqualified global at a script's top level
- **GIVEN** a netgen script (not a setup file) that reads a file with cell `top` holding net `VDD2`
- **WHEN** it evaluates `global {top 0} VDD*` at its top level
- **THEN** the result SHALL be empty, and `VDD2` SHALL remain a local net of `top` (NG-SET-12)

### Requirement: flatten command
`flatten` SHALL take these forms:
- **`flatten <valid_cellname>`**: flatten the whole contents of the cell. It SHALL print `Flattening contents of cell <c>`.
- **`flatten class <valid_cellname>`**: flatten every instance of that class throughout its netlist. It SHALL print `Flattening instances of <c> in file <top>`.
- **`flatten class <parent> <valid_cellname>`**: flatten only the instances inside `<parent>`. It SHALL print `Flattening instances of <c> in cell <p> within file <top>`. It SHALL fail with `No such cell.` or `No instances found to flatten.`
- **`flatten prohibit|deny <valid_cellname>`**: mark the cell so that hierarchical comparison never flattens it. It SHALL print `Will not flatten instances of <c> in file <top>`.

The naming of flattened objects is specified in capability `lvs-hierarchy`.
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:1022-1090)

#### Scenario: Prohibit flattening
- **WHEN** `flatten prohibit "-circuit1 sram_macro"` is evaluated before comparison
- **THEN** a mismatch in `sram_macro` SHALL be reported without flattening it into its parent

### Requirement: Query and output commands available to setup files
These commands SHALL be available:

**`format [w1 [w2]]`** SHALL set the two report column widths (default 41 and 41). One argument SHALL set both columns. With no arguments it SHALL return `{w1 w2}`. A width ≤ 0 SHALL set the result `Column width cannot be zero or less` and SHALL NOT be applied: the widths stay as they were, in both `netgen-compat` modes (Q-LVS-16 `Resolution:`). netgen 1.5.327 applies them (`format 0` then reports `0 0`, NG-SET-13); this is a decision deviation, recorded for NG-SET-13 in `tests/golden/deviations.toml` (R3-10 e). A width above 4096 SHALL be refused with `LVS-REPORT-001` (crafted-input limit, R3-8). Column end positions are left = w1 + 2 and right = left + w2 + 3.

**`cells [list] [-all] [-top] [<valid_cellname>]`** SHALL report cells:
- `list` returns a Tcl list instead of printing
- `-all` includes primitive cells
- `-top` lists only top cells
- a cell argument restricts the output to its netlist

PDK setup files use `cells list -all -circuit1`.

The printed form (`cells` without `list`, and without `-all` or `-top`) SHALL be netgen's, in both `netgen-compat` modes (R4-3):
- first the header `Hash table: <u> of 1000 bins used; <n> cells total (<r> per bin)`, where `<n>` counts every cell of the database, primitive cells and the cells of every netlist included, whatever cell argument is given; `<u>` is the number of bins used, which Hefesto SHALL print as the smaller of `<n>` and 1000 (netgen's value depends on its name hashing, which Hefesto does not copy; the two agree whenever netgen's names fall in distinct bins, as in every committed capture; R8-2); and `<r>` is `<n>` / `<u>` printed with `%.2f`, or `0.00` when `<u>` is 0;
- then one line `Cell: <name> (instanced <k> times)` for each subcircuit or module cell of the selected netlists (every netlist without a cell argument), `<k>` being the number of instances made of the cell since its current definition was created: with `netgen-compat` ON, instances made of a placeholder before the `.SUBCKT` that defines the cell SHALL NOT be counted (NG-READ-03 prints `Cell: res2 (instanced 0 times)` for a cell called once before its definition); with OFF every instance SHALL be counted (R8-5); primitive cells SHALL be counted in the header but SHALL NOT be listed;
- the lines in the cells' read order (Q-LVS-2: by file number, then in the order the cells were created), where netgen prints them in hash order; golden cases compare these lines as a set.

The printed forms with `-all` or `-top` are informative.

**`ports <c>`** SHALL print the ports of the cell, one per line, then `Cell <c> contains <n> ports.`. The unnamed port of a cell defined without ports SHALL be printed as `(no pins)`, in both `netgen-compat` modes (NG-READ-04; R13-LVS-1).

**Reads during setup (R4-2).** `readnet` and `readlib` SHALL be available during setup evaluation, in both `netgen-compat` modes. They SHALL read through the sandboxed file service of the run (capability `hefesto-security`), with the same formats, messages, file numbers and result as at the top level (capability `lvs-netlist-input`), and the cell they read becomes `-current` (Requirement "Cell reference syntax"). `writenet` SHALL stay refused during setup evaluation, so that setup evaluation writes no file: it SHALL fail with the error `writenet: not available while a setup file is evaluated`, reported like any other failing setup command (Requirement "Setup file evaluation"). netgen 1.5.327 places no restriction on `writenet` in a setup file; this is a decision deviation (R4-2).

**Other commands.** `nodes`, `elements`, `instances`, `contents`, `describe`, `leaves`, `log`, `canonical` and `help` SHALL be available as diagnostic commands. Their text output is informative.
Compatibility: behavioral
(netgen ref: tcltk/tclnetgen.c:2056-2110, tcltk/tclnetgen.c:1467-1552, tcltk/tclnetgen.c:110-262)

#### Scenario: List all cells of circuit 1
- **GIVEN** circuit 1 contains `inv` and the primitive `nfet`
- **WHEN** `cells list -all -circuit1` is evaluated
- **THEN** the result SHALL be a list containing both `inv` and `nfet`

#### Scenario: Width of zero is refused
- **GIVEN** a setup file that evaluates `format 50 30`, then `puts [format 0]`, then `puts [format]`
- **WHEN** it is evaluated by Hefesto
- **THEN** `Column width cannot be zero or less` SHALL be printed and then `50 30`, where netgen prints `0 0` (decision deviation for NG-SET-13, Q-LVS-16)

#### Scenario: Printed cells list
- **GIVEN** a single SPICE file `input/lex.spice` read as file 0, defining `top` (whose `X1` calls `res2` before `res2` is defined) and `res2`, and using the primitive resistor `r`
- **WHEN** `cells` is evaluated with `netgen-compat` ON
- **THEN** stdout SHALL show `Hash table: 4 of 1000 bins used; 4 cells total (1.00 per bin)` and then the three lines `Cell: input/lex.spice (instanced 0 times)`, `Cell: top (instanced 0 times)` and `Cell: res2 (instanced 0 times)`, compared as a set, with no line for `r` (NG-READ-03; R4-3)

#### Scenario: Printed cells list of an empty database
- **GIVEN** no netlist has been read
- **WHEN** `cells` is evaluated
- **THEN** stdout SHALL show only `Hash table: 0 of 1000 bins used; 0 cells total (0.00 per bin)` (R4-3)

#### Scenario: readlib in a setup file, writenet refused
- **GIVEN** a setup file whose line 2 is `readlib spice lib.spice` and whose line 3 is `writenet spice out.spice`, with `lib.spice` readable through the run's file service
- **WHEN** the setup file is evaluated, with `netgen-compat` ON or OFF
- **THEN** `lib.spice` SHALL be read as the next file number with its cells as black boxes, stderr SHALL show `Error setup.tcl:3 (ignoring), writenet: not available while a setup file is evaluated`, and no file `out.spice` SHALL be written (R4-2)

### Requirement: PDK setup files evaluate unchanged
The installed netgen setup files of the three supported PDKs SHALL evaluate with no error and no warning that the same file does not give in netgen 1.5.327, with `netgen-compat` ON:
- `sky130A/libs.tech/netgen/sky130A_setup.tcl`
- `gf180mcuD/libs.tech/netgen/gf180mcuD_setup.tcl`
- `ihp-sg13g2/libs.tech/netgen/ihp-sg13g2_setup.tcl`

The PDK files SHALL NOT be edited, wrapped or replaced by Hefesto-specific copies.

Compatibility: behavioral

(Hefesto decision: docs/decisions/product.md#P-5) (See Q-LVS-31.)

#### Scenario: IHP setup file
- **GIVEN** the IHP sg13g2 PDK installed in the PDK store from IHP-Open-PDK @ `5e6d592e`
- **WHEN** a comparison is run with setup file `ihp-sg13g2_setup.tcl`
- **THEN** setup evaluation SHALL complete with no error, and the console SHALL show the same setup messages as netgen 1.5.327 for that file

### Requirement: Setup evaluation is bounded and cancellable
Setup evaluation SHALL run in a fresh sandboxed interpreter for each run (capability `hefesto-security`, Requirement "Script sandbox enforcement"), with a step budget and a check of the run's cancellation between commands. Exceeding the budget or cancelling the run SHALL stop evaluation with a diagnostic and classify the run as `error` or `cancelled`. In both `netgen-compat` modes, setup evaluation SHALL NOT hang the run.

**Read limit (R8-12).** In both modes one setup evaluation SHALL make at most 256 `readnet`/`readlib` reads (a file already loaded does not count). The limit MAY be lowered and SHALL NOT exceed 512; a value outside 1 to 512 SHALL be refused with `LVS-SETUP-008`. A read past the limit SHALL be a setup line error (`LVS-SETUP-006`) and evaluation SHALL go on (crafted-input limit, standing rule of 2026-11-25).

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5, docs/decisions/cross-cutting.md#X-3) (See Q-LVS-36.)

#### Scenario: Too many reads in one setup file
- **GIVEN** a setup file that reads 257 different netlist files with `readnet`
- **WHEN** it is evaluated, with `netgen-compat` ON or OFF
- **THEN** the first 256 reads SHALL succeed and the 257th SHALL be an ignored line error naming the limit (R8-12)

#### Scenario: Endless loop in a setup file
- **GIVEN** a setup file containing `while {1} {}`
- **WHEN** a comparison is run with it
- **THEN** evaluation SHALL stop when the step budget runs out, the run SHALL be classified `error` with the budget diagnostic, and the GUI SHALL stay responsive
