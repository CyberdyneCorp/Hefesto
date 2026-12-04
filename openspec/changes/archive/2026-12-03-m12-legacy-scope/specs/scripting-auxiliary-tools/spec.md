## ADDED Requirements

### Requirement: Netlist file format for maze routing
A netlist that `mazeroute` (Requirement "Netlist maze-routing script") and the maze helper read SHALL be a text file, by convention with the extension `.net`, with this structure:

```ebnf
net_file  = first_line , { line } ;
first_line = { char } , EOL ;        (* discarded, whatever it holds: Magic writes " Netlist File" *)
line      = separator | terminal ;
separator = EOL ;                    (* an empty line ends the current net *)
terminal  = char , { char } , EOL ;  (* the whole line is one terminal name, leading spaces included *)
EOL       = "\n" | "\r\n" | "\r" ;
```

Consecutive terminal lines form one net, and a separator ends it. Terminal names are hierarchical label names (`useid/useid/label`) and are passed to `iroute` as single words. With `magic-compat` OFF, a line of only spaces and tabs is also a separator, and a line starting with `#` is a comment: it neither names a terminal nor ends the net (Q-SCRIPT-60, Q-SCRIPT-70). No header check is made, nothing is written back, and no order other than the file order is applied.

The format is the one Magic's netlist window writes. That window, its reader and its writer are not part of Hefesto: capability `netlist-window` was removed from scope on 2026-12-03 (Q-LEGACY-149).

Compatibility: behavioral
(Magic ref: tcltk/mazeroute.tcl:20-80, netmenu/NMnetlist.c:395-470) (See Q-SCRIPT-60, Q-SCRIPT-70.)

#### Scenario: Two nets
- **GIVEN** a file whose lines are ` Netlist File`, an empty line, `clk_0/clk`, `reg_0/clk`, an empty line, `reg_0/q`, `alu_0/a`
- **WHEN** `mazeroute` reads it
- **THEN** it routes two nets, {clk_0/clk, reg_0/clk} and {reg_0/q, alu_0/a}, in file order
