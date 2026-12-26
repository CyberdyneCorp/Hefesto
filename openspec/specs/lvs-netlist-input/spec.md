# LVS Netlist Input

## Purpose
Defines how the built-in layout-versus-schematic (LVS) engine reads the two netlists it compares. Decision P-5 requires the results to be compatible with netgen. This covers:
- the netlist database
- format selection
- the SPICE/CDL reader, including `.subckt`, `.include`, `.param`, `.global` and `.model`
- structural Verilog
- the `.sim` reader
- netgen's legacy `.ext` reader
- library (black-box) reads
- name matching rules
- SI value parsing

**Compatibility adaptation.** This capability is about netgen, not Magic. The compatibility classes in `docs/spec-conventions.md` therefore apply relative to **netgen** (`RTimothyEdwards/netgen` @ `93dcda14d36349d0b0ca63168d3cbbab20fe2ece`, version 1.5.327):
- `exact`: identical to netgen's data model and accepted input
- `behavioral`: same comparison semantics
- `informative`: netgen detail that Hefesto MAY differ from
- `native`: Hefesto-only, and cites `(Hefesto decision: docs/decisions/product.md#P-5)`

Traces use `(netgen ref: path/file.c:line)`. They exist for traceability only. Implementers SHALL work from this spec and SHALL NOT consult the GPL sources (capability `hefesto-licensing`).

Other capabilities own related parts:
- How a layout netlist is produced from extraction: capabilities `extract-commands`, `netlist-spice-options`, `netlist-spice-hierarchy` and `netlist-spice-devices`, and the LVS entry point in capability `lvs-command`.
- Setup-file commands: capability `lvs-setup-file`.

Open questions are in `docs/decisions/open-questions/LVS.md` (Q-LVS-n).

## Requirements

### Requirement: Netlist database model
The LVS engine SHALL keep a single database of cell definitions. Each cell SHALL be identified by the pair (name, file number). Each netlist read SHALL get its own file number: an integer ≥ 0, assigned in increasing order of reading. A cell SHALL hold:
- an ordered list of ports
- an ordered list of internal nets
- an ordered list of instances
- a device class
- a property-definition table, also called the "properties of interest" (see capability `lvs-property-matching`)
- a list of permutable pin pairs
- its flags, which say whether it is a file's top cell, a placeholder, read case-insensitively, a renamed duplicate (Requirement "SPICE subcircuit definitions"), paired for comparison (capability `lvs-hierarchy`), read from Verilog, series-combinable, or excluded from parallel combination (capability `lvs-device-reduction`)

Each instance SHALL record:
- its class (cell) name
- its instance name
- one connection per port of the class, in port order
- zero or more property records, each an ordered list of key/value pairs

Nets SHALL be identified by positive integers. An unconnected port SHALL have no net. The cell that represents a whole file SHALL carry the file's name and be its top cell. This model states what the engine represents and what the other `lvs-*` requirements refer to, not how it is stored.
Compatibility: behavioral
(netgen ref: base/objlist.h:126-245, base/objlist.c:386)

#### Scenario: Two files get distinct numbers
- **GIVEN** an empty database
- **WHEN** `layout.spice` and then `schem.spice` are read
- **THEN** they SHALL receive file numbers 0 and 1, and a cell `inv` defined in both SHALL exist as the two distinct cells (`inv`, 0) and (`inv`, 1)

### Requirement: Device classes
Every cell SHALL have exactly one class from this set:
- undefined
- nmos and pmos: 3 pins (drain, gate, source)
- nmos4 and pmos4: 4 pins
- fet: 3 or 4 pins
- bjt, npn and pnp: 3 pins
- resistor: 2 pins, or res3 with 3 pins
- capacitor: 2 pins, cap3 with 3 pins, or ecap with 3 pins
- diode: 2 pins
- inductor: 2 pins
- transmission line: 4 pins
- voltage source and current source
- module (black box)
- subcircuit

The primitive classes SHALL be every class except subcircuit and module. Only subcircuit cells SHALL be flattenable and descended into during hierarchical comparison. Module cells SHALL be compared as opaque devices with pin checking (see capability `lvs-hierarchy`).
Compatibility: exact
(netgen ref: tcltk/tclnetgen.c:1563-1705, base/netcmp.c:3637-3733)

#### Scenario: Module is not flattened
- **GIVEN** a cell `sram` of class module instanced in both circuits
- **WHEN** hierarchical comparison runs
- **THEN** `sram` SHALL be treated as a device whose pins are compared, and its instances SHALL never be flattened

### Requirement: Format selection
Reading a netlist SHALL accept an optional format and an optional file number: `readnet [format] file [filenum]`.

**Formats.** The format keyword SHALL be matched with unique-prefix matching against `automatic ext extflat sim prm ntk spice verilog netgen actel xilinx`. If the first argument of a 2-argument form is not a format, it SHALL be taken as the file name with format `automatic`.

**Automatic detection.** Detection SHALL use these steps in order:
1. **Known suffix.** If the file name ends with a known suffix, the matching reader SHALL be used. The suffixes are tested in this order: `.ntk`, `.ext`, `.sim`, `.prm`, `.spice`, `.spc`, `.sp`, `.spi`, `.fspc`, `.cir`, `.ckt`, `.v`, `.sv`, `.ntg`. The first five SPICE suffixes and `.cir`/`.ckt` select SPICE; `.v`/`.sv` select Verilog.
2. **Appended suffix.** Otherwise each suffix SHALL be appended in that same order, and the first resulting file that exists SHALL be read.
3. **First character.** Otherwise, if the file exists, its first character SHALL decide: `*` selects SPICE and `|` selects `.sim`. Any other first character SHALL fail with `ReadNetlist: don't know type of file '<f>'`.

A missing file SHALL fail with `ReadNetlist: unable to find file '<f>'`.

**Re-reads and file numbers.** If a cell with the file's name already exists, the file SHALL NOT be read again. Its existing file number SHALL be returned. If a different explicit file number was given, the read SHALL fail with `File is already loaded as a different file number.` A negative explicit file number SHALL be rejected. An explicit file number SHALL make the new cells belong to that netlist.

On success the command SHALL return the file number.

**File number after first-character detection (R6-14).** Without an explicit file number a read SHALL take the next free file number, with one exception under `netgen-compat` ON: a read whose format was chosen by the file's first character (step 3) SHALL leave the next free number unused and take the one after it (NG-READ-01: after files 0 to 3, a file starting with `*` is read as file 5, and then a file starting with `|` as file 7). With `netgen-compat` OFF such a read SHALL take the next free number like any other. A read whose detection fails (`don't know type of file`) or whose file is missing SHALL return -1 and SHALL take no file number, in both modes (no capture shows the number after a failed read; R8-1).
Compatibility: exact
(netgen ref: base/netfile.c:910-1002, base/netfile.h:4-22, tcltk/tclnetgen.c:709-847)

#### Scenario: Suffix detection
- **WHEN** `readnet top.cir` is issued
- **THEN** the SPICE reader SHALL be used

#### Scenario: First-character detection
- **GIVEN** a file `netlist` whose first line is `* layout`
- **WHEN** `readnet netlist` is issued and none of `netlist.ntk` … `netlist.ntg` exists
- **THEN** the file SHALL be read as SPICE

#### Scenario: Re-read returns same number
- **GIVEN** `a.spice` was read as file 0
- **WHEN** `readnet a.spice` is issued again
- **THEN** the result SHALL be 0 and nothing SHALL be re-parsed

#### Scenario: First-character detection skips a file number
- **GIVEN** files 0 to 3 are loaded, and `star` (first character `*`) and `bar` (first character `|`) have no known suffix and no suffixed sibling
- **WHEN** `readnet star` and then `readnet bar` are issued
- **THEN** with `netgen-compat` ON the results SHALL be 5 and 7 (NG-READ-01), and with `netgen-compat` OFF 4 and 5 (R6-14)

### Requirement: Name matching and case sensitivity
Reading SPICE SHALL make name matching case-insensitive. The only exception: if a case-sensitive format was read earlier in the session, SPICE matching SHALL stay case-sensitive and SHALL print `Warning:  A case-sensitive file has been read and so the SPICE netlist must be treated case-sensitive to match.` The `.sim`, `.ext` and Verilog readers SHALL set case-sensitive matching.

When two cells are compared, matching SHALL be case-insensitive only if both compared top cells were read case-insensitively. Otherwise it SHALL be case-sensitive.

Case-insensitive name equality SHALL hold when both of these are true:
1. The strings are equal after mapping each byte through a fold table. The table maps `a`–`z` to `A`–`Z`. It maps `[`, `{` and `<` to `<`, and `]`, `}` and `>` to `>`. So `a[3]`, `A<3>` and `a{3}` are equal.
2. A leading backslash on exactly one of the names is ignored, together with one trailing space after the compared text (Verilog escaped names).

An absent name SHALL never be equal to any name, not even to another absent name.

Case-sensitive equality SHALL be byte equality. Looking up a cell or a net by name SHALL use the same equality, brackets included, so a lookup finds every name the equality calls equal (Hefesto decision Q-LVS-3: fix; netgen's lookup folds letter case only).
Compatibility: exact
(netgen ref: base/objlist.c:181-282, base/hash.c:116-174, base/spice.c:2025-2035, base/netcmp.c:3921-3933)

#### Scenario: Bus delimiter equivalence
- **GIVEN** both netlists are SPICE
- **WHEN** layout net `data[3]` is compared with schematic net `DATA<3>`
- **THEN** the names SHALL be equal

#### Scenario: Lookup folds brackets
- **GIVEN** a case-insensitive netlist with a cell named `reg{0}` and a net named `a[1]`
- **WHEN** the cell `REG[0]` and the net `A<1>` are looked up
- **THEN** the lookups SHALL find `reg{0}` and `a[1]`

#### Scenario: Bytes above 0x7F are compared as bytes
- **GIVEN** both netlists are SPICE, circuit 1's `top` has the port `nét1` and circuit 2's `top` the port `NÉT1` (UTF-8)
- **WHEN** the two names are compared
- **THEN** they SHALL NOT be equal, in both `netgen-compat` modes, because the fold table maps only `a`–`z` and the brackets (Q-LVS-3); netgen 1.5.327 paired them as equal in NG-NAME-03 through reads outside its fold tables, so NG-NAME-03's pin table (`NÉT1 **Mismatch**`, `Cell pin lists for top and top altered to match.`) and final result (`Top level cell failed pin matching.`) are a decision deviation under Q-LVS-3 (R6-2)

#### Scenario: Mixed sensitivity
- **GIVEN** circuit 1 is Verilog and circuit 2 is SPICE
- **WHEN** they are compared
- **THEN** `Vdd` and `VDD` SHALL be different names

### Requirement: SPICE lexical structure
The SPICE reader SHALL apply these lexical rules.

**Tokens.** Tokens SHALL be separated by space, tab, CR and LF.

**Line joining.**
- A line beginning with `+` SHALL continue the previous logical line.
- A full comment line (first character `*`) that appears between continuation lines SHALL be skipped without ending the logical line.
- A backslash immediately before the end of a line SHALL join it with the next physical line.

**Comments.** A logical line whose first token begins with `*` SHALL be a comment. The exception is `*.GLOBAL` (case-insensitive), which SHALL be handled like `.GLOBAL`.

**Quotes.** Inside single quotes or double quotes, spaces SHALL be removed so that a quoted expression forms one token; the quote characters stay, and only space characters are removed. A quote SHALL open a quoted string only when a closing quote of the same kind follows later in the line, and the string SHALL close at the first such quote. A quote with no closing partner SHALL change nothing, so `b"q` stays one name with its `"` (NG-REP-04). A single quote directly after a digit SHALL NOT open a quoted string (a Verilog sized constant such as `4'b0101`); a single quote after any other character, and a double quote after any character, letters and digits included, SHALL open one.

**Ignored blocks.** Lines from `.CONTROL` through `.ENDC` SHALL be ignored.

**Card names.** Card names SHALL be matched case-insensitively. Element letters SHALL be matched case-insensitively.

**Unknown cards.** An unrecognized card SHALL be skipped with `Ignoring line starting with token: <tok>`. After 100 such warnings, this message SHALL be printed once and no more SHALL follow: `Too many warnings. . . will not report any more.` Warnings, this cap and the final summary below SHALL be counted per file: a file read through `.INCLUDE` has its own count, its own cap of 100 and its own summary, and its warnings do not count toward the including file's.

**Binary input.** The check SHALL apply only to the first token of a card that no rule of this capability recognises (an unknown card), in both `netgen-compat` modes (R6-1): if that token has bytes above 0x7F and its length in bytes is less than 4 × their count, reading SHALL stop with `Input file "<f>" appears to be binary. . . bailing out`, the read SHALL end there, and no `Ignoring line starting with token` warning SHALL be printed for that card. Otherwise the card is an unknown card as above. Names, values, the other tokens of an unknown card and the tokens of recognised cards SHALL NOT be checked, and in a library read (`readlib`), where cards outside definitions are skipped, no token SHALL be checked. Each byte above 0x7F SHALL count, also inside a well-formed UTF-8 sequence (the round-6 proposal R6-11 to skip UTF-8 sequences is withdrawn).

**Other cards.** `.END` SHALL be accepted silently. At the end of the file, a final summary SHALL be printed when there were warnings: `File <f> read with <n> warning[s].`

**Warning texts with `netgen-compat` ON (R11-LVS-7).** With `netgen-compat` ON the cap of 100 and the final summary SHALL NOT be printed: every warning is reported. The messages `.ENDS occurred outside of a subcircuit!`, `Missing .ENDS statement on subcircuit.`, `Parameter list mismatch in <i>: ...` and `Fatal: Class "<c>" is instanced inside of itself!` SHALL each be followed by the line `line number <n> = '<line>'`, naming the logical line that raised the message (at the end of the file, the last line read) (NG-READ-03, NG-READ-04, NG-READ-07). With it OFF the cap and the summary SHALL be printed as stated above and no `line number` line is printed.
Compatibility: exact
(netgen ref: base/netfile.c:207-420, base/netfile.c:603-700, base/spice.c:519-560, base/spice.c:855-866, base/spice.c:1942-1993)

#### Scenario: Continuation with interleaved comment
- **GIVEN** these three lines:
  ```
  M1 d g s b nfet
  * note
  + W=1u L=0.15u
  ```
- **WHEN** the file is read
- **THEN** M1 SHALL have the properties `W=1u` and `L=0.15u`

#### Scenario: CDL global comment
- **WHEN** the line `*.GLOBAL VDD VSS` is read
- **THEN** `VDD` and `VSS` SHALL become global nets, as for `.GLOBAL VDD VSS`

#### Scenario: Unclosed double quote
- **GIVEN** the lines `.subckt top a%%d b"q` and `R1 a%%d b"q 1k`, with no other `"` on either line
- **WHEN** the file is read
- **THEN** `top` SHALL have the ports `a%%d` and `b"q`, and `R1` SHALL connect them with the value `1k` (NG-REP-04)

#### Scenario: Double quote after a letter
- **GIVEN** the line `X1 a b sub p=x"1 + 2"`
- **WHEN** the file is read
- **THEN** the call SHALL carry the single parameter token `p=x"1+2"`

#### Scenario: Warnings counted per file
- **GIVEN** `netgen-compat` OFF, `top.spice` with 2 unknown cards and `.include "sub.spice"`, and `sub.spice` with 101 unknown cards
- **WHEN** `top.spice` is read
- **THEN** `sub.spice` SHALL report 100 warnings, `Too many warnings. . . will not report any more.` and `File sub.spice read with 101 warnings.`, and `top.spice` SHALL report its 2 warnings and `File top.spice read with 2 warnings.`

#### Scenario: Warning texts with netgen-compat ON
- **GIVEN** `netgen-compat` ON and a file whose line 3 is a second `.ends` after a closed definition, followed by 150 unknown cards
- **WHEN** the file is read
- **THEN** the log SHALL show `.ENDS occurred outside of a subcircuit!` followed by `line number 3 = '.ends'`, all 150 `Ignoring line starting with token` warnings, and neither `Too many warnings. . . will not report any more.` nor a `File <f> read with <n> warnings.` summary (R11-LVS-7)

#### Scenario: Non-ASCII net names are not checked
- **GIVEN** the lines `.subckt top nét1` and `R1 nét1 b 1k` (`nét1` is 5 bytes, 2 of them above 0x7F)
- **WHEN** the file is read, with `netgen-compat` ON or OFF
- **THEN** the read SHALL NOT stop, and `top` SHALL have the port `nét1` (NG-NAME-03; R6-1)

#### Scenario: Unknown card of mostly non-ASCII bytes
- **GIVEN** `input/card.spice` with `.subckt top a b`, `R1 a b 1k`, then a line whose first token `ééx` (5 bytes, 4 of them above 0x7F) no reader rule recognises, then `R2 a b 2k` and `.ends`
- **WHEN** `readnet spice input/card.spice` is evaluated, with `netgen-compat` ON or OFF
- **THEN** stderr SHALL show `Input file "input/card.spice" appears to be binary. . . bailing out` and no `Ignoring line starting with token` warning, the command SHALL return the file number 0, and `top` SHALL hold `R1` and not `R2` (NG-NAME-04; R6-1)

#### Scenario: Non-ASCII net name in a later file
- **GIVEN** a second file whose `top` uses the net `ééx` on two resistor cards
- **WHEN** it is read after `input/card.spice`, with `netgen-compat` ON or OFF
- **THEN** it SHALL be read in full as file 1, and `top` SHALL hold the node `ééx` (NG-NAME-04; R6-1)

### Requirement: SPICE subcircuit definitions
The reader SHALL handle subcircuit definitions as follows.

**Header.** `.SUBCKT name t1 t2 …` SHALL open the definition of cell `name` in the current file, with class subcircuit. Each remaining token SHALL be one of:
- the keyword `PARAMS:` (any case), which SHALL be ignored
- `key=value`, which SHALL declare a string-typed property of interest `key`, with default `value` and tolerance 0
- anything else, which SHALL declare a port, in order

A definition with no ports SHALL receive a single unnamed proxy port. Global nets of the enclosing cell SHALL be copied into the new cell.

**Nesting.** Definitions MAY nest. `.ENDS` SHALL close the innermost definition and resume the enclosing one. A `.SUBCKT` inside an unclosed definition SHALL print `Missing .ENDS statement on subcircuit.` `.ENDS` outside any definition SHALL print `.ENDS occurred outside of a subcircuit!` End of file inside a definition SHALL print `Missing .ENDS statement on subcircuit.` and close the definition.

**Port cleanup at `.ENDS`.** When a definition closes:
- A port with no net SHALL take the net of another port with the same name, if one exists.
- A proxy port SHALL receive a fresh net.
- Unconnected globals SHALL be removed.

**Duplicate definitions.** A second definition of a name that is already defined, and is not a module placeholder, SHALL rename the earlier cell and all its instances to `name[[k]]`. k is the smallest integer ≥ 0 that is not in use; numbering continues after an existing `[[n]]` suffix. The earlier cell SHALL be flagged duplicate. The reader SHALL print `Duplicate cell <name> in file` and `Renaming original cell to <name[[k]]>`, then define the new cell under `name`.

**Replacing a placeholder.** If `name` was created earlier as a placeholder for an undefined subcircuit, the placeholder SHALL be replaced:
- If its ports are named `1`, `2`, …, it SHALL be deleted and redefined.
- Otherwise (a Verilog placeholder) the SPICE definition SHALL be read into a temporary cell. After `.ENDS`, the pins of the placeholder and all its instances SHALL be reordered to the SPICE order using the pin-matching procedure of capability `lvs-hierarchy`. The reader SHALL print `Verilog placeholder <name> replaced by SPICE definition`. With `netgen-compat` ON an empty line and the pin table (capability `lvs-reports`) of `_PLACEHOLDER_` against `<name>` SHALL follow: each placeholder port against the definition's port of the same name, or `(no matching pin)`, then the definition's other ports against `(no matching pin)` (NG-READ-09; R14-LVS-7).
Compatibility: exact
(netgen ref: base/spice.c:436-486, base/spice.c:560-760)

#### Scenario: Parameters on the header
- **WHEN** `.subckt res2 a b PARAMS: w=1 l=2` is read
- **THEN** `res2` SHALL have ports `a`, `b`, and string properties of interest `w` (default `1`) and `l` (default `2`)

#### Scenario: Stray .ENDS before any definition
- **GIVEN** a SPICE file whose first card is `.ends`
- **WHEN** it is read, with `netgen-compat` ON or OFF
- **THEN** `.ENDS occurred outside of a subcircuit!` SHALL be printed and reading SHALL continue; the read SHALL NOT crash (netgen 1.5.327 exits with signal 11 on this input; crash fixes apply in both modes, R3-9)

#### Scenario: Redefinition
- **GIVEN** `.subckt buf a y` … `.ends` appears twice in one file
- **WHEN** the file is read
- **THEN** the first definition SHALL be renamed `buf[[0]]` and flagged duplicate, and the second SHALL be `buf`

### Requirement: SPICE primitive device cards
Each element card SHALL create an instance whose instance name is `<model>:<name>`, where `<name>` is the card name without its leading letter. The first time a device model is used in a file, the reader SHALL create a model cell with the ports, class and properties of interest listed in this table:

| Card | Terminals read | Model cell ports | Class | Properties of interest (type, tolerance, default) |
|---|---|---|---|---|
| `M` | d g s b, then model | drain gate source bulk | fet (4 pins) | `W` double 0.01 0; `L` double 0.01 0; `M` integer 0 1 (in this order, R3-10 g) |
| `Q` | c b e, then model | collector base emitter | bjt | `M` integer 0 1 |
| `D` | a k, then model | anode cathode | diode | `M` integer 0 1 |
| `C` | top bottom [value] [model] | top bottom | capacitor | `value` value-type 0.01 0; `M` integer 0 1 |
| `R` | end_a end_b [value] [model] | end_a end_b | resistor | `value` value-type 0.01 0; `M` integer 0 1 |
| `L` | end_a end_b [value] [model] | end_a end_b | inductor | `M` integer 0 1 |
| `T` | n1 n2 n3 n4 [model] | node1 node2 node3 node4 | transmission line | `M` integer 0 1 |
| `V` / `I` | pos neg [value] | pos neg | voltage / current source | `M` integer 0 1 |
| `E` | pos neg ctrlp ctrln [value] | pos neg ctrlp ctrln | module | `M` integer 0 1 |

**Instance properties.** Every later token of the form `key=value` SHALL be stored in the instance's property record as an unconverted string.

**Value tokens.** On `C`, `R`, `L`, `V` and `I` cards, a token that parses as a number or an expression (see Requirement "SI value parsing") SHALL be stored as property `value`.

**Models.**
- A non-`=` token after the value SHALL be the model name. A CDL token `$[name]` SHALL also set the model (R6-6): with `netgen-compat` ON the whole token, brackets included, SHALL be the model name, so `R5 a b $[rpoly] 1k` creates the class `$[rpoly]` (NG-READ-06); with `netgen-compat` OFF the token SHALL carry its CDL meaning, model `name` (`rpoly`).
- A `C` card with no model SHALL use the built-in primitive capacitor `c`, and an `R` card with no model the built-in primitive resistor `r` (ports end_a end_b for `r`, top bottom for `c`). Each SHALL have exactly one property of interest, `value` (double, tolerance 0.01), and no `M`: `property {r 0}` and `property {c 0}` return `{value double 0.01}` (NG-READ-06, NG-SET-05; R3-10 g).
- An `L` card with no model SHALL use the model cell `l`, and a `T` card with no model the model cell `t` (the card letter in lower case), with the ports, class and properties of the table.
- `V`, `I` and `E` cards SHALL always use the model cells `vsrc`, `isrc` and `vcvs`, with the ports, class and properties of the table. A model token on these cards SHALL be ignored (R3-7 i).
- An existing model cell with the wrong port count SHALL produce, on stderr, `Device "<model>" has wrong number of ports for a <kind>.` followed by `Badly formed line in input.`, and the card SHALL be skipped. `<kind>` SHALL be a fixed word per card (R3-7 j): `MOSFET` (`M`), `BJT` (`Q`), `capacitor` (`C`), `resistor` (`R`), `diode` (`D`), `transmission line` (`T`), `voltage source` (`V`), `current source` (`I`), `controlled voltage source` (`E`); for `L` the text SHALL read `for an inductor.` netgen supplies `<model>` only for `R` and `V` cards and prints undefined text in its place for the others; Hefesto SHALL print the model name for every card, in both `netgen-compat` modes.

**`.MODEL` cards.** `.MODEL name type` SHALL reclassify an existing model cell when the type (case-insensitive) is one of these:

| Type | Class |
|---|---|
| NMOS | nmos |
| PMOS | pmos |
| PNP | pnp |
| NPN | npn |
| D | diode |
| R | resistor |
| C | capacitor |
| L | inductor |
| V | voltage source |
| I | current source |

**Ignoring R and C.** When the ignore-RC option is set, `C` and `R` cards SHALL be skipped.
Compatibility: exact
(netgen ref: base/spice.c:860-1700, base/netgen.c:1907-1990)

#### Scenario: MOSFET model cell
- **WHEN** `M1 y a vss vss sky130_fd_pr__nfet_01v8 W=1 L=0.15` is the first use of that model
- **THEN** cell `sky130_fd_pr__nfet_01v8` SHALL be created with class fet and ports drain gate source bulk, and the instance SHALL be named `sky130_fd_pr__nfet_01v8:1`

#### Scenario: Plain resistor
- **WHEN** `R5 a b 1k` is read
- **THEN** an instance `r:5` of primitive `r` SHALL be created, with property `value` = `1k`

#### Scenario: Inductor without a model
- **WHEN** `L1 a b 1n` is the first `L` card of a file
- **THEN** model cell `l` SHALL be created with class inductor and ports end_a end_b, and the instance SHALL be named `l:1`

#### Scenario: Source cards use fixed models
- **WHEN** `V1 a b 1`, `I1 a b 1m` and `E1 a b c d 2` are read, and then `V2 a b 1 mysrc`
- **THEN** the classes `vsrc`, `isrc` and `vcvs` SHALL each hold one instance from the first three cards (NG-READ-06), and `V2` SHALL be an instance of `vsrc`, with `mysrc` ignored

#### Scenario: Wrong port count for an inductor model
- **GIVEN** model cell `lx` already exists with three ports
- **WHEN** `L1 a b lx` is read
- **THEN** stderr SHALL show `Device "lx" has wrong number of ports for an inductor.` and `Badly formed line in input.`, and no instance SHALL be created

#### Scenario: Primitive resistor and capacitor property lists
- **WHEN** a file with `R1 a b 1k` and `C1 a b 10pF` is read and `property {r 0}` and `property {c 0}` are evaluated
- **THEN** each SHALL return `{value double 0.01}`

#### Scenario: MOSFET model property order
- **WHEN** `M1 Y A VSS VSS nmos W=1u L=0.15u` is the first use of `nmos` in file 1 and `property {1 nmos}` is evaluated
- **THEN** the result SHALL be `{W double 0.01} {L double 0.01} {M integer 0}` (NG-SET-03)

#### Scenario: CDL model token per mode
- **WHEN** `R5 a b $[rpoly] 1k` is read into file 0 and `cells list -all` and `property {rpoly 0}` are evaluated
- **THEN** with `netgen-compat` ON the cell list SHALL hold `$[rpoly]` and `property {rpoly 0}` SHALL fail with `No such cell or bad file number!` (NG-READ-06); with `netgen-compat` OFF the cell list SHALL hold `rpoly` and the instance SHALL be of class `rpoly` (R6-6)

### Requirement: SPICE subcircuit calls and placeholders
An `X` card SHALL be read as `X<name> n1 … nk cell [key=value …]`. The parsing rules are:
- A token `/`, or a leading `/` on the cell token, SHALL be ignored (CDL syntax).
- `PARAMS:` SHALL be ignored.
- A token containing `=` SHALL start the parameter list, unless a cell with that exact name exists.
- A non-`=` token after a parameter SHALL print `Token "<t>" is not a parameter!`.
- The last positional token SHALL be the cell name. The ones before it SHALL be the connections, in port order.

**Instance name.** The instance name SHALL be `<cell>:<name>`, unless `<name>` already starts with `<cell>`, in which case it SHALL be `/<name>`.

**Rejected calls.**
- If the cell is the one being defined, the reader SHALL print `Fatal: Class "<c>" is instanced inside of itself!` and stop reading the file. With `netgen-compat` ON what was read SHALL be kept and the read SHALL succeed, with no `Missing .ENDS` or summary line (NG-READ-07); with OFF the read SHALL fail and leave the database as it was (R8-6).
- If the cell is in the ignore list with type class, the call SHALL be dropped with `Class '<c>' instanced in input but is being ignored.`
- If the cell is in the ignore list with type shorted and all its connections are the same net (case-insensitive), the call SHALL be dropped with `Instance of '<c>' is shorted, ignoring.`

**Undefined cells.** A call to an undefined cell SHALL print `Call to undefined subcircuit <c>` and `Creating placeholder cell definition.` It SHALL then create a placeholder cell with:
- class module
- marked as a placeholder (Requirement "Netlist database model")
- ports named `1` … `k` (or one proxy port if k = 0)
- property of interest `M` (integer, tolerance 0, default 1)
- one property of interest per `key=value` parameter of a call that the cell does not already define, added when the call is read: type string, tolerance 0, no default (R3-10 g). So a placeholder created by `XM1 d g s b nfet w=1 l=0.15` has the properties of interest `M`, `w` and `l`, and a setup file's `property` commands on `w` and `l` find them (NG-PDK-01).

`model` SHALL report a placeholder's class as `subcircuit` (capability `lvs-setup-file`, Requirement "model command"; NG-SET-11).

**Connection count.** A connection count different from the port count SHALL print `Parameter list mismatch in <inst>: ` followed by `Too many parameters in call!` or `Not enough parameters in call!`, and count as a warning of the file. The instance SHALL still be created: connections past the last port SHALL be ignored, and ports past the last connection SHALL be connected to no net.

**Pin names on calls.** At the end of the file, the pin names of instances whose class was a placeholder SHALL be rewritten to the class's final port names.

**Globals a called cell has no port for (R14-LVS-8).** With `netgen-compat` ON, a call of a defined subcircuit SHALL print, for each global net the subcircuit uses but has no port for, the line `No node '<instance>/<net>' found in current cell '<parent>'` on stdout, not counted as a warning (`LVS-READ-031`; NG-HIER-09's `No node 'inv:1/VDD' found in current cell 'top'`). With it OFF no line is printed. The connection is unchanged either way.
Compatibility: exact
(netgen ref: base/spice.c:1703-1940, base/spice.c:394-430, base/spice.c:1985)

#### Scenario: Placeholder for a PDK device
- **GIVEN** the layout netlist calls `XM1 d g s b sky130_fd_pr__nfet_01v8 w=1 l=0.15` and has no `.subckt` for it
- **WHEN** the file is read
- **THEN** `sky130_fd_pr__nfet_01v8` SHALL be a placeholder module with ports `1 2 3 4`, and the instance SHALL be named `sky130_fd_pr__nfet_01v8:M1`

#### Scenario: Placeholder takes the call's parameters as properties
- **GIVEN** a layout netlist whose only use of `sky130_fd_pr__nfet_01v8` is `X0 Y A VGND VNB sky130_fd_pr__nfet_01v8 ad=0.169 pd=1.82 as=0.169 ps=1.82 w=0.65 l=0.15`
- **WHEN** the file is read and `sky130A_setup.tcl` sets tolerances on `w`, `l`, `as`, `ad`, `ps` and `pd` of that cell
- **THEN** no `No property <k> found for device sky130_fd_pr__nfet_01v8` line SHALL be printed for those six keys

#### Scenario: Instance name already prefixed
- **WHEN** `Xinv_1 a y inv` is read
- **THEN** the instance SHALL be named `/inv_1`

#### Scenario: Call with too few connections
- **GIVEN** subcircuit `inv` with ports `a y vdd vss`
- **WHEN** `X1 in out inv` is read
- **THEN** `Parameter list mismatch in inv:1: Not enough parameters in call!` SHALL be printed, and instance `inv:1` SHALL be created with `a` on `in`, `y` on `out`, and `vdd` and `vss` connected to no net

### Requirement: Globals, includes and parameters
**Globals.** `.GLOBAL n1 n2 …` (or `*.GLOBAL`) SHALL make each named net global:
- If nets of that name already exist in the current cell, they SHALL be converted to global scope.
- Otherwise a global SHALL be declared in the current cell. If there is no current cell, a file-level cell named after the file SHALL be opened first.

**Includes.** `.INCLUDE file` SHALL read another file into the same netlist, with the same file number and the same black-box mode. An include file that cannot be opened, or an `.INCLUDE` line without a file name, SHALL NOT stop the read: the line SHALL be skipped with a warning, and reading SHALL continue with the next line. For a file that cannot be opened the warning SHALL be `Error in SPICE file include: No file <f>` on stderr, where `<f>` is the file name of the line without its quotes (R3-7 k). Quote characters `'`, `"` and `` ` `` around the name SHALL be stripped. A relative path SHALL be resolved against the directory of the including file. `~/` and `~user/` prefixes SHALL be expanded on desktop platforms; see Q-LVS-14 for iPadOS.

**Parameters.** `.PARAM k=v …` SHALL record file-level parameters that are used to evaluate expressions in property values.

**Expressions.** A property value that is an expression SHALL be reduced to a number when its operands resolve:
- through `.PARAM` values
- through the parent cell's property defaults
- through instance properties

A value written in quotes or braces, or holding a quoted section after other text (`x"1+2"`, `y'1+2'`; NG-READ-14, R14-LVS-9), SHALL be an expression. An unresolved expression SHALL remain an expression-typed value. An expression-typed value never matches in property comparison (capability `lvs-property-matching`).
Compatibility: behavioral
(netgen ref: base/spice.c:775-850, base/spice.c:2087-2140, base/netgen.c:868-900)

#### Scenario: Relative include
- **GIVEN** `/work/lvs/top.spice` contains `.include "cells/inv.spice"`
- **WHEN** it is read
- **THEN** `/work/lvs/cells/inv.spice` SHALL be read into the same file number

#### Scenario: Missing include does not stop the read
- **GIVEN** `top.spice` contains `.include "gone.spice"` followed by `.subckt inv a y` … `.ends`, and `gone.spice` does not exist
- **WHEN** `top.spice` is read
- **THEN** `Error in SPICE file include: No file gone.spice` SHALL be printed on stderr, and cell `inv` SHALL still be defined

### Requirement: SI value parsing
A numeric string SHALL be parsed in four steps.

1. **Mantissa.** Parse the longest prefix that forms a floating-point number (C `strtod` syntax). Skip any spaces after it.
2. **Scale suffix.** Apply at most one case-insensitive scale suffix:

   | Suffix | Multiplier |
   |---|---|
   | `g` | 1e9 |
   | `k` | 1e3 |
   | `meg` | 1e6 |
   | `m` (not followed by `eg`) | 1e-3 |
   | `c` | 1e-2 |
   | `u` | 1e-6 |
   | `n` | 1e-9 |
   | `p` | 1e-12 |
   | `f` | 1e-15 |
   | `a` | 1e-18 |

3. **Unit word.** The remaining text MAY be one unit, case-insensitive, given either as its first letter alone or as the full word, singular or plural: `f`/`farad`, `m`/`meter`, `h`/`henry`, `s`/`second`, `o`/`ohm`, `v`/`volt`, `a`/`amp`. Henry also accepts `henries`. Any other trailing text SHALL make the conversion fail. A failed conversion leaves the value a string.
4. **Precision.** Compute in at least 64-bit extended precision, then round to a double.

**Number test.** For the purpose of recognizing a value token, a string SHALL count as a number when the mantissa parses and the next non-space character is one of `g k c m u n p f a` (any case) or the end of the string.
Compatibility: exact
(netgen ref: base/netgen.c:2585-2745)

#### Scenario: Mega versus milli
- **WHEN** `1meg` and `1m` are converted
- **THEN** the results SHALL be 1e6 and 1e-3

#### Scenario: Unit word
- **WHEN** `10pF` and `2kohms` are converted
- **THEN** the results SHALL be 1e-11 and 2000

#### Scenario: Unknown unit
- **WHEN** `3x` is converted
- **THEN** conversion SHALL fail and the value SHALL stay the string `3x`

### Requirement: Library and black-box reads
`readlib spice <file>` SHALL read a SPICE file in black-box mode:
- each `.SUBCKT` header SHALL define a cell of class module with its ports and parameters
- its contents up to `.ENDS` SHALL be skipped
- element cards outside definitions SHALL be ignored

After any SPICE read, if no cell named after the file exists, an empty cell with that name SHALL be created and flagged top. This is how a library-only file is still registered as a file.

When automatic black-boxing is on (`model blackbox on`, or the `-blackbox` option of `lvs`), a subcircuit that is closed with no instances SHALL get class module.
Compatibility: exact
(netgen ref: base/spice.c:2078-2085, base/spice.c:2058-2068, base/spice.c:481-485, tcltk/tclnetgen.c:855-930)

#### Scenario: Empty subcircuit as black box
- **GIVEN** `model blackbox on`
- **WHEN** `.subckt ip a b` followed directly by `.ends` is read
- **THEN** cell `ip` SHALL have class module

### Requirement: Structural Verilog input
The Verilog reader SHALL accept the structural subset used for gate-level and analog-top netlists:
- `module`/`endmodule` with ANSI or non-ANSI port lists and `input`/`output`/`inout` declarations, including bus ranges `[msb:lsb]`
- `wire`/`logic`/`real` declarations
- `assign a = b;` net aliasing, including concatenations `{…}`
- module instances with positional or named (`.pin(net)`) connections, bus bit selects, part selects and concatenations
- `parameter`/`localparam` and instance parameter overrides `#(…)`, kept as instance properties
- `` `define ``, `` `undef ``, `` `include `` and macro substitution
- `generate`/`for` loops with integer bounds

`primitive`…`endprimitive`, `reg`, `always`, `initial`, `specify` blocks and other backtick directives SHALL be skipped.

Bus bits SHALL be named `name[i]`. Matching SHALL be case-sensitive. A module instanced before it is defined SHALL become a placeholder marked as read from Verilog. With `netgen-compat` ON its creation SHALL print the one line `Creating placeholder cell definition for module <m>.` on stdout, not counted as a warning; with it OFF the two warnings of Requirement "SPICE subcircuit calls and placeholders" (NG-READ-09; R14-LVS-7). An escaped identifier `\name ` SHALL keep its backslash and trailing space, and SHALL match the unescaped name under the rule in Requirement "Name matching and case sensitivity".
Compatibility: behavioral
(netgen ref: base/verilog.c:1092-2300, base/verilog.c:3004-3110, base/netfile.c:740-760)

#### Scenario: Named connections
- **GIVEN** `inv u1 (.A(n1), .Y(n2));` and `module inv(input A, output Y);`
- **WHEN** the file is read
- **THEN** instance `u1` SHALL connect port A to `n1` and port Y to `n2`, whatever the order of the named connections

### Requirement: .sim input
The `.sim` reader SHALL create one cell named after the file, with case-sensitive matching.

**Units.** A line `| units: s …` SHALL set the scale s. Length and width SHALL be converted to metres as value × s × 1e-8.

**Records.**

| Record | Fields | Device created |
|---|---|---|
| `n g d s [l w [x y]]` | gate, drain, source, length, width, position | primitive `n` (ports drain gate source; `length`, `width` double tolerance 0.01) |
| `p …` | as `n` | primitive `p` (same ports and properties) |
| `e top bottom_a bottom_b …` | | `e` (class ecap) |
| `b base emitter collector …` | | `b` (class npn; ports collector base emitter) |
| `c a b [C]` | C in fF | `c`; `value` = C × 1e-15 F |
| `r a b [R]` | R in Ω | `r` |
| `z …` | | 3-terminal resistor |

When the position fields are present, the instance name SHALL be `<type>@<x>,<y>`; otherwise it SHALL be `<type><k>`, k counting the records of that type in the file (`p1`, `c1`, `r1`), in both `netgen-compat` modes. A record SHALL create its nets in field order (gate first for `n` and `p`), which is the order `contents` lists them. With `netgen-compat` ON an `e` record SHALL keep no length and width; with it OFF it keeps them as `n` and `p` do (NG-READ-11; R14-LVS-5). Lines starting with `|` are otherwise comments.
Compatibility: exact
(netgen ref: base/ext.c:924-1240, base/netgen.c:1787-1870)

#### Scenario: Sim scaling
- **GIVEN** `| units: 100 tech: scmos`
- **WHEN** the record `n a y gnd 2 4 10 20` is read
- **THEN** an `n` device SHALL be created with `length` = 2e-6 and `width` = 4e-6, named `n@10,20`

### Requirement: Legacy .ext input
netgen's own `.ext` reader recognizes `node`, `equiv`, `fet`, `cap`, `use` and `merge` records and skips header records. `fet` records with types `nfet`, `pfet`, `ecap`, `bnpn` and `zpolyResistor` are mapped to primitives. Modern `device` records are parsed but **produce no device**. `extflat` flattens each `use` as it is read. Hefesto SHALL NOT rely on this path for layout netlists. Layout netlists for LVS SHALL come from extraction through SPICE netlisting (capability `lvs-command`). Hefesto MAY implement this reader for script compatibility; see Q-LVS-1.
Compatibility: informative
(netgen ref: base/ext.c:165-448)

#### Scenario: Device records ignored
- **GIVEN** a Magic `.ext` file containing only `device mosfet nfet …` records
- **WHEN** netgen reads it with `readnet ext`
- **THEN** the resulting cell has no devices

### Requirement: In-memory netlist sources
Every reader of this capability SHALL accept a netlist either as a file or as in-memory text with a source name. In-memory text comes from the layout netlist of `lvs -layout` (capability `lvs-command`) or from a schematic netlisted in LVS mode (capability `schematic-simulation-integration`). An in-memory source SHALL produce the same database, the same diagnostics and the same report text as the same bytes read from a file with that name. Includes in an in-memory source SHALL resolve relative to the document folder.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5) (See Q-LVS-33.)

#### Scenario: Layout netlist kept in memory
- **GIVEN** `lvs -layout inv inv.spice sky130A` with the setting that writes `<cell>.spice` off
- **WHEN** the run completes
- **THEN** no `inv.spice` layout file SHALL be written, and `comp.out` SHALL be byte-identical to the run in which the layout netlist was written to a file and read back

### Requirement: Input limits
The readers SHALL enforce these limits in both `netgen-compat` modes:
- include depth 64, counting the top file (`LVS-READ-019`);
- one logical line, after continuation lines are joined, 16 MiB;
- one name 4 KiB;
- 50 million devices in the netlist database, counted over every file read into it (`LVS-NET-001`);
- 65,536 structural Verilog generate-loop iterations per read (`LVS-READ-028`; R8-14, standing rule of 2026-11-25; it was 16,777,216, which let a 354-byte loop that elaborates two instances per iteration run for minutes);
- 65,536 tokens taken inside structural Verilog generate loops per read, each token counted once however deeply the loops nest (a generate `if` inside a loop included) and with no credit for what the iterations elaborate (`LVS-READ-028`; LVS-F1, standing rule of 2026-11-25; at the iteration limit alone a 354-byte loop with an always-true condition ran for 15 s in a sanitizer build).

Two guards follow from these limits and are not separate settings: one read SHALL stop with `LVS-READ-025` when it would perform more than 65,536 `.INCLUDE` reads, or when the files it includes hold more than 64 times the logical-line limit in bytes (1 GiB with the default limit), counting a file again each time it is included (Q-LVS-36, addition of 2026-11-26).

Each limit SHALL be a setting that can be lowered, and SHALL NOT be raised above twice its default. Exceeding a limit SHALL stop the read with a diagnostic that names the limit, the file and the line, and SHALL classify the run as an input error. A reader SHALL NOT crash, recurse without bound or hang on any input.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-5, docs/decisions/cross-cutting.md#X-2) (See Q-LVS-36.)

#### Scenario: Include cycle
- **GIVEN** `a.spice` includes `b.spice` and `b.spice` includes `a.spice`
- **WHEN** `a.spice` is read
- **THEN** the read SHALL stop at include depth 64 with the include-depth diagnostic naming `b.spice`, and the process SHALL keep running

#### Scenario: Include depth counts the top file
- **GIVEN** a chain `f1.spice` … `f65.spice` in which each file includes the next, and the default limits
- **WHEN** `f1.spice` is read
- **THEN** `f1.spice` to `f64.spice` SHALL be read, and the read SHALL stop at the include of `f65.spice` with `LVS-READ-019` naming `f64.spice` and its line; the same chain ending at `f64.spice` SHALL be read without a limit diagnostic

#### Scenario: Include count cap
- **GIVEN** `top.spice` includes `mid.spice` 300 times and `mid.spice` includes an empty `leaf.spice` 300 times (90,300 include reads, depth 3)
- **WHEN** `top.spice` is read
- **THEN** the read SHALL stop with `LVS-READ-025` when the 65,537th include read is attempted, the run SHALL be classified as an input error, and the process SHALL keep running

#### Scenario: Include byte cap
- **GIVEN** the logical-line limit is lowered to 1 MiB, and `top.spice` includes a 1,000,000-byte file `blk.spice` 100 times
- **WHEN** `top.spice` is read
- **THEN** the read SHALL stop with `LVS-READ-025` at the include that would take the included bytes past 64 MiB (the 68th), and the run SHALL be classified as an input error

#### Scenario: Device limit counts the whole database
- **GIVEN** the device limit is lowered to 1,000, and `a.spice` and `b.spice` hold 600 devices each
- **WHEN** `a.spice` and then `b.spice` are read into the same netlist database
- **THEN** the read of `a.spice` SHALL succeed, and the read of `b.spice` SHALL stop with `LVS-NET-001`

#### Scenario: Generate-loop iterations per read
- **GIVEN** the generate-loop iteration limit lowered to 100 (R8-14; with the default limits the LVS-F1 token limit stops such a loop first)
- **WHEN** a module holding `for (genvar i = 0; i < 101; i = i + 1) cell u (.a(x));` is read
- **THEN** the read SHALL stop with `LVS-READ-028` naming the limit of 100 generate-loop iterations per read, in both `netgen-compat` modes

#### Scenario: Tokens taken inside generate loops per read
- **GIVEN** the default limits (LVS-F1)
- **WHEN** a module holding `for (i = 0; !i < 3; i = i + 1) begin res r1 (x, y); res r2 (x, y); end` is read, or one holding two nested loops of 1,000,000 iterations each, a loop of 2,147,483,647 iterations, or a generate `if` inside an endless loop
- **THEN** each read SHALL stop with `LVS-READ-028` naming the limit of 65536 tokens read inside generate loops per read, in both `netgen-compat` modes, and a loop of 10 iterations whose tokens stay within a limit lowered to 200 SHALL be read

#### Scenario: Generate-loop tokens are charged only beyond what an iteration elaborates
- **GIVEN** the limits below (M9 R6, R6-9: among the structural Verilog limits that stop a read with `LVS-READ-028`, 1,048,576 generate-loop tokens per read, where an iteration is charged the tokens of its condition, step and body less 64 for each bit or instance it elaborates)
- **WHEN** with the generate-loop token limit lowered to 1,024, a module holding `for (genvar i = 0; i < 1024; i = i + 1) cell u (.a(x[i]), .b(y[i]), .c(z[i]));` is read (about 41,000 tokens, within the LVS-F1 limit), and then, with the token limit lowered to 70, a module holding `for (genvar i = 0; !i < 3; i = i + 1) begin end`
- **THEN** the first read SHALL succeed with 1,024 instances, and the second SHALL stop with `LVS-READ-028` naming the generate-loop token limit, in both `netgen-compat` modes
