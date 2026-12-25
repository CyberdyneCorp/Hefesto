## ADDED Requirements

### Requirement: Resistor-terminal and fill types
The bundled type lists of the sg13g2 and gf180mcu rule files SHALL be explicit, and every type they name SHALL exist in the pinned Magic technology file of that PDK, checked in CI (golden case REL-EMR-09). In addition:
- **Resistor-terminal metal types** (`rmetal1` … and the PDK's other resistor-marker metal types whose residue is a routing metal) SHALL take the limits of their parent metal: a limit lookup for such a type SHALL use the rules of the parent metal type, and the rule id reported is the parent's.
- **Fill types** (metal and via fill types of the technology) SHALL NOT be EM items. They belong to no net's analysis network, so they carry no current, and SHALL NOT be counted as `unchecked`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-21) (See Q-RELIABILITY-4.)

#### Scenario: Resistor-terminal metal uses the parent's limit
- **GIVEN** sg13g2 rules and a wire item of the technology's resistor-terminal type whose parent is metal2, width 1.0 µm, carrying an avg current of 1.5 mA
- **WHEN** it is checked
- **THEN** the limit SHALL be that of metal2 (rule `JMAXM2`, 2 mA), and the item SHALL be `pass` with ratio 0.75

#### Scenario: Fill is not an item
- **GIVEN** a gf180mcuD cell with metal2 fill shapes beside a VDD strap
- **WHEN** an EM run checks the supply nets
- **THEN** no item SHALL be built for the fill shapes, and the unchecked count SHALL not include them
